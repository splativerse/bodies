#pragma once
#include "../system/stars.h"
#include "../system/places.h"
#include "sample.h"

namespace frames {
constexpr graph::Kinds Scene = 32;
// An opt-in extension. The original system module and its saved files are unchanged.
const graph::Module& world();
void validate(graph::Graph& graph, const std::string& id);
// Latitude and longitude in degrees at the radial centre of a surface query.
graph::Observation radialSite(graph::Sample&, graph::Entry& body);
void registerProviders(graph::Providers& providers);
} // namespace frames
