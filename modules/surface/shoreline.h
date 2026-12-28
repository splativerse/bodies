#pragma once
#include "sample.h"
#include <QJsonObject>
#include <QString>

namespace surface {
// A single query can have many targets but only one direct geographic parent.
// The host owns the evidence for that request.
void registerShoreline(graph::Module&, graph::Providers&, const QString& probe, QJsonObject& evidence);
} // namespace surface
