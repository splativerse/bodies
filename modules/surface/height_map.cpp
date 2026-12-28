#include "height_map.h"
#include "terrain.h"
#include "graph.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>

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

MapWriter registerHeightMap(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet"}, {Need::Edge, "star", "planet"},
                            {Need::Edge, "planet", "moon"}, {Need::Property, "star", "age", "Gyr"}};
    for (const char* kind : {"planet", "moon"}) {
        for (const char* name : {"class", "air", "ice", "sea"}) needs.push_back({Need::Property, kind, name});
        needs.push_back({Need::Property, kind, "balance", "K"});
        needs.push_back({Need::Property, kind, "radius", "earth"});
        needs.push_back({Need::Property, kind, "gravity", "m/s2"});
    }
    module.extend("bodies.surface.height-map", needs, [](auto&) {});
    return mapFor;
}
} // namespace surface
