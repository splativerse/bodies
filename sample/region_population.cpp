#include "region_population.h"
#include "ground_cover.h"
#include "land_site.h"
#include "../modules/surface/shoreline.h"
#include "../system/stars.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <stdexcept>

namespace land {
namespace {
constexpr int span = 8, pitch = 16, width = span*pitch, faceRegions = 65536;
constexpr double degree = 180./std::numbers::pi;
using Growth = std::shared_ptr<const life::GrowthReport>;

constexpr int faceCells = span*faceRegions, side = span+2;
bool inside(int col,int row) { return col>=0 && row>=0 && col<span && row<span; }

// Signed basis directions in body axes (X=1,Y=2,Z=3).
struct Frame { int up, east, south; };
constexpr Frame frames[] = {{1,-3,-2},{-1,3,-2},{2,1,3},{-2,1,-3},{3,1,-2},{-3,-1,-2}};

// Centre of the addressed square on the reference sphere, independent
// of which terrain samples are dry or have living members.
std::array<double,3> centre(const Region& region) {
    const auto slope = [](int i) { return std::tan(((i+.5)/faceRegions-.5)*std::numbers::pi/2); };
    const double u = slope(region.x), v = slope(region.z);
    const auto frame = frames[region.face];
    const double r = region.radiusM/std::hypot(1.,u,v);
    std::array<double,3> point;
    auto set = [&](int axis,double value) { point[std::abs(axis)-1] = axis<0 ? -value : value; };
    set(frame.up,r);
    set(frame.east,r*u);
    set(frame.south,r*v);
    return point;
}

// Exact quarter turns transport a local offset across folded chart axes.
std::array<double,2> rotate(double x, double z, unsigned turns) {
    switch (turns%4) {
        case 1: return {-z,x};
        case 2: return {-x,-z};
        case 3: return {z,-x};
        default: return {x,z};
    }
}
} // namespace

std::optional<CellAddress> cellAddress(int face, int x, int z) {
    if (face<0 || face>=6 || x< -1 || z< -1 || x>faceCells || z>faceCells)
        throw std::invalid_argument("Invalid cell in one-cell cube border");
    const bool offX = x<0 || x==faceCells, offZ = z<0 || z==faceCells;
    if (offX && offZ) return {}; // three faces meet. There is no diagonal cell.
    if (!offX && !offZ) return CellAddress{face,x,z,0};
    const auto here = frames[face];
    const int outward = offX ? (x<0 ? -here.east : here.east) : (z<0 ? -here.south : here.south);
    const int neighbor = 2*(std::abs(outward)-1)+(outward<0);
    const auto there = frames[neighbor];
    const auto coordinate = [&](int axis) {
        if (axis==here.up) return faceCells-1;
        if (axis==-here.up) return 0;
        if (axis==here.east) return x;
        if (axis==-here.east) return faceCells-1-x;
        return axis==here.south ? z : faceCells-1-z;
    };
    const int east = there.east==here.up ? -outward : there.east==-here.up ? outward : there.east;
    const unsigned turns = east==here.east ? 0 : east==here.south ? 1 : east==-here.east ? 2 : 3;
    return CellAddress{neighbor,coordinate(there.east),coordinate(there.south),turns};
}

namespace {
struct RegionPlot {
    int col, row;
    std::optional<CellAddress> owner;
    Growth growth;
    double rooting = 0, tuftCover = 0;
};

struct Field {
    std::array<RegionPlot,side*side> plots{};
    double pitchM;
    bool border, ownerHalo;
    std::array<std::string,6> faces;
    std::array<std::uint64_t,6> soilSeeds;

    RegionPlot& at(int x,int z) { return plots[(z+1)*side+x+1]; }

    std::string pageKey(int face,int x,int z) const {
        return faces[face]+"/"+std::to_string(x)+"/"+std::to_string(z);
    }

    // Project the same point into this cell's own chart, including
    // neighbouring cells whose axes run in a different direction.
    std::array<double,2> position(const RegionPlot& p,double x,double z) const {
        const auto& cell = *p.owner;
        const auto [dx,dz] = rotate(x-(p.col+.5)*pitchM,z-(p.row+.5)*pitchM,4-cell.turns);
        return {(cell.x+.5-faceCells/2)*pitchM+dx,(faceCells/2-cell.z-.5)*pitchM-dz};
    }

    double fine(double x, double z) {
        const int pad = border ? 1 : 0;
        auto axis = [pad](double a) { return std::clamp(a-.5,double(-pad),double(span-1+pad)); };
        const double u = axis(x/pitchM), v = axis(z/pitchM);
        const int i = std::min(int(std::floor(u)),span-2+pad), j = std::min(int(std::floor(v)),span-2+pad);
        auto weight = [&](const RegionPlot& p,double px,double pz) {
            const auto [east,north] = position(p,px,pz);
            return soil::fineWeight(soilSeeds[p.owner->face],east,north);
        };
        // Blend each face's field over the same interval as soil
        // support. Within a face only one evaluation is necessary.
        const auto &a = at(i,j), &b = at(i+1,j), &c = at(i,j+1), &d = at(i+1,j+1);
        const bool same = a.owner && b.owner && c.owner && d.owner &&
            a.owner->face==b.owner->face && a.owner->face==c.owner->face && a.owner->face==d.owner->face;
        auto share = [&](const RegionPlot& p) { return same ? p.rooting : p.owner ? p.rooting*weight(p,x,z) : 0.; };
        std::array<double,4> values{share(a),share(b),share(c),share(d)};
        if (ownerHalo && !(a.owner && b.owner && c.owner && d.owner)) {
            // At the vertex the two halo faces touch each other. Unfold
            // their shared edge directly when evaluating a borrowed root
            // or shoot. The empty quadrant moves opposite the point's face.
            const double vx = (i+1)*pitchM, vz = (j+1)*pitchM;
            const int sx = i<0 ? 1 : -1, sz = j<0 ? 1 : -1;
            const double dx = sx*(x-vx), dz = sz*(z-vz);
            if (dx<0 || dz<0) {
                // Bit 0 selects the right column, bit 1 the bottom row.
                const int empty = (sx<0) + 2*(sz<0);
                const int other = empty ^ (dx<0 ? 1 : 2);
                const auto& p = at(i+other%2,j+other/2);
                const double px = vx+sx*(dx<0 ? -dz : dz);
                const double pz = vz+sz*(dx<0 ? dx : -dx);
                values[empty] = p.rooting*weight(p,px,pz);
                values[other] = 0.;
            }
        }
        const double blend = std::lerp(std::lerp(values[0],values[1],u-i),std::lerp(values[2],values[3],u-i),v-j);
        return same ? blend*weight(a,x,z) : blend;
    }
};

// Copy the registry once for this survey. Each sample finishes before
// the next cell replaces the observation, even at equal directions.
void survey(graph::Graph& world, graph::Entry& host, const Region& region,
            const std::string& reality, const std::string& revision, double seconds, Field& field,
            graph::Providers rules) {
    auto wet = graph::Observation::absent(graph::Status::Missing,"No regional cell bound");
    rules.add({"ray.terrain.wet-share","1",stars::Planet,
        [&wet](auto&,auto&){ return wet; },true,true,"1","Measured regional wet fraction"});
    unsigned edge = 0;
    for (int row=-1; row<=span; ++row) for (int col=-1; col<=span; ++col) {
        const bool local = inside(col,row);
        if (!local && !field.border) continue;
        const auto& c = local ? region.cells[row*span+col] : region.halo->at(edge++);
        auto& plot = field.at(col,row);
        plot.col = col;
        plot.row = row;
        const int stride = 1 << region.surveyLevel;
        plot.owner = cellAddress(region.face,(region.x*span+col)*stride+stride/2,
                                  (region.z*span+row)*stride+stride/2);
        if (!plot.owner) continue;
        const auto [x,y,z] = c.up;
        if (!(std::abs(std::hypot(x,y,z)-1.) < 1e-5) || !std::isfinite(c.groundM) ||
            !std::isfinite(c.seaLevelM) || !(region.radiusM+c.groundM > 0) ||
            !(c.grade >= 0 && std::isfinite(c.grade)) || !(c.wetShare >= 0 && c.wetShare <= 1))
            throw std::invalid_argument("Invalid terrain measurement in cell " + std::to_string(row*span+col));
        if (c.groundM <= c.seaLevelM || c.wetShare == 1.) continue;
        wet = graph::Observation(c.wetShare);
        wet.resolutionM = field.pitchM;
        wet.value.whole = std::make_shared<const surface::Footprint>(surface::Footprint{
            degree*std::atan2(y,std::hypot(x,z)),degree*std::atan2(x,z),region.radiusM,
            c.groundM,c.seaLevelM,c.grade,false});
        const auto r = region.radiusM+c.groundM;
        graph::Sample query(world,rules,{host.id,{r*x,r*y,r*z},seconds,.5*field.pitchM,field.pitchM,reality,revision});
        const auto& soil = query.inspect(host.id,"bodies.soil-rooting");
        if (!soil.value.is()) throw std::runtime_error("Unresolved regional soil: "+soil.value.none);
        plot.rooting = soil.value.number;
        const auto& growth = query.inspect(host.id,"life.growth");
        if (growth.status == graph::Status::Inapplicable) continue; // no liquid season
        if (!growth.value.whole) throw std::runtime_error("Unresolved regional growth: "+growth.value.none);
        plot.growth = std::static_pointer_cast<const life::GrowthReport>(growth.value.whole);
    }
}

struct Candidate {
    life::Placement root;
    const RegionPlot* plot;
    double x, z; // metres in the receiving chart

    const life::GrowthShape& shape() const { return plot->growth->shapes[root.shape]; }
};

// Only stems within a stem gap of a cell edge can touch a neighbour.
// Evaluate each occupied edge in its owner's chart. At a cube vertex the
// two borrowed strips share an edge that looks diagonal to the requester.
std::vector<bool> contacts(const std::vector<Candidate>& roots, double pitchM) {
    using Key = std::array<int,3>;
    std::map<Key,std::vector<size_t>> edges;
    for (size_t i=0; i<roots.size(); ++i) {
        const auto& p = roots[i].root;
        if (std::max(std::abs(p.eastM),std::abs(p.northM)) < .5*pitchM-life::stemGapM) continue;
        const auto& cell = *roots[i].plot->owner;
        edges[{cell.face,cell.x,cell.z}].push_back(i);
    }
    std::vector<bool> excluded(roots.size());
    std::vector<life::RootContact> local;
    for (const auto& [key,own] : edges) {
        local.clear();
        const auto [face,x,z] = key;
        for (auto i : own) {
            const auto& p = roots[i].root;
            local.push_back({p.id,roots[i].shape().stratum,p.eastM,p.northM});
        }
        for (int j=-1; j<=1; ++j) for (int i=-1; i<=1; ++i) {
            if (!i && !j) continue;
            const auto other = cellAddress(face,x+i,z+j);
            if (!other) continue;
            const auto it = edges.find({other->face,other->x,other->z});
            if (it==edges.end()) continue;
            for (auto n : it->second) {
                const auto& p = roots[n].root;
                const auto [u,v] = rotate(p.eastM,p.northM,other->turns);
                local.push_back({p.id,roots[n].shape().stratum,i*pitchM+u,j*pitchM+v});
            }
        }
        if (local.size()==own.size()) continue;
        const auto lost = life::excludedRoots(local);
        for (size_t k=0; k<own.size(); ++k) excluded[own[k]] = lost[k];
    }
    return excluded;
}

// Integrate each tuft's Gaussian deposit over the cells it overlaps.
// Do this before reducing the layer to a saturated area fraction.
void deposit(std::array<double,64>& layer, double x, double z, double height, double pitchM) {
    const double sigma = matRadiusM(height);
    const double h = sigma/pitchM, reach = 2.5*h;
    const auto cdf = [h](double t) { return .5*std::erf(t/(std::numbers::sqrt2*h)); };
    const int firstX = std::max(0,int(x-reach)), lastX = std::min(span-1,int(x+reach));
    const int firstZ = std::max(0,int(z-reach)), lastZ = std::min(span-1,int(z+reach));
    const double area = 2*std::numbers::pi*h*h;
    for (int j=firstZ; j<=lastZ; ++j) {
        const double row = area*(cdf(j+1-z)-cdf(j-z));
        for (int i=firstX; i<=lastX; ++i) layer[j*span+i] += row*(cdf(i+1-x)-cdf(i-x));
    }
}
} // namespace

void RegionTrace::reset() {
    const auto [left,top,right,bottom] = clip;
    if (!(radius>0 && radius<=16 && x>=-radius && x<=width+radius && z>=-radius && z<=width+radius &&
          limit>=1 && limit<=256 && left>=0 && left<right && right<=width &&
          top>=0 && top<bottom && bottom<=width))
        throw std::invalid_argument("Expected a page-local disk up to 16 nominal metres and 1 to 256 decisions");
    decisions.clear();
    considered = 0;
}

bool RegionTrace::contains(double east, double south) const {
    return east>=clip[0] && south>=clip[1] && east<clip[2] && south<clip[3] &&
           std::hypot(east-x,south-z)<=radius;
}

RegionPopulation resolveRegion(graph::Graph& world, graph::Entry& host, const Region& region,
                               const std::string& reality, const std::string& revision, double seconds,
                               bool woodyOnly, RegionTrace* trace) {
    if (trace) {
        if (woodyOnly || region.surveyLevel || !region.halo)
            throw std::invalid_argument("Population decisions require a full page with its halo");
        trace->reset();
    }
    if (host.kind != stars::Planet || world.find(host.id) != &host || !world.there(host) ||
        reality.empty() || revision.empty() || !std::isfinite(seconds))
        throw std::invalid_argument("Expected a present planet, reality, generation revision and finite epoch");
    if (region.surveyLevel < 0 || region.surveyLevel > 9 ||
        (region.surveyLevel && (!woodyOnly || region.halo ||
         region.x >= (faceRegions >> region.surveyLevel) || region.z >= (faceRegions >> region.surveyLevel))))
        throw std::invalid_argument("Expected a bounded canopy survey without a halo");
    const double scale = region.radiusM/surface::terrainRadiusM;
    if (region.face < 0 || region.face >= 6 || region.x < 0 || region.z < 0 ||
        region.x >= faceRegions || region.z >= faceRegions || !(scale > 0 && scale*width*faceRegions/2 <= 1e9))
        throw std::invalid_argument("Invalid level-zero region or unsupported body radius");

    const auto key = graph::keyed(graph::keyed(graph::keyed(host.seed,reality),revision),host.id);
    Field field;
    field.pitchM = pitch*scale;
    // A distant survey samples separated plots. Their neighbours in the
    // reduction grid are not neighbours on the ground.
    const bool compete = region.rootContact && !region.surveyLevel;
    field.border = region.halo.has_value() && (!woodyOnly || compete);
    field.ownerHalo = region.ownerHalo;
    for (int face=0; face<6; ++face) {
        field.faces[face] = "land/1/"+std::to_string(key)+"/"+std::to_string(face);
        field.soilSeeds[face] = graph::keyed(key,field.faces[face]);
    }
    auto module = world.module;
    graph::Providers land;
    registerProviders(module,land);
    survey(world,host,region,reality,revision,seconds,field,land);

    // Never retain rejected records outside the requested footprint.
    // Use owner pages only. Halo candidates still participate in competition.
    auto record = [&](const RegionPlot& plot, double x, double z, const std::string& id,
                      const std::string& lineage, const char* reason, const life::GrowthShape* shape,
                      const std::string& parent, bool soilTest) {
        if (!inside(plot.col,plot.row) || !trace->contains(x/scale,z/scale)) return;
        if (++trace->considered > trace->limit) return;
        RegionTrace::Decision d{id,lineage,parent,reason,x/scale,z/scale,plot.rooting,
                                plot.row*span+plot.col,{},{},{}};
        if (soilTest) d.fine=field.fine(x,z);
        if (shape) {
            d.fraction=shape->fraction;
            d.ceilingM=shape->heightM;
        }
        trace->decisions.push_back(std::move(d));
    };
    RegionPopulation out;
    if (region.inspectCanopy) out.canopyCells.resize(span*span);
    std::vector<life::Entity> members;
    life::ExternalParents links;
    std::vector<life::Stem> stems;
    struct Source { const life::GrowthShape& shape; const RegionPlot& plot; };
    std::vector<Source> sources;
    std::vector<Candidate> roots;
    roots.reserve(woodyOnly ? 512 : 8192);
    const double half = .5*width*scale;
    for (auto& plot : field.plots) {
        if (!plot.owner) continue;
        const int col = plot.col, row = plot.row;
        const bool local = inside(col,row);
        if (local && !woodyOnly && plot.rooting>0) {
            // Stratified area estimate. Establishment samples the same field
            // at the actual candidate, independent of this reduction.
            for (int b=0; b<4; ++b) for (int a=0; a<4; ++a)
                out.fines[row*span+col] += field.fine((col+(a+.5)/4)*field.pitchM,(row+(b+.5)/4)*field.pitchM)/16;
        }
        if (!plot.growth) continue;
        const auto& cell = *plot.owner;
        const auto id = field.pageKey(cell.face,cell.x/span,cell.z/span)+"/"+std::to_string(cell.z%span*span+cell.x%span);
        const auto& growth = *plot.growth;
        const auto population = forPlacement(growth,plot.tuftCover);
        // Life preserves ground competition in the placement order even
        // when the caller only wants the canopy.
        auto* demand = region.inspectCanopy && local ? &out.canopyCells[row*span+col].emplace().demand : nullptr;
        const int limit = region.placementRevision == life::habitatPlacementRevision ? 12 : 6;
        for (auto& p : life::place(population,id,field.pitchM,limit,woodyOnly ? 0 : 128,region.placementRevision,demand)) {
            const auto& shape = growth.shapes[p.shape];
            const auto [dx,dz] = rotate(p.eastM,p.northM,cell.turns);
            const double x = (col+.5)*field.pitchM+dx, z = (row+.5)*field.pitchM+dz;
            // Keep one additional stem gap for neighbours that can veto
            // a borrowed parent but cannot reach this region themselves.
            const double margin = 4. + (compete ? life::stemGapM : 0.);
            if (!local && std::max(std::abs(x-half),std::abs(z-half))>half+margin) continue;
            if (shape.form==life::Form::Tuft && !life::establishTuft(field.fine(x,z),p.id)) {
                if (trace) record(plot,x,z,p.id,shape.lineageId,"soil",&shape,{},true);
                continue;
            }
            roots.push_back({std::move(p),&plot,x,z});
        }
    }
    const auto lost = compete ? contacts(roots,field.pitchM) : std::vector<bool>{};
    for (size_t i=0; i<roots.size(); ++i) {
        const auto& [p,plot,x,z] = roots[i];
        const bool excluded = compete && lost[i];
        if (trace) {
            const auto& shape = roots[i].shape();
            record(*plot,x,z,p.id,shape.lineageId,excluded ? "contact" : "established",
                   &shape,{},shape.form==life::Form::Tuft);
        }
        if (excluded) continue;
        const bool local = inside(plot->col,plot->row);
        if (!local && (woodyOnly || std::max(std::abs(x-half),std::abs(z-half))>half+4.)) continue;
        const auto& shape = roots[i].shape();
        const bool tuft = shape.form==life::Form::Tuft;
        if (region.inspectCanopy && local && shape.stratum == life::Stratum::Canopy)
            ++out.canopyCells[plot->row*span+plot->col]->established;
        const double height = stageHeight(*plot->growth,shape,p.id);
        if (tuft) deposit(out.mat,x/field.pitchM,z/field.pitchM,height,field.pitchM);
        if (!woodyOnly) {
            stems.push_back({p.id,x-half,z-half,tuft ? height : 0.,tuft ? shape.fraction : 0.,plot->owner->turns});
            sources.push_back({shape,*plot});
        }
        if (local) members.push_back({p.id,shape.lineageId,{},shape.form,shape.stratum,
                                      x/scale,-z/scale,p.turnDeg,height,tuft});
    }
    if (woodyOnly) {
        out.canopy = std::move(members);
        return out;
    }
    const double pad = field.border ? field.pitchM : 0.;
    for (auto shoot : life::spread(stems,2*(half+pad),8*stems.size())) {
        const double x = shoot.eastM+half, z = shoot.northM+half;
        const int col = int(std::floor(x/field.pitchM)), row = int(std::floor(z/field.pitchM));
        if (col < -1 || col>span || row < -1 || row>span) continue;
        auto& plot = field.at(col,row);
        const auto& source = sources[shoot.parent];
        const auto& parentId = stems[shoot.parent].id;
        if (!plot.growth || !life::establishTuft(field.fine(x,z),shoot.id)) {
            if (trace) record(plot,x,z,shoot.id,source.shape.lineageId,plot.growth ? "soil" : "no-growth",
                              nullptr,parentId,bool(plot.growth));
            continue;
        }
        const auto& owner = *source.plot.owner;
        const auto& cell = *plot.owner;
        // The parent supplies identity. The destination cell supplies
        // the growth ceiling and cover, even across a region boundary.
        const auto& shapes = plot.growth->shapes;
        const auto target = std::find_if(shapes.begin(),shapes.end(),[&](const auto& shape) {
            return shape.lineageId == source.shape.lineageId;
        });
        if (trace) record(plot,x,z,shoot.id,source.shape.lineageId,
                          target==shapes.end() ? "no-lineage" : "established",
                          target==shapes.end() ? nullptr : &*target,parentId,true);
        if (target == shapes.end()) continue;
        shoot.heightM = std::min(shoot.heightM,target->heightM);
        const auto [east,north] = field.position(plot,x,z);
        shoot.eastM = east;
        shoot.northM = north;
        const auto stand = life::stand(shoot,field.faces[cell.face],target->heightM,std::min(1.,plot.tuftCover));
        deposit(out.mat,x/field.pitchM,z/field.pitchM,stand.heightM,field.pitchM);
        if (!inside(col,row)) continue;
        if (!inside(source.plot.col,source.plot.row) && !links.contains(parentId))
            links.emplace(parentId,life::ExternalPrimary{field.pageKey(owner.face,owner.x/span,owner.z/span),
                                                        source.shape.lineageId,source.shape.form,source.shape.stratum});
        members.push_back({shoot.id,target->lineageId,parentId,target->form,target->stratum,
                                x/scale,-z/scale,shoot.turnDeg,stand.heightM,stand.dense});
    }
    for (int i=0; i<64; ++i)
        out.mat[i] = (1.-std::exp(-1.4*out.mat[i]))*std::min(1.,out.fines[i]*255./104.);

    const graph::Point origin{host.id,centre(region),seconds,half,field.pitchM,reality,revision};
    const auto pool = graph::Sample(world,land,origin).inspect(host.id,"life.pool");
    if (pool.status==graph::Status::Inapplicable && members.empty()) return out;
    if (!pool.value.is()) throw std::runtime_error("Unresolved regional pool: "+pool.value.none);
    life::registerPopulation(land,stars::Planet,std::make_shared<const life::Population>(
        origin,pool.value.text,std::move(members),std::move(links)));
    graph::Sample census(world,land,origin);
    const auto& count = census.get(host.id,"life.population");
    if (!count.whole) throw std::runtime_error("Unresolved regional population: "+count.none);
    out.population = std::static_pointer_cast<const life::Population>(count.whole);
    out.key = field.pageKey(region.face,region.x,region.z);
    return out;
}
} // namespace land
