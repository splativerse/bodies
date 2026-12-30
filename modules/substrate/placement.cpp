#include "placement.h"
#include <limits>
#include <numeric>

namespace substrate {
Bank connectedRise(const Relief& relief) {
    if (!relief.profileM) throw std::invalid_argument("Missing bank profile");
    Bank rise{};
    for (int i=0; i<4; ++i) {
        double top = relief.centreM;
        bool connected = true;
        for (double z : relief.profileM->at(i)) {
            if (!std::isfinite(z-relief.centreM)) throw std::invalid_argument("Invalid bank profile");
            connected = connected && z>top;
            if (connected) top=z;
        }
        if (!std::isfinite(relief.edgesM[i]-relief.centreM)) throw std::invalid_argument("Invalid bank edge");
        if (connected) top=std::max(top,relief.edgesM[i]);
        rise[i]=top-relief.centreM;
    }
    return rise;
}

namespace {
using graph::Status, graph::Observation;

constexpr int maxTrials = 128; // per layer, independent of display limits
double unit(uint64_t key) { return double(graph::mixed(key) >> 11) * 0x1p-53; }

// Illustrative block exposure, independent of the generated amount of
// loose material. The scale parameters are grades, not transport rates.
struct BlockExposure {
    double chance, xBias, yBias;
    std::optional<double> bankHeightM;

    double at(double x, double y) const {
        return std::clamp(chance*(1 + x*xBias + y*yBias),0.,1.);
    }
};

BlockExposure exposure(const Relief& relief, double widthM, const Bank* measured) {
    double rise[4];
    const double half = widthM/2;
    for (int i=0; i<4; ++i) {
        rise[i] = (relief.edgesM[i]-relief.centreM)/(widthM/2);
        if (!std::isfinite(rise[i])) throw std::invalid_argument("Invalid block relief");
    }
    // Retention includes the downslope side. Only a continuously
    // rising profile can supply a block from higher ground.
    const double bend = ((rise[0]+rise[1])+(rise[2]+rise[3]))/4;
    if (measured) {
        for (int i=0; i<4; ++i) {
            rise[i]=measured->at(i)/half;
            if (!std::isfinite(rise[i]) || rise[i]<0) throw std::invalid_argument("Invalid connected rise");
        }
    }
    // A high bank supplies an opportunity. A convex crest sheds blocks,
    // a break to a gentler slope or a hollow tends to retain them.
    const double bank = std::max({0.,rise[0],rise[1],rise[2],rise[3]});
    const double opportunity = .04+.96*std::clamp(bank/.14,0.,1.);
    const double retention = std::clamp(.45+bend/.04,0.,1.);
    // Bias the existing proposals toward the foot of an uphill bank.
    // Opposing equal banks cancel. Avoid a fixed target at every cell centre.
    const auto up = [&](int i){ return std::max(0.,rise[i]); };
    const double scale = .8/std::max(.04,up(0)+up(1)+up(2)+up(3));
    return {opportunity*retention,scale*(up(1)-up(0)),scale*(up(3)-up(2)),
            measured ? std::optional<double>(bank*half) : std::nullopt};
}

bool valid(const FragmentScenario& scenario) {
    const auto& d = scenario.diameterM;
    return !scenario.revision.empty() && std::isfinite(d[0]) && d[0] > d[1] && d[1] > d[2] && d[2] > 0
        && scenario.blockAreaSpread >= 0 && scenario.blockAreaSpread < 1
        && (scenario.chipSupply==0 || (scenario.chipSupply==chipSupplyRevision && scenario.chipSizing==chipSizeRevision))
        && (scenario.chipSizing==0 || scenario.chipSizing==chipSizeRevision)
        && d[0]*std::sqrt(1-scenario.blockAreaSpread) > d[1]*(scenario.chipSizing ? 2. : 1.)
        && scenario.minAspect > 0 && scenario.minAspect <= 1
        && scenario.minThicknessRatio > 0 && scenario.minThicknessRatio <= scenario.maxThicknessRatio
        && scenario.maxThicknessRatio <= 1 && scenario.burialFraction >= 0 && scenario.burialFraction < 1;
}
} // namespace

SurfaceEstimate estimate(graph::Sample& sample, const std::string& host) {
    return {sample.point,host,surface::relief::bodySeed(sample.graph.seed,host),
            sample.inspect(host,"bodies.substrate-material"),sample.inspect(host,"bodies.substrate-phase"),
            sample.inspect(host,"bodies.substrate-slope"),sample.inspect(host,"bodies.substrate-cover")};
}

std::optional<SurfaceEstimate> exposedMineral(const ShoreHost& host, const graph::Point& point, const Site& here, const Contact& c) {
    auto fraction = [](double v) { return v>=0 && v<=1; };
    if (!(point.radius>0 && point.radius<=128 && here.radiusM>0) ||
        !std::isfinite(c.groundM-c.seaM) || !(std::isfinite(c.grade) && c.grade>=0) ||
        !fraction(c.wetShare) || !fraction(c.fineCover) || !fraction(c.organicCover))
        throw std::invalid_argument("Invalid local mineral contact");
    if (c.wetShare>0) return {};
    const auto centre = shoreContact(host,c.groundM,c.seaM);
    if (centre.material.value.text!="mineral" || centre.phase.value.text!="solid") return {};
    const auto width = point.resolutionM.value_or(2*point.radius);
    auto areas = cover(here,false,c.grade,point.radius,width);
    // Illustrative erosion exposure on soil-bearing ground. A steep,
    // sparsely covered surface exposes more of the underlying debris.
    const double exposed = (.025+.25*std::min(1.,c.grade*3))*(1.-c.organicCover)*(1.-c.fineCover);
    for (size_t i=1;i<areas.size();++i) {
        areas[0] += areas[i]*(1.-exposed);
        areas[i] *= exposed;
    }
    SurfaceEstimate out{point,point.frame,here.seed,centre.material,centre.phase,c.grade,
                        std::vector<double>(areas.begin(),areas.end())};
    out.cover.resolutionM = width;
    out.cover.validity = "Assumed exposed mineral on surveyed dry rock. Weathering and transport unresolved.";
    return out;
}

FragmentScenario exampleScenario() {
    // Illustrative metric classes, no inference of grain size from colour.
    return {"example-1",{1.2,.08,.0015},.6,.35,.75,.25};
}

static Placement distribute(const Cell& cell, const SurfaceEstimate& site, const FragmentScenario& scenario,
                            Limits limits, std::optional<double> sourceLimitM, const Bank* measured = nullptr) {
    if (cell.id.empty() || site.host.empty() || !std::isfinite(cell.widthM) || cell.widthM <= 0 ||
        cell.widthM != 2 * site.point.radius || !valid(scenario) ||
        limits.blocks < 0 || limits.chips < 0 || limits.grains < 0)
        throw std::invalid_argument("Expected a named square at the sampled diameter, a fragment scenario and nonnegative limits");
    const auto unavailable = [](Status status, const char* reason) {
        return Placement{Observation::absent(status,reason),Support::None,{},{}};
    };
    for (auto field : {&site.material,&site.phase})
        if (field->status != Status::Available) return {*field,Support::None,{},{}};
    if (site.phase.value.text == "liquid")
        return unavailable(Status::Inapplicable,"No solid support on liquid");
    if (site.phase.value.text != "solid")
        return unavailable(Status::Unknown,"Unresolved solid phase");
    const auto& material = site.material.value.text;
    const bool sea = material == "water";
    if (!sea && material != "mineral" && material != "ice")
        return unavailable(Status::Unsupported,"No fragment model for this constituent");
    if (sourceLimitM && material != "mineral")
        return unavailable(Status::Inapplicable,"A mineral block source needs mineral support");
    if (!sea) {
        if (site.slope.status != Status::Available) return {site.slope,Support::None,{},{}};
        const auto& grade = site.slope.value;
        if (!grade.is() || grade.isText || !grade.list.empty() || !std::isfinite(grade.number) || grade.number < 0)
            return unavailable(Status::Unknown,"Invalid dry grade");
    }
    if (site.cover.status != Status::Available) return {site.cover,Support::None,{},{}};
    const auto& shares = site.cover.value.list;
    if (shares.size()!=5 || std::any_of(shares.begin(),shares.end(),[](double x){ return !(x >= 0 && x <= 1); }) ||
        std::abs(std::accumulate(shares.begin(),shares.end(),0.)-1.) > 1e-9)
        return unavailable(Status::Unknown,"Invalid substrate area shares");

    Placement out{0.,sea ? Support::FrozenSea : Support::Ground,{},Shares{}};
    auto& residual = *out.residualCover;
    std::copy(shares.begin(),shares.end(),residual.begin());
    out.count.resolutionM = site.cover.resolutionM;
    out.count.validity = sea ? "Illustrative sizes on a level frozen water interface. Grade unresolved."
                             : "Illustrative sizes on dry relief. Local support height unresolved.";

    std::optional<BlockExposure> blocks;
    if (material == "mineral" && cell.relief) {
        Bank local;
        if (!measured && cell.relief->profileM) {
            local = connectedRise(*cell.relief);
            measured = &local;
        }
        blocks = exposure(*cell.relief,cell.widthM,measured);
        out.count.validity = "Mineral block exposure estimated from nearby banks and local relief. No transport history.";
    }
    if (blocks && blocks->bankHeightM)
        out.count.validity += " Assumed local detachment. Sampled uphill rise bounds block thickness.";
    if (sourceLimitM) out.count.validity += " Block spans limited by a supplied source and intact piece size.";
    auto seed = graph::keyed(site.bodySeed,"substrate.fragments/1");
    for (auto part : {&site.point.reality,&site.point.revision,&site.host,&cell.id,&scenario.revision,&material})
        seed = graph::keyed(seed,*part);

    const std::array<int,3> cap{limits.blocks,limits.chips,limits.grains};
    // Reject overlapping major-axis disks. Larger layers reserve their
    // accepted locations even if their lower display budget hides them.
    struct Disk { double x, y, radius; };
    std::vector<Disk> occupied;
    // Count support disks even when coarse delivery hides a large block.
    // This is an illustrative snapshot. Unresolved chips stay in the cover.
    const bool surveyedChips = blocks && scenario.chipSupply==chipSupplyRevision;
    double blockFraction = 0.;
    if (surveyedChips) out.count.validity += " Chip supply from surveyed relief and exposed area.";
    size_t layers = cap.size();
    while (layers && !cap[layers-1]) --layers;
    for (size_t i=0; i<layers; ++i) {
        const double diameter = scenario.diameterM[i];
        const double ratio = diameter / cell.widthM;
        const double areaShare = M_PI / 4 * ratio * ratio;
        if (!(areaShare > 0)) throw std::invalid_argument("Invalid fragment scale");
        int emitted = 0;
        double remaining = shares[i+2];
        int trials = maxTrials;
        if (i==1 && surveyedChips) {
            // Sparse weathering remains on flats. Retentive banks supply
            // coarser debris. Taper smoothly to zero under large blocks.
            const double area = cell.widthM*cell.widthM;
            const double exposure = shares[3]/(shares[3]+.001);
            const double space = std::max(0.,1.-blockFraction/.45);
            const double expected = area/256.*(4.+12.*blocks->chance)*exposure*space;
            trials = int(std::min(double(maxTrials),expected+unit(graph::keyed(seed,"chip-supply/1"))));
        }
        // An incomplete final disk stays in the unresolved field. Bound
        // the loop even when the expected grain count is in the millions.
        for (int slot=0; slot<trials; ++slot) {
            const auto key = graph::mixed(graph::mixed(seed+i)+slot);
            const double aspect = scenario.minAspect + (1-scenario.minAspect)*unit(key+2);
            double scale = i==0 ? 1 + scenario.blockAreaSpread*(2*unit(key+5)-1) : 1;
            if (i==1 && scenario.chipSizing==chipSizeRevision) {
                // Prefer small chips. Use the trial's size draw independently
                // of aspect and thickness. Charge the actual plan area.
                const double u = unit(key+5);
                const double range = surveyedChips ? .45+.55*blocks->chance : 1.;
                const double diameterRatio = 1+range*u*u;
                scale = diameterRatio*diameterRatio;
            }
            const double thicknessRatio = scenario.minThicknessRatio +
                (scenario.maxThicknessRatio-scenario.minThicknessRatio)*unit(key+3);
            if (i==0 && (sourceLimitM || (blocks && blocks->bankHeightM))) {
                // major = diameter * sqrt(scale / aspect). Truncate the
                // distribution before sampling to avoid a pile at the cap.
                // The thickness of the original slab is major * aspect *
                // thicknessRatio. Preserve thin slabs from low banks.
                double limit = sourceLimitM.value_or(std::numeric_limits<double>::infinity());
                if (blocks && blocks->bankHeightM)
                    limit = std::min(limit, *blocks->bankHeightM / (aspect*thicknessRatio));
                const double ratioLimit = limit / diameter;
                const double upper = ratioLimit*ratioLimit*aspect;
                const double lower = 1-scenario.blockAreaSpread;
                if (upper < lower) continue; // no complete block at this aspect
                if (upper < 1+scenario.blockAreaSpread)
                    scale = lower + unit(key+5)*(upper-lower);
            }
            const double share = areaShare*scale;
            if (share > remaining) break;
            remaining -= share; // rejected and hidden trials still reserve their budget
            const double x = cell.widthM*(unit(key)-.5), y = cell.widthM*(unit(key+1)-.5);
            // Reserve rejected area as unresolved. Keep the same proposal
            // IDs and decisions across delivery budgets and worker order.
            if (i == 0 && blocks && unit(key+6) >= blocks->at(2*x/cell.widthM,2*y/cell.widthM))
                continue;
            const double major = diameter*std::sqrt(scale)/std::sqrt(aspect), minor = major*aspect;
            const double radius = .5*major;
            if (std::any_of(occupied.begin(),occupied.end(),[&](const Disk& other) {
                const double dx = x-other.x, dy = y-other.y, gap = radius+other.radius;
                return dx*dx+dy*dy < gap*gap;
            })) continue;
            occupied.push_back({x,y,radius});
            if (i==0 && surveyedChips) blockFraction += share/aspect;
            if (emitted >= cap[i]) continue;
            const double thickness = minor*thicknessRatio;
            out.fragments.push_back({"fragment-1-"+std::to_string(key),static_cast<Layer>(i),x,y,{major,minor,thickness},
                                     thickness*scenario.burialFraction,360*unit(key+4)});
            residual[i+2] -= share;
            if (++emitted == cap[i] && i+1 == layers) break;
        }
    }
    out.count.value = double(out.fragments.size());
    return out;
}

Placement placeAtBank(const Cell& cell, const SurfaceEstimate& site, const FragmentScenario& scenario,
                      Limits limits, const Bank& bank) {
    if (!cell.relief) throw std::invalid_argument("Missing relief at a surveyed bank");
    return distribute(cell,site,scenario,limits,{},&bank);
}

Placement place(const Cell& cell, const SurfaceEstimate& site, const FragmentScenario& scenario, Limits limits) {
    return distribute(cell,site,scenario,limits,{});
}

Placement placeFromSource(const Cell& cell, const SurfaceEstimate& site, const FragmentScenario& scenario,
                          Limits limits, BlockSource source) {
    if (!(std::isfinite(source.featureSpanM) && source.featureSpanM > 0 &&
          std::isfinite(source.intactSpanM) && source.intactSpanM > 0 &&
          source.releaseFraction > 0 && source.releaseFraction <= 1))
        throw std::invalid_argument("Invalid source dimensions or release fraction");
    return distribute(cell,site,scenario,limits,
                      std::min(source.featureSpanM*source.releaseFraction,source.intactSpanM));
}
} // namespace substrate
