#pragma once
#include "../system/stars.h"
#include "../system/places.h"
#include "sample.h"

namespace frames {
// A missing physical input prevents only observations which depend on it.
// Frame identity, scene placement and schema validation still fail the query.
struct Unavailable : std::invalid_argument {
    graph::Status status;
    Unavailable(graph::Status status, const std::string& reason)
        : std::invalid_argument(reason), status(status) {}
};
constexpr graph::Kinds Scene = 32;
// An opt-in extension. The original system module and its saved files are unchanged.
const graph::Module& world();
graph::Module world(graph::Module base);
void validate(graph::Graph& graph, const std::string& id);
// Primary-centric orbital state used by both frame transforms and climate.
places::Path planetaryOrbit(graph::Graph&, graph::Entry& planet, double seconds);
// Latitude and longitude in degrees at the radial centre of a surface query.
graph::Observation radialSite(graph::Sample&, graph::Entry& body);
void registerProviders(graph::Providers& providers);
} // namespace frames
