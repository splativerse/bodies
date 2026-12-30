#pragma once
#include <life/entity.h>
#include <life/placement.h>
#include <array>
#include <optional>

namespace land {

// Body-fixed unit direction at each cell centre. Elevations use the
// same reference sphere, grade is rise/run and wetShare is in [0,1].
struct RegionCell {
    std::array<double,3> up;
    double groundM, seaLevelM, grade, wetShare;
};
struct Region {
    int face, x, z; // tangent cube, level zero, 65536 regions per face axis
    double radiusM;
    std::array<RegionCell,64> cells; // 8 x 8 in +z row order, +x within each row
    // Optional outer ring of the 10 x 10 survey, in row order with the
    // centre 8 x 8 skipped. Its corner beyond a cube vertex is unused.
    std::optional<std::array<RegionCell,36>> halo{};
    // In a canopy survey, x and z index a tile 2^surveyLevel regions
    // wide. Each observation represents one central planting plot.
    // Returned offsets remain in the 8 x 8 sample chart, never world IDs.
    int surveyLevel = 0;
    int placementRevision = life::placementRevision;
    // Earlier stream manifests evaluated all halo roots in the request
    // chart, even when two neighbours shared an edge at a cube vertex.
    bool ownerHalo = true;
    // Streams without rootContactRevision retain per-cell placement.
    bool rootContact = true;
    bool inspectCanopy = false;
};
struct CellAddress {
    int face, x, z; // 524288 cells per face axis
    unsigned turns; // rotate offsets from owning cell to request axes
};
std::optional<CellAddress> cellAddress(int face, int x, int z);
struct RegionPopulation {
    // Full pages keep the immutable life.population result. Canopy
    // requests are partial surveys and never publish a patch census.
    std::shared_ptr<const life::Population> population;
    std::vector<life::Entity> canopy;
    struct CanopyCell { life::CanopyDemand demand; int established = 0; };
    std::vector<std::optional<CanopyCell>> canopyCells;
    // Nominal chart metres from the northwest corner. East is +x in
    // [0,128), north is -z in (-128,0]. Heights are physical metres.
    const std::vector<life::Entity>& entities() const {
        return population ? population->entities() : canopy;
    }
    std::array<double,64> fines{}, mat{}; // area fractions in input cell order
    // A shoot can name a primary root owned by another region.
    // population->externalParents uses the same key for its owner.
    std::string key;
};

// Optional, page-local inspection of decisions after life::place. Use the
// same nominal coordinates as the census. Clip rectangles are half open
// so a disk can be partitioned without counting a candidate twice.
struct RegionTrace {
    double x, z, radius;
    int limit;
    std::array<double,4> clip{0,0,128,128};
    struct Decision {
        std::string id, lineage, parent, outcome;
        double x, z, rooting;
        int cell;
        std::optional<double> fine, fraction, ceilingM;
    };
    std::vector<Decision> decisions{};
    int considered = 0;
    void reset();
    bool contains(double east, double south) const;
};

// Woody-only requests keep the same canopy, omit ground entities and
// leave the two area grids unused.
RegionPopulation resolveRegion(graph::Graph&, graph::Entry&, const Region&,
                               const std::string& reality, const std::string& revision, double seconds,
                               bool woodyOnly = false, RegionTrace* trace = nullptr);
} // namespace land
