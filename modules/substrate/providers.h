#pragma once
#include "sample.h"

namespace substrate {
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerProviders(graph::Module&, graph::Providers&, Project);
// The terrain normal belongs to this cell centre in the host frame.
struct SurfaceEstimate;
SurfaceEstimate estimateAtGrade(graph::Graph&, graph::Providers, graph::Point, double grade);
} // namespace substrate
