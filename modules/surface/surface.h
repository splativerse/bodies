#pragma once
#include "graph.h"
#include <QJsonObject>
#include <QStringList>
#include <optional>

namespace surface {
// Reads one resolved entry. Scene text and diagnostics belong to this request.
using Adapter = void (*)(const QJsonObject&, QString& scene, QStringList& said);
Adapter registerGravity(graph::Module& module);
using AirColumn = std::optional<double> (*)(const QJsonObject&);
AirColumn registerAirColumn(graph::Module& module);
} // namespace surface
