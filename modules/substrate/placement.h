#pragma once

#include "distribution.h"
#include "shore.h"
#include <sample.h>
#include <optional>

namespace substrate {

// Face-local metres. The second axis follows the placement chart, which
// can point south. The four samples lie halfway across the cell from centre.
struct Relief {
    double centreM;
    std::array<double,4> edgesM; // -x, +x, -y, +y
    // Same four directions. Three interior heights from centre to edge.
    using Profile = std::array<std::array<double,3>,4>;
    std::optional<Profile> profileM = {};
};
// Connected rise in metres on -x,+x,-y,+y in the supplied chart.
using Bank = std::array<double,4>;
Bank connectedRise(const Relief&);
struct Cell {
    std::string id; // stable grid revision, face and indices within the host
    double widthM; // square side, twice the radius of the queried disk
    std::optional<Relief> relief = {};
};
struct SurfaceEstimate {
    graph::Point point;
    std::string host;
    uint64_t bodySeed;
    graph::Observation material, phase, slope, cover;
};
SurfaceEstimate estimate(graph::Sample&, const std::string& host);

// Use only for a confirmed rocky host with a partial liquid sea. Missing
// local support or any wet evidence leaves the mineral layer unresolved.
struct Contact {
    double groundM, seaM, grade, wetShare;
    double fineCover, organicCover; // fractions already occupied by soil
};
std::optional<SurfaceEstimate> exposedMineral(const ShoreHost&, const graph::Point&, const Site&, const Contact&);

enum class Support { None, Ground, FrozenSea };
enum class Layer { Block, Chip, Grain };
inline constexpr int chipSizeRevision = 1;
inline constexpr int chipSupplyRevision = 1;
struct FragmentScenario {
    std::string revision;
    // Circular-equivalent plan diameters, from blocks down to grains.
    std::array<double,3> diameterM;
    double minAspect, minThicknessRatio, maxThicknessRatio, burialFraction;
    double blockAreaSpread = 0.; // uniform half-range as a fraction of nominal plan area
    int chipSizing = 0; // 0 keeps fixed chips, revision 1 spans one to two nominal diameters
    int chipSupply = 0; // 1 conditions loose mineral chips on surveyed banks and exposed ground
};
FragmentScenario exampleScenario();
struct Limits { int blocks, chips, grains; };
struct Fragment {
    std::string id;
    Layer layer;
    double eastM, northM; // local axes from cell centre
    std::array<double,3> axesM; // full extents along both axes and up before rotation
    double burialM, turnDeg; // bottom below local support and spin around up
};
struct Placement {
    graph::Observation count; // explicit instances only, independent of unresolved area
    Support support = Support::None;
    std::vector<Fragment> fragments;
    std::optional<Shares> residualCover;
};

Placement placeAtBank(const Cell&, const SurfaceEstimate&, const FragmentScenario&, Limits, const Bank&);
Placement place(const Cell&, const SurfaceEstimate&, const FragmentScenario&, Limits);


// Only a supplied mineral source constrains block sizes. The intact span
// is a bound on the longest unbroken piece, not mean joint spacing.
struct BlockSource {
    double featureSpanM, releaseFraction, intactSpanM;
};
Placement placeFromSource(const Cell&, const SurfaceEstimate&, const FragmentScenario&, Limits, BlockSource);

} // namespace substrate
