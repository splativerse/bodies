#pragma once
#include "graph.h"
#include <QJsonObject>
#include <QStringList>

namespace surface {
// Reads one resolved entry. Scene text and diagnostics belong to this request.
using Adapter = void (*)(const QJsonObject&, QString& scene, QStringList& said);
Adapter registerGravity(graph::Module& module);
} // namespace surface
