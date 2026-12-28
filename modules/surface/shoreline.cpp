#include "shoreline.h"
#include "plates.h"
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>

namespace surface {
namespace {
using graph::Value;
constexpr int cellM = 2; // Match the filter used at the centre of Ray's site-sample.

Value measure(const QString& executable, const PlateSea& plates, double latitude, double longitude,
              QJsonObject& evidence) {
    const QFileInfo file(executable);
    if (!file.isAbsolute() || !file.isFile() || !file.isExecutable())
        return Value::nothing("terrain probe requires an absolute executable path");
    QProcess process;
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    QDeadlineTimer deadline(2000);
    process.start(executable, {"--point", plates.terrain(), QString::number(latitude,'g',17),
                              QString::number(longitude,'g',17), QString::number(cellM)});
    if (!process.waitForStarted(int(deadline.remainingTime())))
        return Value::nothing("terrain probe unavailable");
    constexpr int limit = 16384;
    while (process.state() != QProcess::NotRunning) {
        if (deadline.hasExpired() || process.bytesAvailable() > limit) {
            process.kill();
            process.waitForFinished(200);
            return Value::nothing("terrain probe exceeded time or output limit");
        }
        process.waitForReadyRead(int(deadline.remainingTime()));
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() || process.bytesAvailable() > limit)
        return Value::nothing("terrain probe failed or returned excess output");
    const auto data = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    if (data["provider"] != "ray.terrain" || data["revision"] != 1 || data["terrain"] != plates.terrain() ||
        data["latitudeDeg"] != latitude || data["longitudeDeg"] != longitude ||
        data["radiusM"] != 0 || data["cellM"] != cellM || data["referenceRadiusM"] != terrainRadiusM ||
        data["seaFraction"] != plates.percent / 100.)
        return Value::nothing("terrain probe returned a different projection or location");
    const double ground = data["groundM"].toDouble(NAN), level = data["seaLevelM"].toDouble(NAN);
    const double depth = data["depthM"].toDouble(-1);
    if (!std::isfinite(ground) || !std::isfinite(level) || !std::isfinite(depth) || depth < 0 ||
        !data["seaCovered"].isBool() || data["seaCovered"].toBool() != (ground <= level) ||
        std::abs(depth - std::max(0., level - ground)) > 1e-6)
        return Value::nothing("terrain probe returned inconsistent height and coverage");
    for (const auto key : {"provider","revision","terrain","latitudeDeg","longitudeDeg","radiusM","cellM",
                           "referenceRadiusM","seaFraction","groundM","seaLevelM","depthM","seaCovered"})
        evidence[key] = data[key];
    Value out(data["seaCovered"].toBool() ? 1. : 0.);
    out.note = "Static Ray terrain proxy at a 2 m filter. No lakes, clearing overrides or local phase.";
    return out;
}
}

void registerShoreline(graph::Module& module, graph::Providers& providers, const QString& probe, QJsonObject& evidence) {
    using R = graph::Requirement;
    std::vector<R> needs{{R::Capability,"ray.terrain","point",{},{"1"}},
                         {R::Property,"scene","latitude","degree"}, {R::Property,"scene","longitude","degree"}};
    graph::Kinds hosts = 0;
    for (const auto& kind : module.kinds)
        if (kind.name == "planet" || kind.name == "moon") hosts |= kind.bit;
    for (const auto kind : {"planet","moon"}) {
        needs.push_back({R::Edge,kind,"scene"});
        for (const auto key : {"ground","sea","sea-phase"}) needs.push_back({R::Property,kind,key});
    }
    module.extend("bodies.surface.shoreline", needs, [](auto&) {});
    providers.add({"ray.terrain.sea-covered", "", hosts, [probe,&evidence](graph::Sample& sample, graph::Entry& target) {
        auto& frame = sample.frame;
        if (frame.parent != &target || !frame.stated.count("latitude") || !frame.stated.count("longitude") ||
            sample.point.metres != std::array<double,3>{})
            return Value::nothing("requires a geographic anchor on this body with zero displacement");
        auto& g = sample.graph;
        const auto& fraction = g.get(target,"sea");
        if (g.get(target,"ground").text != "yes" || !fraction.is() || fraction.isText || !fraction.list.empty() ||
            !(fraction.number > 0 && fraction.number < 1))
            return Value::nothing("requires a known partial sea on exposed ground");
        const auto& phase = g.get(target,"sea-phase");
        if (phase.text != "liquid" && phase.text != "solid")
            return Value::nothing("no compatible sea phase for the terrain projection");
        auto out = measure(probe, plateSea(fraction.number), g.get(frame,"latitude").number,
                           g.get(frame,"longitude").number, evidence);
        if (out.is()) {
            evidence["body"] = QString::fromStdString(target.id);
            evidence["bodySeaFraction"] = fraction.number;
            evidence["seconds"] = sample.point.seconds;
        }
        return out;
    }});
}
} // namespace surface
