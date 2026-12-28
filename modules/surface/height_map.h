#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <optional>

namespace graph { struct Module; }

namespace surface {
// The host supplies a map directory. This adapter only runs for a local
// dry surface after the selected renderer advertises planet height-map.
struct HeightMap {
    QString file;
    QJsonObject metadata;
    QString reason;
};
using MapWriter = HeightMap (*)(const QJsonArray&, const QJsonObject&, const QString&);
MapWriter registerHeightMap(graph::Module& module);
bool dryAirless(const QJsonObject& body);
// A surface can have metric relief even when its renderer needs the legacy
// reference sphere. Resolve this separately before building any viewpoints.
using Radius = std::optional<int> (*)(const QJsonObject&, const HeightMap&, QStringList&);
Radius registerRadius(graph::Module& module);
} // namespace surface
