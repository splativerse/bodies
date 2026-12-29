#pragma once
#include "sample.h"
#include "plates.h"
#include "../landform/landform.h"
#include <QJsonObject>
#include <QString>

namespace surface {
// Typed evidence behind the wet-share scalar. Reuse the validated centre
// and baselines for other providers without round-tripping serialized rows.
struct Footprint {
    double latitudeDeg, longitudeDeg, referenceRadiusM;
    double groundM, seaLevelM, grade;
    bool inundated;
    std::optional<landform::CardinalHeights> cardinal = {};
};
using Location = std::array<double,2>; // latitude and longitude in degrees
// One terrain construction for a bounded set of observations. All must
// confirm their coordinates, order and filter before any can be consumed.
std::vector<graph::Observation> footprints(const QString& probe, const PlateSea& plates,
    const std::vector<Location>& locations, double radius, double cell);

// The frame resolver supplies latitude and longitude in degrees only for
// the host of this request. Only this target can contribute terrain evidence.
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerShoreline(graph::Module&, graph::Providers&, Project, const QString& probe, QJsonObject& evidence);
// Register after optional shoreline discovery. Dry relief works without a probe.
void registerLandform(graph::Module&, graph::Providers&, Project);
} // namespace surface
