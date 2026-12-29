#pragma once
#include "sample.h"

namespace substrate {
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerProviders(graph::Module&, graph::Providers&, Project);
// Project a five-part cover observation onto a circular tangent footprint.
// The result holds square metres of blocks, chips and fines before placement.
graph::Observation fragmentArea(const graph::Observation& cover, double radiusM);
void registerFragmentArea(graph::Module&, graph::Providers&);
// The terrain normal belongs to this cell centre in the host frame.
struct SurfaceEstimate;
SurfaceEstimate estimateAtGrade(graph::Graph&, graph::Providers, graph::Point, double grade);
} // namespace substrate
