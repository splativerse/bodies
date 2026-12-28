#include "frames.h"
#include "../modules/surface/shoreline.h"
#include "scene/scene.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <iterator>

namespace {
QString text(const std::string& s) { return QString::fromStdString(s); }
double number(const char* arg) {
    bool ok;
    const double n = QString::fromUtf8(arg).toDouble(&ok);
    if (!ok || !std::isfinite(n)) throw std::invalid_argument("expected a finite number");
    return n;
}
double checked(double x) {
    if (!std::isfinite(x)) throw std::invalid_argument("result exceeds the numeric range");
    return x;
}
QJsonObject answer(const graph::Value& v, const std::string& unit) {
    QJsonObject out{{"unit", text(unit)}};
    if (!v.is()) {
        out["value"] = QJsonValue::Null;
        out["none"] = text(v.none);
    } else if (v.isText) out["value"] = text(v.text);
    else if (v.list.empty()) out["value"] = checked(v.number);
    else {
        QJsonArray a;
        for (const auto x : v.list) a.append(checked(x));
        out["value"] = a;
    }
    if (!v.note.empty()) out["note"] = text(v.note);
    if (v.is()) out["origin"] = graph::nameOf(v.origin);
    return out;
}
}

int main(int argc, char** argv) try {
    auto module = frames::world();
    QJsonObject shoreline;
    graph::Providers providers;
    frames::registerProviders(providers);
    const auto probe = qEnvironmentVariable("SPLATIVERSE_TERRAIN_PROBE");
    if (!probe.isEmpty()) {
        // The host opts into the point protocol. Each measurement must still
        // confirm its revision, projection and coordinates before use.
        module.registerCapabilities("ray.terrain", {{"point", {"1"}}});
        surface::registerShoreline(module, providers, probe, shoreline);
    }
    if (argc > 1 && std::string(argv[1]).rfind("--", 0) == 0)
        return graph::sceneCommand(module, argc, argv, &providers, frames::validate);
    if (argc < 8) {
        std::cerr << "Usage: sample --schema\n       sample FRAME X Y Z SECONDS RADIUS TARGET... < world.jsonl\n";
        return 2;
    }
    const std::string source{std::istreambuf_iterator<char>(std::cin), {}};
    auto data = graph::fromLines(module, source);
    graph::Graph world(module, data.seed, std::move(data.statements), data.kept);
    world.parts.insert("climate");
    // Derived rows are regenerated from the seed on read. Restore the
    // selected profile only for a catalog that requested companions.
    if (source.find("\"companion-candidates\"") != std::string::npos)
        for (const auto& line : QByteArray::fromStdString(source).split('\n')) {
            const auto row = QJsonDocument::fromJson(line).object();
            if (row["id"] == text(module.root) && row.contains("companion-candidates")) {
                world.parts.insert("companions");
                break;
            }
        }
    frames::validate(world, argv[1]);
    graph::Sample sample(world, providers, {argv[1], {number(argv[2]),number(argv[3]),number(argv[4])}, number(argv[5]), number(argv[6])});
    QJsonArray entries;
    for (int i = 7; i < argc; ++i) {
        frames::validate(world, argv[i]);
        QJsonObject row{{"id", QString::fromUtf8(argv[i])}};
        for (const auto& [key, provider] : providers.registered())
            row[text(key)] = answer(sample.get(argv[i], key), provider.unit);
        entries.append(row);
    }
    auto& frame = sample.frame;
    const auto& p = sample.point;
    QJsonObject out{{"frame", text(frame.id)}, {"metres", QJsonArray{p.metres[0], p.metres[1], p.metres[2]}},
                    {"seconds", p.seconds}, {"radius", p.radius}, {"targets", entries}};
    if (frame.kind == frames::Scene) {
        out["parent"] = text(frame.parent->id);
        const auto key = frame.stated.count("asset") ? "asset" : "generator";
        out[key] = text(world.get(frame, key).text);
    }
    if (!shoreline.isEmpty()) out["shoreline"] = shoreline;
    std::cout << QJsonDocument(out).toJson(QJsonDocument::Compact).constData() << '\n';
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
