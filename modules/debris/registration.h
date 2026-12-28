#pragma once
#include "graph.h"

namespace debris {
// Catalogue requirements are identical for orbit samples and aggregate rays.
inline std::vector<graph::Requirement> registerSample(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> physics{
        {Need::Property, "star", "mass", "earth"},
        {Need::Property, "belt", "inner", "km"}, {Need::Property, "belt", "outer", "km"},
        {Need::Property, "belt", "mass", "earth"}, {Need::Property, "belt", "largest", "m"},
        {Need::Property, "belt", "inclination", "degree"}, {Need::Property, "belt", "eccentricity"},
        {Need::Property, "belt", "ice"}, {Need::Property, "belt", "bodies"}};
    module.extend("bodies.debris.sample", physics, [](auto&) {});
    return physics;
}
} // namespace debris
