#include "landscape.h"
#include "frames.h"
#include "../modules/surface/landscape.h"
#include "../modules/exposure/exposure.h"
#include <drainage/drainage.h>
#include <liquid/shelf.h>
#include <regolith/inventory.h>
#include <regolith/deposit.h>
#include <regolith/regolith.h>
#include <soil.h>
#include <substrate/shore.h>
#include "../system/sea_material.h"
#include <QJsonArray>
#include <algorithm>
#include <string_view>

namespace landscape {
namespace {
using namespace graph;
using surface::Landscape;
constexpr auto hosts = stars::Planet | stars::Moon;
constexpr auto grid = "bodies.landscape-spacing";
constexpr auto area = "bodies.catchment-area";
constexpr auto view = "bodies.sky-view";

void requireGrid(Module& m, Providers& p, const char* name, std::vector<Requirement> needs = {}) {
    const auto* rule = p.find(grid);
    if (!rule || rule->unit != "m" || !rule->footprints || (rule->kinds & hosts) != hosts ||
        !m.extensions.count("bodies.surface.landscape"))
        throw std::invalid_argument("Missing landscape grid in metres");
    const auto& survey = m.extensions.at("bodies.surface.landscape");
    needs.insert(needs.end(),survey.begin(),survey.end());
    m.extend(name,needs,[](auto&){});
}

template<class F>
Observation onGround(Sample& s, Entry& e, F compute) {
    const auto& spacing = s.inspect(e.id,grid);
    if (!spacing.value.is()) return spacing;
    const auto patch = std::static_pointer_cast<const Landscape>(spacing.value.whole);
    if (!patch) return Observation::absent(Status::Missing,"No terrain grid");
    if (patch->seaLevelM && patch->groundM[patch->groundM.size()/2] <= *patch->seaLevelM)
        return Observation::absent(Status::Inapplicable,"The centre is covered by sea");
    auto out = compute(*patch);
    out.resolutionM = patch->spacingM;
    return out;
}

// Cache the complete analysis on the first observation, independent of
// query order. Other fields expose separate units, statuses and methods.
template<class T, class F>
void related(Providers& p, const char* parent, const char* name, const char* unit,
             const char* method, F compute) {
    p.add({name,unit,hosts,[parent,compute](Sample& s, Entry& e) -> Observation {
        const auto& source = s.inspect(e.id,parent);
        if (!source.value.is()) return source;
        const auto data = std::static_pointer_cast<const T>(source.value.whole);
        Observation out = compute(*data);
        out.resolutionM = source.resolutionM;
        out.validity = source.validity;
        return out;
    },true,true,"1",method});
}

const drainage::Cell& centre(const drainage::Result& result) {
    return result.cells.at(result.cells.size()/2);
}
}

void registerBankProfile(Module& m, Providers& p) {
    requireGrid(m,p,"bodies.surface.bank-profile");
    p.add({"bodies.bank-profile","m",hosts,[](Sample& s, Entry& e) {
        return onGround(s,e,[](const Landscape& t) -> Observation {
            if (t.side < 9)
                return Observation::absent(Status::Unsupported,"Bank profile needs four grid intervals per side");
            const int mid = t.side*t.side/2;
            const auto strides = {-1,1,-t.side,t.side};
            std::vector<double> heights{t.groundM.at(mid)};
            for (int stride : strides) heights.push_back(t.groundM.at(mid+4*stride));
            for (int stride : strides)
                for (int i=1; i<4; ++i) heights.push_back(t.groundM.at(mid+i*stride));
            Observation out = std::move(heights);
            out.validity = "Surveyed ground on the east and north axes, with the source filter in landscape-spacing.";
            return out;
        });
    },true,true,"1","Ground heights at centre, then west, east, south, north at four grid intervals, "
                    "then intervals 1, 2, 3 for each direction in that order. Resolution is grid spacing."});
}

// Broad substrate observations remain valid at their original scale. A
// partial sea instead needs a confirmed centre at the requested filter.
void registerInterface(Module& m, Providers& p) {
    constexpr auto substrateKey = "bodies.sample.substrate";
    if (!m.extensions.count(substrateKey))
        throw std::invalid_argument("Site interface needs substrate observations");
    for (auto key : {"bodies.substrate-material","bodies.substrate-phase"}) {
        const auto* source = p.find(key);
        if (!source || !source->unit.empty() || !source->footprints || (source->kinds & hosts) != hosts)
            throw std::invalid_argument(std::string("Invalid substrate observation ") + key);
    }
    requireGrid(m,p,"bodies.surface.interface",m.extensions.at(substrateKey));
    for (bool phase : {false,true}) {
        const auto name = phase ? "bodies.interface-phase" : "bodies.interface-material";
        p.add({name,"",hosts,[phase](Sample& s, Entry& e) -> Observation {
            const auto fraction = stars::material::coverage(s.graph.get(e,"ground"),s.graph.get(e,"sea"));
            if (!fraction.is() || fraction.number == 0 || fraction.number == 1)
                return s.inspect(e.id,phase ? "bodies.substrate-phase" : "bodies.substrate-material");
            const auto host = substrate::shoreHost(s.graph,e);
            if (host.status != Status::Available) return Observation::absent(host.status,host.reason);
            const auto& sample = s.inspect(e.id,grid);
            if (!sample.value.is()) return sample;
            const auto patch = std::static_pointer_cast<const Landscape>(sample.value.whole);
            if (!patch || patch->groundM.empty()) return Observation::absent(Status::Missing,"No terrain grid");
            const auto centre = substrate::shoreContact(host,patch->groundM[patch->groundM.size()/2],patch->seaLevelM);
            auto out = phase ? centre.phase : centre.material;
            out.resolutionM = sample.resolutionM;
            return out;
        },true,true,"1",phase ? "Estimated phase of the upper surface at the centre"
                               : "Estimated material of the upper surface at the centre"});
    }
}

static void requireInterface(Module& m, Providers& p, const char* extension) {
    constexpr auto source = "bodies.surface.interface";
    if (!m.extensions.count(source))
        throw std::invalid_argument(std::string(extension) + " requires a surveyed surface interface");
    for (auto key : {"bodies.interface-material","bodies.interface-phase"}) {
        const auto* rule = p.find(key);
        if (!rule || !rule->unit.empty() || !rule->footprints || (rule->kinds & hosts) != hosts)
            throw std::invalid_argument(std::string("Invalid surface interface observation ") + key);
    }
    // The interface already declares its grid and substrate requirements.
    m.extend(extension,m.extensions.at(source),[](auto&){});
}

// A stated material disk is independent of the terrain footprint and of
// the illustrative shore exchange. Use the same sphere as the terrain.
namespace {
struct Disk {
    double latitude, longitude, radiusM, distanceM;
    std::optional<regolith::Deposit> deposit = {};
};

bool hasDeposit(const Entry& e) {
    return e.stated.count("loose-deposit-mass") || e.stated.count("loose-deposit-radius");
}

bool stated(const Value& v) {
    return v.origin == Origin::Stated && v.is() && !v.isText && v.list.empty() && std::isfinite(v.number);
}

Observation looseAt(Sample& s, Entry& e, const char* field) {
    const auto& phase = s.inspect(e.id,"bodies.interface-phase");
    if (!phase.value.is()) return phase;
    if (phase.value.text != "solid")
        return Observation::absent(Status::Inapplicable,"Requires exposed solid ground");
    const auto& lat = s.graph.get(e,"loose-latitude");
    const auto& lon = s.graph.get(e,"loose-longitude");
    const auto& radius = s.graph.get(e,"loose-radius");
    if (!stated(lat) || !stated(lon) || !stated(radius))
        return Observation::absent(Status::Unknown,"Need a stated loose material survey centre and radius");
    const auto& survey = s.inspect(e.id,grid);
    if (!survey.value.is()) return survey;
    const auto patch = std::static_pointer_cast<const Landscape>(survey.value.whole);
    if (!patch) return Observation::absent(Status::Missing,"No landscape reference sphere");
    if (std::abs(lat.number) > 90 || std::abs(lon.number) > 180 ||
        radius.number <= 0 || radius.number > places::pi*patch->radiusM)
        return Observation::absent(Status::Unsupported,"Invalid material disk on the terrain reference sphere");
    const double y = lat.number * places::pi/180, a = (lon.number == 180 ? -180 : lon.number) * places::pi/180;
    const double c = std::abs(lat.number) == 90 ? 0 : std::cos(y);
    const places::Vec centre{c*std::sin(a),std::sin(y),c*std::cos(a)};
    const double distance = patch->radiusM * std::atan2(places::length(places::cross(centre,patch->up)),
                                                       places::dot(centre,patch->up));
    // Allow round-off when the two directions describe the same point at ±180°.
    if (radius.number < places::pi*patch->radiusM &&
        distance+s.point.radius > radius.number + 1e-14*patch->radiusM)
        return Observation::absent(Status::Unsupported,"Footprint extends beyond the declared material disk");
    if (std::string_view(field) == "loose-mass-area" && hasDeposit(e)) {
        if (e.stated.count("loose-mass-area") || e.stated.count("loose-depth") ||
            e.stated.count("loose-resistance"))
            return Observation::absent(Status::Unsupported,"Choose one source of loose material");
        const auto& kg = s.graph.get(e,"loose-deposit-mass");
        const auto& extent = s.graph.get(e,"loose-deposit-radius");
        if (!stated(kg) || !stated(extent))
            return Observation::absent(Status::Unknown,"Need both deposit mass and radius");
        if (extent.number > radius.number)
            return Observation::absent(Status::Unsupported,"Deposit extends beyond the declared survey");
        if (extent.number < 2*patch->spacingM)
            return Observation::absent(Status::Unsupported,"Deposit radius needs at least two grid intervals");
        const regolith::Survey shape{patch->side,patch->spacingM,0,0,0,0,patch->seaLevelM,patch->groundM};
        auto load = regolith::deposit(shape,centre,patch->up,patch->east,patch->north,
                                      patch->radiusM,extent.number,kg.number);
        if (!load) return Observation::absent(Status::Unsupported,"Deposit outside numerical limits");
        Observation out = load->loading.at(load->loading.size()/2);
        out.value.whole = std::make_shared<const Disk>(Disk{lat.number,lon.number,radius.number,distance,
                                                           std::move(load)});
        out.resolutionM = 2*radius.number;
        out.validity = "Fixed initial deposit over a spherical cap. Centre square mass divided by slope area. "
                       "Grid support in deposit.cellM. No exchange applied.";
        return out;
    }
    const auto& value = s.graph.get(e,field);
    if (!stated(value) || value.number < 0)
        return Observation::absent(Status::Unknown,std::string("Need a nonnegative stated number for ") + field);
    Observation out = value.number;
    out.value.whole = std::make_shared<const Disk>(Disk{lat.number,lon.number,radius.number,distance});
    out.resolutionM = 2*radius.number;
    out.validity = "Stated uniform disk in the body frame. Fixed through time, with no terrain exchange applied.";
    return out;
}
}

void registerLoose(Module& m, Providers& p) {
    constexpr auto source = "bodies.surface.interface";
    if (!m.extensions.count(source) || !m.extensions.count("bodies.surface.loose-survey"))
        throw std::invalid_argument("Loose material observations require an interface and a declared survey");
    const auto* phase = p.find("bodies.interface-phase");
    if (!phase || !phase->unit.empty() || (phase->kinds & hosts) != hosts ||
        !phase->footprints || !phase->acceptsResolution)
        throw std::invalid_argument("Loose material requires the phase at the survey resolution");
    auto needs = m.extensions.at(source);
    for (auto kind : {"planet","moon"})
        for (auto [name,unit] : {std::pair{"loose-latitude","degree"}, {"loose-longitude","degree"},
             {"loose-radius","m"}, {"loose-depth","m"}, {"loose-friction",""}, {"loose-resistance","m/s2"},
             {"loose-deposit-radius","m"}, {"loose-deposit-mass","kg"},
             {"loose-mass-area","kg/m2"}, {"loose-bulk-density","kg/m3"}, {"loose-cohesion","Pa"}})
            needs.push_back({Requirement::Property,kind,name,unit});
    m.extend("bodies.surface.loose-material",needs,[](auto&){});
    const auto add = [&](const char* name, const char* unit, const char* method, const char* revision="1") {
        p.add({std::string("bodies.")+name,unit,hosts,[name](Sample& s,Entry& e) {
            return looseAt(s,e,name);
        },true,true,revision,method});
    };
    add("loose-friction","1","Declared coefficient of friction within the survey disk");
    add("loose-mass-area","kg/m2","Centre mass per slope area from a uniform survey or a finite deposit","2");
    add("loose-bulk-density","kg/m3","Declared mass per bulk volume including voids");
    add("loose-cohesion","Pa","Declared cohesive shear strength at the base of the loose layer");
    regolith::registerInventory(m,p,hosts,needs,[](Sample& s,Entry& e,const char* name)
            -> std::optional<Observation> {
        if (!hasDeposit(e) && !e.stated.count("loose-mass-area") && !e.stated.count("loose-bulk-density") &&
            !e.stated.count("loose-cohesion"))
            return looseAt(s,e,name);
        if (e.stated.count("loose-depth") || e.stated.count("loose-resistance"))
            return Observation::absent(Status::Unsupported,"Choose direct depth and resistance or a loose inventory");
        return std::nullopt;
    });
}

void registerExchange(Module& m, Providers& p) {
    // Carry the load and inventory requirements, including the reference
    // gravity. The five-point mobility decision does not gate individual
    // grid faces. A flat centre can still have active neighbours.
    for (auto [name,unit] : {std::pair{grid,"m"}, {"bodies.loose-depth","m"},
            {"bodies.loose-mass-area","kg/m2"}, {"bodies.loose-friction","1"},
            {"bodies.loose-cohesion","Pa"}, {"bodies.loose-bulk-density","kg/m3"}}) {
        const auto* rule = p.find(name);
        if (!rule || rule->unit != unit || !rule->footprints || !rule->acceptsResolution ||
            (rule->kinds & hosts) != hosts)
            throw std::invalid_argument(std::string("Loose exchange requires compatible ") + name);
    }
    m.extend("bodies.surface.loose-exchange",m.extensions.at("bodies.surface.mobility"),[](auto&){});
    p.add({"bodies.loose-exchange","kg",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& depth = s.inspect(e.id,"bodies.loose-depth");
        if (!depth.value.is()) return depth;
        const auto& mass = s.inspect(e.id,"bodies.loose-mass-area");
        if (!mass.value.is()) return mass;
        const auto& spacing = s.inspect(e.id,grid);
        if (!spacing.value.is()) return spacing;
        const auto patch = std::static_pointer_cast<const Landscape>(spacing.value.whole);
        if (!patch) return Observation::absent(Status::Missing,"No terrain grid");
        const auto valid = [&](const Observation& o) {
            return !o.value.isText && o.value.list.empty() && std::isfinite(o.value.number) &&
                o.value.number >= 0 && o.resolutionM && *o.resolutionM >= 2*s.point.radius &&
                o.resolutionM == mass.resolutionM;
        };
        if (!valid(depth) || !valid(mass))
            return Observation::absent(Status::Unsupported,"Invalid material inventory or support");
        const auto& g = s.graph.get(e,"gravity");
        if (!g.is() || g.isText || !g.list.empty() || !std::isfinite(g.number) || g.number <= 0)
            return Observation::absent(Status::Unknown,"Requires positive reference gravity");
        regolith::Survey input{patch->side,patch->spacingM,g.number,mass.value.number,0,0,
                               patch->seaLevelM,patch->groundM};
        const auto disk = std::static_pointer_cast<const Disk>(mass.value.whole);
        if (disk && disk->deposit) input.massAreaGrid = &disk->deposit->loading;
        const bool supplied = input.massAreaGrid
            ? std::any_of(input.massAreaGrid->begin(),input.massAreaGrid->end(),[](double x){ return x>0; })
            : input.massArea > 0;
        if (supplied) {
            // A depleted centre needs no density for its depth, but the rest
            // of the inventory must still be complete when any square can send.
            if (input.massAreaGrid && !input.massArea) {
                const auto& density = s.inspect(e.id,"bodies.loose-bulk-density");
                if (!density.value.is()) return density;
                if (!valid(density) || !density.value.number)
                    return Observation::absent(Status::Unsupported,"Invalid deposit bulk density");
            }
            const auto& friction = s.inspect(e.id,"bodies.loose-friction");
            const auto& cohesion = s.inspect(e.id,"bodies.loose-cohesion");
            for (auto o : {&friction,&cohesion}) {
                if (!o->value.is()) return *o;
                if (!valid(*o)) return Observation::absent(Status::Unsupported,"Mismatched material support");
            }
            input.friction = friction.value.number;
            input.cohesion = cohesion.value.number;
        }
        auto pass = regolith::exchange(input);
        if (!pass || !pass->change[pass->change.size()/2])
            return Observation::absent(Status::Unsupported,"No supported exchange at this centre");
        Observation out = *pass->change[pass->change.size()/2];
        out.resolutionM = patch->spacingM;
        out.value.whole = std::make_shared<const regolith::Exchange>(std::move(*pass));
        out.validity = "One hypothetical pass on a tangent grid. Full squares inside the survey only. "
            "Closed at sea and survey limits. No elapsed duration, height change or placement update.";
        out.validity += input.massAreaGrid ? " Finite deposit, with excluded mass left out."
                                           : " Uniform inventory on exposed ground.";
        return out;
    },true,true,"2","Net mass received by the centre square from a fractional downhill exchange"});
}

// Match the centre and four tips of the soil footprint, independent of grid density.
void registerRegolith(Module& m, Providers& p) {
    requireInterface(m,p,"bodies.surface.regolith");
    constexpr auto depth = "bodies.regolith-depth";
    p.add({depth,"m",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& phase = s.inspect(e.id,"bodies.interface-phase");
        if (!phase.value.is()) return phase;
        const auto host = substrate::shoreHost(s.graph,e);
        if (host.status != Status::Available) return Observation::absent(host.status,host.reason);
        const auto& sample = s.inspect(e.id,grid);
        if (!sample.value.is()) return sample;
        const auto patch = std::static_pointer_cast<const Landscape>(sample.value.whole);
        if (!patch || !patch->seaLevelM)
            return Observation::absent(Status::Missing,"No surveyed terrain and sea level");
        const int n = patch->side, j = n*n/2, k = n/2;
        const auto& z = patch->groundM;
        const double radius = k*patch->spacingM;
        const auto column = std::make_shared<const regolith::Column>(regolith::exchange(
            {.5,8.},radius,*patch->seaLevelM,z.at(j),
            {z.at(j-k),z.at(j+k),z.at(j-n*k),z.at(j+n*k)}));
        Observation out = column->depthM;
        out.value.whole = column;
        out.resolutionM = 2*radius;
        out.uncertainty = column->mobilityBoundM;
        out.validity = "Scenario only. One exchange with 0.5 m loose material on dry ground, "
                       "integrated mobility 8 m² and water receiving only. No placement change.";
        return out;
    },true,true,"2","Loose depth after one exchange. Uncertainty is the maximum absolute depth change "
                    "from nominal over integrated mobility 0–8 m² at fixed heights."});
    related<regolith::Column>(p,depth,"bodies.regolith-in","m","Incoming thickness in this scenario",
        [](const auto& v) -> Observation { return v.incomingM; });
    related<regolith::Column>(p,depth,"bodies.regolith-out","m","Outgoing thickness in this scenario",
        [](const auto& v) -> Observation { return v.outgoingM; });
    related<regolith::Column>(p,depth,"bodies.regolith-rooting","1","Potential rootable fraction at 0.5 m reference depth",
        [](const auto& v) -> Observation {
            if (v.inundated) return Observation::absent(Status::Inapplicable,"Submerged centre");
            return soil::rootableFraction(v.wetSamples/5.,v.depthM,soil::exampleAssumptions().referenceDepthM);
        });
}

// The liquid column and the ground below it are distinct observations.
// Retain the source filter for depth and the survey spacing for transects.
void registerShelf(Module& m, Providers& p) {
    requireInterface(m,p,"bodies.surface.liquid");
    constexpr auto depth = "bodies.liquid-depth";
    p.add({depth,"m",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& phase = s.inspect(e.id,"bodies.interface-phase");
        if (!phase.value.is()) return phase;
        if (phase.value.text != "liquid")
            return Observation::absent(Status::Inapplicable,"No liquid at the surveyed centre");
        const auto& material = s.inspect(e.id,"bodies.interface-material");
        if (!material.value.is()) return material;
        if (material.value.text != "water")
            return Observation::absent(Status::Unsupported,"The shelf model requires a surveyed water surface");
        const auto host = substrate::shoreHost(s.graph,e);
        if (host.status != Status::Available) return Observation::absent(host.status,host.reason);
        const auto& survey = s.inspect(e.id,grid);
        if (!survey.value.is()) return survey;
        const auto patch = std::static_pointer_cast<const Landscape>(survey.value.whole);
        if (!patch || !patch->seaLevelM)
            return Observation::absent(Status::Unknown,"No bed and liquid level on one datum");
        const auto shelf = std::make_shared<liquid::Shelf>(liquid::survey(
            patch->side,patch->spacingM,patch->groundM,*patch->seaLevelM));
        Observation out = shelf->depthM;
        out.value.whole = shelf;
        out.resolutionM = survey.resolutionM;
        out.validity = "Mean sea level minus surveyed centre elevation. Waves and tides excluded.";
        return out;
    },true,true,"1","Estimated liquid column at the centre in the terrain display frame"});

    const auto add = [&](const char* name, const char* unit, const char* method, auto read) {
        p.add({name,unit,hosts,[read,depth](Sample& s, Entry& e) -> Observation {
            const auto& column = s.inspect(e.id,depth);
            if (!column.value.is()) return column;
            if (column.value.number == 0)
                return Observation::absent(Status::Inapplicable,"Zero liquid thickness at the shoreline");
            const auto shelf = std::static_pointer_cast<const liquid::Shelf>(column.value.whole);
            return read(*shelf,s.get(e.id,grid).number);
        },true,true,"1",method});
    };
    add("bodies.bed-grade","1","Bed rise over run at the centre",
        [](const liquid::Shelf& shelf, double spacing) {
            Observation out = shelf.grade;
            out.resolutionM = 2*spacing;
            out.validity = "Centred differences on submerged terrain. Neighbours can be above water.";
            return out;
        });
    add("bodies.bed-parent","","Assumed parent material underneath the liquid",
        [](const liquid::Shelf&, double) {
            Observation out = "mineral";
            out.validity = "Assumed from rocky host inventory. Surface deposits and exposed composition unknown.";
            return out;
        });
    for (bool edge : {false,true})
        add(edge ? "bodies.liquid-edge" : "bodies.liquid-reach",edge ? "1" : "m",
            edge ? "One if the bed stayed below water to the edge, zero at a detected shore"
                 : "Distance to first shore or grid edge, paired with liquid-edge",
            [edge](const liquid::Shelf& shelf, double spacing) {
                Observation out = edge ? std::vector<double>(shelf.edge.begin(),shelf.edge.end())
                                       : std::vector<double>(shelf.reachM.begin(),shelf.reachM.end());
                out.resolutionM = spacing;
                out.validity = "N NE E SE S SW W NW. Diagonal steps are sqrt(2) times grid spacing. "
                               "Linear shore crossing. Edge distances are lower bounds within the sampled model.";
                return out;
            });
}

void registerDrainage(Module& m, Providers& p) {
    requireGrid(m,p,"bodies.surface.drainage");
    using Flow = drainage::Result;
    p.add({area,"m2",hosts,[](Sample& s, Entry& e) {
        return onGround(s,e,[](const Landscape& t) {
            auto flow = std::make_shared<Flow>(drainage::analyze(t.side,t.spacingM,t.groundM,
                t.seaLevelM.value_or(-std::numeric_limits<double>::infinity())));
            Observation out = centre(*flow).areaM2;
            out.validity = "Potential routing on a bounded height grid with open edges. Includes centre. "
                           "No evidence of liquid, precipitation or actual flow. Check catchment-edge and drain-fill.";
            out.value.whole = std::move(flow);
            return out;
        });
    },true,true,"1","Estimated upslope area in the surveyed square after filling depressions to spill"});
    related<Flow>(p,area,"bodies.catchment-edge","1","1 if the upslope area touches a survey edge",
        [](const Flow& r) {return centre(r).truncated ? 1. : 0.;});
    related<Flow>(p,area,"bodies.drain-length","m","Horizontal path from centre to first sea or terminal edge cell",
        [](const Flow& r) {return centre(r).pathM;});
    related<Flow>(p,area,"bodies.drain-outlet","","Terminal cell of the potential path from centre",
        [](const Flow& r) {return centre(r).reachesSea ? "sea" : "boundary";});
    related<Flow>(p,area,"bodies.spill-depth","m","Additional height at centre needed to fill a depression to spill",
        [](const Flow& r) {return centre(r).fillM;});
    related<Flow>(p,area,"bodies.depression-volume","m3","Grid volume below spill in the connected depression containing the centre",
        [](const Flow& r) {return drainage::depressionVolumeM3(r,r.cells.size()/2);});
    related<Flow>(p,area,"bodies.drain-fill","1","1 if any cell from centre to outlet needs hypothetical fill",
        [](const Flow& r) {return centre(r).crossesFill ? 1. : 0.;});
}

void registerExposure(Module& m, Providers& p) {
    const auto* offset = p.find("bodies.offset");
    if (!offset || offset->unit != "m" || !(offset->kinds & stars::Star))
        throw std::invalid_argument("Exposure needs primary offsets in metres");
    requireGrid(m,p,"bodies.surface.exposure");
    p.add({view,"1",hosts,[](Sample& s, Entry& e) {
        return onGround(s,e,[](const Landscape& t) {
            auto sky = std::make_shared<exposure::Survey>(
                exposure::analyze(t.side,t.spacingM,t.groundM,t.seaLevelM,t.radiusM));
            Observation out = sky->skyView;
            out.validity = "Upper sky over horizontal ground, terrain and sea to survey radius only. "
                           "No vegetation, refraction or atmospheric extinction.";
            out.value.whole = std::move(sky);
            return out;
        });
    },true,true,"1","Cosine-weighted fraction of sky visible from the centre"});
    related<exposure::Survey>(p,view,"bodies.horizon","degree","Horizon elevation every 5 degrees clockwise from north",
        [](const exposure::Survey& sky) {return std::vector<double>(sky.horizonDeg.begin(),sky.horizonDeg.end());});
    // Request a point at the host centre in its own frame. Star direction
    // is then independent of the original scene's altitude or orientation.
    Providers positions;
    positions.add(*offset);
    p.add({"bodies.slope-incidence","1",hosts,[positions](Sample& s, Entry& e) -> Observation {
        const auto& sky = s.inspect(e.id,view);
        if (!sky.value.is()) return sky;
        const auto survey = std::static_pointer_cast<const exposure::Survey>(sky.value.whole);
        const auto patch = std::static_pointer_cast<const Landscape>(s.get(e.id,grid).whole);
        Sample body(s.graph,positions,{e.id,{},s.point.seconds,0,{},s.point.reality,s.point.revision});
        const auto& source = body.inspect(s.graph.root().id,"bodies.offset");
        if (!source.value.is()) return source;
        if (source.value.list.size() != 3)
            return Observation::absent(Status::Unsupported,"Expected body-frame stellar offset");
        const auto& v = source.value.list;
        const places::Vec toward{v[0],v[1],v[2]};
        const auto length = places::length(toward);
        if (!(length > 0 && std::isfinite(length)))
            return Observation::absent(Status::Unknown,"Indeterminate primary direction");
        const auto projected = exposure::project(*survey,places::dot(toward,patch->east),
            places::dot(toward,patch->up),places::dot(toward,patch->north));
        Observation out = projected.incidence;
        out.value.whole = std::make_shared<const exposure::Projection>(projected);
        out.validity = "Parallel primary rays at this epoch. Terrain horizon to survey radius, slope across two grid "
                       "intervals. Excludes companions, eclipses, extended disc, refraction, air and vegetation.";
        out.resolutionM = 2*patch->spacingM;
        return out;
    },true,true,"1","Positive projected primary cosine on the local slope after terrain shadow"});
}

void describe(QJsonObject& out, const Observation& obs, const Provider& rule) {
    if (!obs.value.whole) return;
    if (rule.name == "bodies.loose-depth" || rule.name == "bodies.loose-friction" ||
        rule.name == "bodies.loose-resistance" || rule.name == "bodies.loose-mass-area" ||
        rule.name == "bodies.loose-bulk-density" || rule.name == "bodies.loose-cohesion") {
        const auto disk = std::static_pointer_cast<const Disk>(obs.value.whole);
        out["survey"] = QJsonObject{{"latitudeDeg",disk->latitude},{"longitudeDeg",disk->longitude},
                                     {"radiusM",disk->radiusM},{"distanceM",disk->distanceM}};
        if (disk->deposit && rule.name == "bodies.loose-mass-area") {
            const auto& cap = *disk->deposit;
            out["deposit"] = QJsonObject{{"massKg",cap.massKg},{"radiusM",cap.radiusM},{"cellM",cap.pitchM}};
        }
    } else if (rule.name == "bodies.loose-exchange") {
        const auto data = std::static_pointer_cast<const regolith::Exchange>(obs.value.whole);
        QJsonArray change;
        for (const auto& net : data->change)
            change.append(net ? QJsonValue(*net) : QJsonValue(QJsonValue::Null));
        QJsonObject trial{{"stockKg",data->totalKg},{"movedKg",data->movedKg},
                          {"netKg",change},{"order","east then north from southwest"}};
        if (!data->initialKg.empty()) {
            QJsonArray initial;
            for (size_t i=0; i<data->change.size(); ++i)
                initial.append(data->change[i] ? QJsonValue(data->initialKg[i]) : QJsonValue(QJsonValue::Null));
            trial["initialKg"] = initial;
        }
        out["exchange"] = trial;
    } else if (rule.name == grid) {
        const auto p = std::static_pointer_cast<const Landscape>(obs.value.whole);
        QJsonArray heights;
        for (double z : p->groundM) heights.append(z);
        out["grid"] = QJsonObject{{"side",p->side},{"referenceRadiusM",p->radiusM},
            {"seaLevelM",p->seaLevelM ? QJsonValue(*p->seaLevelM) : QJsonValue(QJsonValue::Null)},
            {"groundM",heights},{"order","east then north from southwest"}};
    } else if (rule.name == "bodies.slope-incidence") {
        const auto source = std::static_pointer_cast<const exposure::Projection>(obs.value.whole);
        QJsonObject primary{{"elevationDeg",source->elevationDeg},{"visibility",source->visibility}};
        if (source->azimuthDeg) primary["azimuthDeg"] = *source->azimuthDeg;
        if (source->horizonDeg) primary["horizonDeg"] = *source->horizonDeg;
        out["primary"] = primary;
    } else if (rule.name == area) {
        const auto flow = std::static_pointer_cast<const drainage::Result>(obs.value.whole);
        QJsonArray receivers, areas;
        for (const auto& cell : flow->cells) {
            receivers.append(cell.receiver);
            areas.append(cell.areaM2);
        }
        out["route"] = QJsonObject{{"receivers",receivers},{"areasM2",areas}};
    }
}
} // namespace landscape
