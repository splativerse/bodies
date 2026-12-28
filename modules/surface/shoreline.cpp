#include "shoreline.h"
#include "plates.h"
#include "../../system/places.h"
#include "../../system/sea_material.h"
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <optional>

namespace surface {
namespace {
using graph::Observation, graph::Status;
constexpr double degree = places::pi / 180;
constexpr double defaultCellM = 2; // Ray's site-sample filter.

// Check each returned radial direction in Cartesian coordinates so signed
// longitudes, antimeridian crossings and the pole itself remain unambiguous.
places::Vec radial(double latitude, double longitude) {
    const double a = latitude * degree, o = longitude * degree;
    return {std::cos(a)*std::sin(o), std::sin(a), std::cos(a)*std::cos(o)};
}
struct Site {
    const char* name;
    places::Vec up;
};
std::array<Site,5> sites(double latitude, double longitude, double radiusM) {
    using namespace places;
    const double o = longitude * degree, angle = radiusM / terrainRadiusM;
    const Vec up = radial(latitude,longitude), east{std::cos(o), 0, -std::sin(o)}, north = cross(up,east);
    const auto at = [&](const char* name, const Vec& axis, double sign) {
        return Site{name,up * std::cos(angle) + axis * (sign*std::sin(angle))};
    };
    return {Site{"center",up}, at("east",east,1), at("west",east,-1), at("north",north,1), at("south",north,-1)};
}

// A probe only sees the coordinates of its own request. Never forward
// the world supplied on standard input.
std::optional<Observation> runProbe(const QString& probe, const QStringList& arguments,
                                    int timeoutMs, QJsonObject& data, const QByteArray& input = {}, QJsonArray* rows = nullptr) {
    const QFileInfo file(probe);
    if (!file.isAbsolute() || !file.isFile() || !file.isExecutable())
        return Observation::absent(Status::Missing, "terrain probe requires an absolute executable path");
    QProcess process;
    if (input.isEmpty()) process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    QDeadlineTimer deadline(timeoutMs);
    process.start(probe, arguments);
    if (!process.waitForStarted(int(deadline.remainingTime())))
        return Observation::absent(Status::Missing, "terrain probe unavailable");
    if (!input.isEmpty()) {
        process.write(input);
        process.closeWriteChannel();
    }
    const int limit = rows ? 4 * 1024 * 1024 : 16384;
    for (int reads = 0; reads <= limit && process.state() != QProcess::NotRunning; ++reads) {
        if (deadline.hasExpired() || process.bytesAvailable() > limit) break;
        process.waitForReadyRead(int(deadline.remainingTime()));
    }
    if (process.state() != QProcess::NotRunning || deadline.hasExpired() || process.bytesAvailable() > limit) {
        process.kill();
        process.waitForFinished(200);
        return Observation::absent(Status::Unknown, "terrain probe exceeded time or output limit");
    }
    if (process.exitStatus() != QProcess::NormalExit)
        return Observation::absent(Status::Unknown, "terrain probe terminated unexpectedly");
    if (process.exitCode())
        return Observation::absent(Status::Unsupported, "terrain probe did not accept " + arguments.first().toStdString());
    const auto result = QJsonDocument::fromJson(process.readAllStandardOutput());
    if (rows) *rows = result.array();
    else data = result.object();
    return {};
}

Observation validate(const QJsonObject& data, const PlateSea& plates, double latitude, double longitude,
                     double radius, double cell, QJsonObject& evidence) {
    const auto matches = [&](const QJsonObject& row, double expectedRadius) {
        return row["provider"] == "ray.terrain" && row["revision"] == 1 && row["terrain"] == plates.terrain() &&
               row["radiusM"] == expectedRadius && row["cellM"] == cell && row["referenceRadiusM"] == terrainRadiusM &&
               row["seaFraction"] == plates.percent / 100.;
    };
    if (!matches(data,radius) || data["latitudeDeg"] != latitude || data["longitudeDeg"] != longitude)
        return Observation::absent(Status::Unsupported, "terrain probe returned a different projection, filter or location");

    const auto expected = sites(latitude,longitude,radius);
    const auto rows = radius ? data["points"].toArray() : QJsonArray{data};
    if (rows.size() != (radius ? 5 : 1))
        return Observation::absent(Status::Unsupported, "terrain footprint requires five points");
    const auto metadata = [](const QJsonObject& row) {
        QJsonObject out;
        for (const auto key : {"provider","revision","terrain","latitudeDeg","longitudeDeg",
                               "radiusM","cellM","referenceRadiusM","seaFraction"}) out[key] = row[key];
        return out;
    };
    QJsonArray points;
    int wet = 0;
    for (qsizetype i = 0; i < rows.size(); ++i) {
        const auto point = rows[i].toObject();
        const double lat = point["latitudeDeg"].toDouble(NAN), lon = point["longitudeDeg"].toDouble(NAN);
        if (!matches(point,0) || (radius && point["name"] != expected[i].name) ||
            !(std::abs(lat) <= 90 && std::abs(lon) <= 180) ||
            places::length(places::operator-(radial(lat,lon), expected[i].up)) * terrainRadiusM > 1e-5)
            return Observation::absent(Status::Unsupported, "terrain probe returned a mismatched sample point");
        const double ground = point["groundM"].toDouble(NAN), level = point["seaLevelM"].toDouble(NAN);
        const double depth = point["depthM"].toDouble(-1);
        if (!std::isfinite(ground) || !std::isfinite(level) || !std::isfinite(depth) || depth < 0 ||
            !point["seaCovered"].isBool() || point["seaCovered"].toBool() != (ground <= level) ||
            std::abs(depth - std::max(0., level - ground)) > 1e-6 ||
            (i && level != points.first().toObject()["seaLevelM"].toDouble()))
            return Observation::absent(Status::Unknown, "terrain probe returned inconsistent height and coverage");
        wet += point["seaCovered"].toBool();
        auto checked = metadata(point);
        if (radius) checked["name"] = expected[i].name;
        for (const auto key : {"groundM","seaLevelM","depthM","seaCovered"}) checked[key] = point[key];
        points.append(checked);
    }
    // No partial results or unconfirmed filters.
    evidence = radius ? metadata(data) : points.first().toObject();
    if (radius) evidence["points"] = points;
    Observation out(double(wet) / rows.size());
    if (radius) {
        const auto height = [&](int i) {return points[i].toObject()["groundM"].toDouble();};
        const auto centre = points[0].toObject();
        out.value.whole = std::make_shared<Footprint>(Footprint{
            latitude, longitude, terrainRadiusM, height(0), centre["seaLevelM"].toDouble(),
            std::hypot(height(1)-height(2),height(3)-height(4)) / (2*radius), centre["seaCovered"].toBool()});
    }
    out.resolutionM = cell;
    out.validity = "Radial surface projection on static Ray plate terrain only. Excludes local altitude, lakes, clearing overrides and phase.";
    out.value.note = radius ? "Fraction of five observations at or below sea level. Areal coverage remains unknown."
                            : "Static Ray terrain proxy.";
    return out;
}

Observation measure(const QString& probe, const PlateSea& plates, double latitude, double longitude,
                    double radius, double cell, QJsonObject& evidence) {
    const auto decimal = [](double x) { return QString::number(x,'g',17); };
    QStringList arguments{radius ? "--footprint" : "--point", plates.terrain(), decimal(latitude), decimal(longitude)};
    if (radius) arguments << decimal(radius);
    arguments << decimal(cell);
    QJsonObject data;
    if (const auto failure = runProbe(probe, arguments, 2000, data)) return *failure;
    return validate(data,plates,latitude,longitude,radius,cell,evidence);
}

Observation survey(graph::Sample& sample, graph::Entry& target, Project project,
                   const QString& probe, QJsonObject& evidence) {
    const auto site = project(sample, target);
    if (!site.value.is()) return site;
    const double radius = sample.point.radius, cell = sample.point.resolutionM.value_or(defaultCellM);
    if (radius > terrainRadiusM * places::pi / 2)
        return Observation::absent(Status::Unsupported, "footprint extends beyond the local hemisphere");
    if (cell < .01 || cell > 100000)
        return Observation::absent(Status::Unsupported, "terrain filter width must be between 0.01 and 100000 m");
    auto& g = sample.graph;
    const auto& ground = g.get(target,"ground");
    const auto fraction = stars::material::coverage(ground, g.get(target,"sea"));
    if (!fraction.is())
        return Observation::absent(ground.text == "no" ? Status::Inapplicable : Status::Unknown, fraction.none);
    if (fraction.number == 0 || fraction.number == 1)
        return Observation::absent(Status::Inapplicable, "the body has no partial sea");
    const auto& phase = g.get(target,"sea-phase");
    if (phase.text != "liquid" && phase.text != "solid")
        return Observation::absent(phase.is() ? Status::Unsupported : Status::Unknown,
                                   "no compatible sea phase for the terrain projection");
    auto out = measure(probe, plateSea(fraction.number), site.value.list.at(0), site.value.list.at(1), radius, cell, evidence);
    if (out.value.is()) {
        evidence["body"] = QString::fromStdString(target.id);
        evidence["bodySeaFraction"] = fraction.number;
        evidence["seconds"] = sample.point.seconds;
    }
    return out;
}
}

std::vector<Observation> footprints(const QString& probe, const PlateSea& plates,
        const std::vector<Location>& locations, double radius, double cell) {
    if (locations.empty() || locations.size() > 1024 || !(radius > 0 && radius <= terrainRadiusM*places::pi/2)
        || !(cell >= .01 && cell <= 100000))
        throw std::invalid_argument("Invalid terrain batch size or footprint");
    QJsonArray input, rows;
    for (auto [lat,lon] : locations) {
        if (!(std::abs(lat) <= 90 && std::abs(lon) <= 180)) throw std::invalid_argument("Invalid terrain location");
        input.append(QJsonArray{lat,lon});
    }
    const QStringList args{"--footprints",plates.terrain(),QString::number(radius,'g',17),QString::number(cell,'g',17)};
    QJsonObject scratch;
    if (auto failure = runProbe(probe,args,4000,scratch,QJsonDocument(input).toJson(QJsonDocument::Compact),&rows))
        throw std::runtime_error(failure->value.none);
    if (rows.size() != input.size()) throw std::runtime_error("Incomplete terrain batch");
    std::vector<Observation> answers;
    for (const auto& [lat,lon] : locations) {
        auto result = validate(rows[answers.size()].toObject(),plates,lat,lon,radius,cell,scratch);
        if (!result.value.is()) throw std::runtime_error(result.value.none);
        answers.push_back(std::move(result));
    }
    return answers;
}

void registerShoreline(graph::Module& module, graph::Providers& providers, Project project,
                       const QString& probe, QJsonObject& evidence) {
    if (!project) throw std::invalid_argument("shoreline needs a surface projection");
    QJsonObject data;
    if (runProbe(probe, {"--forms"}, 500, data)) return;
    const auto terrain = data["ray.terrain"].toObject();
    const auto supportsV1 = [&](const char* form) {
        const auto versions = terrain[form].toArray();
        for (const auto version : versions)
            if (!version.isString() || version.toString().isEmpty()) return false;
        return versions.contains("1");
    };
    // A footprint builds on the point protocol. Publish only versions
    // supported by both sides, and still validate every measured response.
    if (!supportsV1("point")) return;
    graph::Module::Forms forms{{"point", {"1"}}};
    if (supportsV1("footprint")) forms["footprint"] = {"1"};
    module.registerCapabilities("ray.terrain", std::move(forms));
    using R = graph::Requirement;
    std::vector<R> needs{{R::Capability,"ray.terrain","point",{},{"1"}},
                         {R::Property,"scene","latitude","degree"}, {R::Property,"scene","longitude","degree"},
                         {R::Edge,"scene","scene"}};
    for (const auto key : {"height","x","y","z"}) needs.push_back({R::Property,"scene",key,"m"});
    graph::Kinds hosts = 0;
    for (const auto& kind : module.kinds)
        if (kind.name == "planet" || kind.name == "moon") hosts |= kind.bit;
    for (const auto kind : {"planet","moon"}) {
        needs.push_back({R::Edge,kind,"scene"});
        needs.push_back({R::Property,kind,"radius","earth"});
        for (const auto key : {"ground","sea","sea-phase"}) needs.push_back({R::Property,kind,key});
    }
    module.extend("bodies.surface.shoreline", needs, [](auto&) {});
    const auto measureSite = [project,probe,&evidence](graph::Sample& sample, graph::Entry& target) {
        return survey(sample, target, project, probe, evidence);
    };
    providers.add({"ray.terrain.sea-covered", "", hosts, measureSite, false, true, "1",
                   "Radial sea coverage at the projected point on Ray plate terrain"});
    if (!module.supports("ray.terrain", "footprint", {"1"})) return;
    needs.front().name = "footprint";
    module.extend("bodies.surface.footprint", needs, [](auto&) {});
    providers.add({"ray.terrain.wet-share", "", hosts, [measureSite](graph::Sample& sample, graph::Entry& target) {
        if (!(sample.point.radius > 0))
            return Observation::absent(Status::Inapplicable, "wet share requires a positive footprint radius");
        return measureSite(sample, target);
    }, true, true, "1", "Fraction covered at the center and four cardinal points on Ray plate terrain"});
}
} // namespace surface
