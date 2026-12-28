#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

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
} // namespace surface
