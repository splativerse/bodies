#pragma once
#include "sample.h"
#include <QJsonObject>
#include <QString>

namespace surface {
// The frame resolver supplies latitude and longitude in degrees only for
// the host of this request. Only this target can contribute terrain evidence.
// Typed evidence behind the wet-share scalar. Reuse the validated centre
// and baselines for other providers without round-tripping serialized rows.
struct Footprint {
    double latitudeDeg, longitudeDeg, referenceRadiusM;
    double groundM, seaLevelM, grade;
    bool inundated;
};
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerShoreline(graph::Module&, graph::Providers&, Project, const QString& probe, QJsonObject& evidence);
} // namespace surface
