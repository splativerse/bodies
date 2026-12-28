#include "height_map.h"
#include "../../system/physics.h"
#include "terrain.h"
#include "requirements.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <cmath>

namespace surface {
namespace {
HeightMap mapFor(const QJsonArray& bodies, const QJsonObject& body, const QString& folder) {
    if (folder.isEmpty()) return {{}, {}, "No terrain cache directory supplied."};
    try {
        const auto source = terrain::fromPrinted(bodies, body);
        const auto id = source.metadata["id"].toString();
        const auto name = QDir(folder).absoluteFilePath(QString("height-%1-%2x%3.map").arg(id).arg(terrain::wide).arg(terrain::high));
        if (name.contains('"') || name.contains('\\') || name.contains('\n') || name.contains('\r'))
            return {{}, {}, "The terrain path cannot be quoted in a scene."};
        const auto header = source.mapHeader();
        QFile cached(name);
        if (cached.open(QIODevice::ReadOnly) && cached.size() == header.size() + terrain::wide * terrain::high * 4 &&
            cached.read(header.size()) == header)
            return {name, source.metadata, {}};
        cached.close();
        QSaveFile out(name);
        if (!out.open(QIODevice::WriteOnly)) return {{}, {}, "Cannot open terrain cache. " + out.errorString()};
        source.writeMap(out);
        if (!out.commit()) return {{}, {}, "Cannot save terrain. " + out.errorString()};
        return {name, source.metadata, {}};
    } catch (const std::runtime_error& error) {
        return {{}, {}, QString::fromUtf8(error.what())};
    }
}

} // namespace

bool dryAirless(const QJsonObject& body) {
    const auto field = [&](const char* key, const char* unit = nullptr) {
        const auto row = body[key].toObject();
        if (unit ? row["unit"] != unit : row.contains("unit")) return QJsonValue(QJsonValue::Undefined);
        return row.value("value");
    };
    const auto air = field("air"), pressure = field("pressure", "bar"), cloud = field("cloud");
    return field("ground") == "yes" && field("sea") == 0 &&
        (air == "lost" || air == "frozen") &&
        (!body.contains("pressure") || pressure.isNull() || pressure == 0) &&
        (!body.contains("cloud") || cloud.isNull() || cloud == 0);
}

namespace {
std::optional<int> radiusFor(const QJsonObject& body, const HeightMap& map, QStringList& notes) {
    if (map.file.isEmpty() || !dryAirless(body)) {
        notes << "A physical radius requires a dry, airless height map without clouds.";
        return {};
    }
    const auto radius = body["radius"].toObject();
    const auto metres = radius["unit"] == "earth" ?
        std::round(radius["value"].toDouble() * stars::physics::earthRadius) : 0;
    if (!(metres >= 100000 && metres <= 20000000) || metres != std::round(map.metadata["radiusM"].toDouble())) {
        notes << "The body and height map must agree on a radius between 100000 and 20000000 m.";
        return {};
    }
    return int(metres);
}
} // namespace

MapWriter registerHeightMap(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"height-map"}}, {Need::Edge, "star", "planet"},
                            {Need::Edge, "planet", "moon"}, {Need::Property, "star", "age", "Gyr"}};
    for (const char* kind : {"planet", "moon"}) {
        for (const char* name : {"class", "air", "ice", "sea"}) needs.push_back({Need::Property, kind, name});
        needs.push_back({Need::Property, kind, "balance", "K"});
        needs.push_back({Need::Property, kind, "radius", "earth"});
        needs.push_back({Need::Property, kind, "gravity", "m/s2"});
    }
    if (!offered(module, needs)) return nullptr;
    module.extend("bodies.surface.height-map", needs, [](auto&) {});
    return mapFor;
}

Radius registerRadius(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"height-map", "bare", "air", "cover-zero", "radius"}}};
    for (const char* kind : {"planet", "moon"}) {
        for (const char* key : {"ground", "sea", "air", "cloud"}) needs.push_back({Need::Property, kind, key});
        needs.push_back({Need::Property, kind, "pressure", "bar"});
        needs.push_back({Need::Property, kind, "radius", "earth"});
    }
    if (!offered(module, needs)) return nullptr;
    module.extend("bodies.surface.radius", needs, [](auto&) {});
    return radiusFor;
}
} // namespace surface
