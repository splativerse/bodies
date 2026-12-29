#pragma once
#include "sample.h"

namespace substrate {
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerProviders(graph::Module&, graph::Providers&, Project);
// Project a five-part cover observation onto a circular tangent footprint.
// The result holds square metres of blocks, chips and fines before placement.
graph::Observation fragmentArea(const graph::Observation& cover, double radiusM);
void registerFragmentArea(graph::Module&, graph::Providers&);
struct SurfaceEstimate;
struct Cell;
struct FragmentScenario;
struct Limits;
struct Placement;
// Register against a 17-height profile in metres. The centre and four edges
// precede three intermediate heights in each chart direction.
void registerBankRise(graph::Module&, graph::Providers&);
// Worker profile, independent of the optional regional survey grid.
void registerFragmentPlacement(graph::Module&, graph::Providers&);
graph::Providers bindCell(graph::Providers, const Cell&, const SurfaceEstimate&, const FragmentScenario&, Limits);
std::shared_ptr<const Placement> placedFragments(graph::Sample&);
// The terrain normal belongs to this cell centre in the host frame.
SurfaceEstimate estimateAtGrade(graph::Graph&, graph::Providers, graph::Point, double grade);
} // namespace substrate
