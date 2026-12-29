#pragma once
#include "shoreline.h"
#include "relief.h"
#include "../../system/places.h"
#include <variant>

namespace surface {
struct DryField {
    relief::Shape shape;
    double radiusM, limitM;
};
using DryResult = std::variant<DryField, graph::Observation>;
DryResult dryField(graph::Sample&, graph::Entry&);

// A bounded azimuthal equidistant grid. x increases east, y north.
// Sea level and terrain heights share a single reference sphere.
struct Landscape {
    int side;
    double radiusM, spacingM;
    places::Vec east, up, north;
    std::optional<double> seaLevelM;
    std::vector<double> groundM;
};
void registerLandscape(graph::Module&, graph::Providers&, Project, const QString& probe);
}
