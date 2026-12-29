#include "providers.h"
#include "placement.h"
#include "../../system/sea_material.h"
#include "../../system/stars.h"
#include <algorithm>
#include <numeric>

namespace substrate {
namespace {
using graph::Entry, graph::Observation, graph::Sample, graph::Status, graph::Value;
using surface::relief::Shape, surface::relief::Odds;
constexpr auto hosts = stars::Planet | stars::Moon;
constexpr auto materialKey = "bodies.substrate-material", phaseKey = "bodies.substrate-phase",
               slopeKey = "bodies.substrate-slope", coverKey = "bodies.substrate-cover",
               gradeKey = "bodies.terrain-grade";

bool scalar(const Value& v) {
    return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number);
}

Observation material(Sample& s, Entry& e, Project project) {
    const auto& ground = s.graph.get(e,"ground");
    if (ground.text == "no") return Observation::absent(Status::Inapplicable,"no ground");
    const auto at = project(s,e);
    if (!at.value.is()) return at;
    const auto fraction = stars::material::coverage(ground,s.graph.get(e,"sea"));
    if (!fraction.is()) return fraction;
    if (fraction.number == 1.) {
        const auto& water = s.graph.get(e,"sea-of");
        if (!water.is() || water.text != "water")
            return Observation::absent(Status::Unknown,"unknown or unmodelled sea constituent");
        Observation out = water;
        out.validity = "Whole-body sea estimate. Underlying material and local coatings unresolved.";
        return out;
    }
    if (fraction.number > 0)
        return Observation::absent(Status::Unknown,"partial sea coverage needs local ground evidence");

    const auto& kind = s.graph.get(e,"class").text;
    const auto& ice = s.graph.get(e,"ice");
    const auto& rock = s.graph.get(e,"rock");
    const auto& kelvin = s.graph.get(e,"balance");
    if ((kind != "rock" && kind != "ice and rock") ||
        !scalar(ice) || ice.number < 0 || ice.number > 1 ||
        !scalar(rock) || rock.number < 0 || rock.number > 1 ||
        ice.number + rock.number > 1.00001 || // allow rounded saved fractions
        !scalar(kelvin) || kelvin.number < 0)
        return Observation::absent(Status::Unknown,"requires dry terrain class, rock and ice fractions and balance temperature");
    const bool icy = surface::relief::icySurface(kind,ice.number,kelvin.number);
    if ((icy ? ice : rock).number <= 0)
        return Observation::absent(Status::Unknown,"dry terrain estimate conflicts with constituent inventory");
    // The relief model also paints hot, ice-rich bodies. Restrict dry cover
    // to temperatures supported by the first two reference materials. These
    // are model bounds, not melting points or proof of volatile retention.
    const auto& air = s.graph.get(e,"air").text;
    if (air != "lost" && air != "can stay" && air != "frozen")
        return Observation::absent(Status::Unknown,"requires known air retention");
    const auto& temperature = s.graph.get(e,air == "lost" ? "thermal-peak" : "surface-temperature");
    if (!scalar(temperature) || temperature.number < 0 ||
        (air == "lost" && temperature.origin != graph::Origin::Follows))
        return Observation::absent(Status::Unknown,"requires a derived vacuum peak or a supplied uniform surface temperature");
    const double upperK = icy ? 170. : 1000.;
    if (std::max(kelvin.number,temperature.number) >= upperK)
        return Observation::absent(Status::Unknown,"temperature outside the dry solid reference range");
    if (icy) {
        const auto& water = s.graph.get(e,"water");
        if ((water.is() || air == "can stay") && water.text != "frozen")
            return Observation::absent(Status::Unknown,"water state does not support exposed ice");
    }
    Observation out = icy ? "ice" : "mineral";
    out.validity = air == "lost"
        ? "Dry relief material estimate screened by vacuum peak temperature. Local composition unresolved."
        : "Dry relief material estimate screened by uniform surface temperature. Local composition unresolved.";
    return out;
}

Observation phase(Sample& s, Entry& e) {
    const auto& type = s.inspect(e.id,materialKey);
    if (!type.value.is()) return type;
    if (type.value.text == "water") {
        const auto& state = s.graph.get(e,"sea-phase");
        if (state.text != "solid" && state.text != "liquid")
            return Observation::absent(Status::Unknown,"sea phase unresolved");
        Observation out = state;
        out.validity = "Whole-body water phase estimate. Local transitions unresolved.";
        return out;
    }
    Observation out = "solid";
    out.validity = "Dry relief assumes solid support. No local melting or volatile stability model.";
    return out;
}

Observation estimate(Sample& s, Entry& e, Project project, bool slopeOnly) {
    const auto& state = s.inspect(e.id,phaseKey);
    if (!state.value.is()) return state;
    if (state.value.text != "solid")
        return Observation::absent(Status::Inapplicable,"requires solid support");
    const auto& type = s.get(e.id,materialKey).text;
    const bool sea = type == "water";
    if (slopeOnly && sea)
        return Observation::absent(Status::Unknown,"frozen sea has no resolved height field");

    const auto& radius = s.graph.get(e,"radius");
    const double radiusM = radius.number * stars::physics::earthRadius;
    if (!scalar(radius) || !(radiusM > 0) || !std::isfinite(radiusM))
        return Observation::absent(Status::Unknown,"requires positive radius");
    const double filter = s.point.resolutionM.value_or(1.);
    if (radiusM > 1e10 || s.point.radius > std::min(128.,radiusM * .01) || filter > 128.)
        return Observation::absent(Status::Unsupported,"outside the local substrate model domain");
    const auto at = project(s,e);
    if (!at.value.is()) return at;
    const auto& ll = at.value.list;
    if (ll.size() != 2 || !(std::abs(ll[0]) <= 90 && std::abs(ll[1]) <= 180))
        return Observation::absent(Status::Unsupported,"requires radial latitude and longitude in degrees");
    const auto here = site(ll[0],ll[1],radiusM,surface::relief::bodySeed(s.graph.seed,e.id));
    if (slopeOnly) {
        const auto& gravity = s.graph.get(e,"gravity");
        const auto& age = s.graph.get(s.graph.root(),"age");
        const auto& air = s.graph.get(e,"air").text;
        if (!scalar(gravity) || gravity.number <= 0 || !scalar(age) || age.number < 0 ||
            (air != "lost" && air != "frozen" && air != "can stay"))
            return Observation::absent(Status::Unknown,"dry relief needs gravity, stellar age and air retention");
        const Shape shape{Odds{here.seed}, air == "can stay", type == "ice", age.number};
        Observation out = grade(here,shape,shape.limitM(radiusM,gravity.number));
        out.resolutionM = radiusM * (M_PI / 360.);
        out.validity = "Centre grade over half a degree of dry relief. Local contact and small slopes unresolved.";
        return out;
    }
    double referenceGrade = 0;
    bool measured = false;
    if (!sea) {
        const auto& slope = s.inspect(e.id,slopeKey);
        if (!slope.value.is()) return slope;
        referenceGrade = slope.value.number;
        // Preserve the broad survey and its support checks. A local normal
        // refines only the partition of an already confirmed dry surface.
        const auto& grade = s.inspect(e.id,gradeKey);
        if (grade.status != Status::Missing) {
            if (!grade.value.is()) return grade;
            if (!scalar(grade.value) || grade.value.number < 0)
                return Observation::absent(Status::Unknown,"Invalid terrain grade");
            referenceGrade = grade.value.number;
            measured = true;
        }
    }
    const auto areas = cover(here,type != "mineral",referenceGrade,s.point.radius,filter);
    Observation out = std::vector<double>(areas.begin(),areas.end());
    out.resolutionM = filter;
    out.validity = sea ? "Estimated ice cover assuming a level frozen sea. No measured slope, transport or sublimation."
                       : measured ? "Estimated dry cover at surveyed centre grade. No measured fractures, transport or weathering."
                       : "Estimated dry cover at broad centre grade. No measured fractures, transport or weathering.";
    return out;
}
} // namespace

SurfaceEstimate estimateAtGrade(graph::Graph& world, graph::Providers p, graph::Point point, double grade) {
    // This registry lives for exactly one query. It cannot supply another
    // cell's normal on the next request, even when the host stays the same.
    p.add({gradeKey,"1",hosts,[grade](Sample& s, Entry& e) {
        if (&e!=&s.frame)
            return Observation::absent(Status::Inapplicable,"Terrain grade belongs to the surveyed host");
        if (!std::isfinite(grade) || grade < 0)
            return Observation::absent(Status::Unknown,"Invalid terrain grade");
        Observation out = grade;
        out.validity = "Rise over run from the cell centre terrain normal. Baseline unresolved.";
        return out;
    },true,true,"1","Terrain grade at the surveyed cell centre"});
    Sample sample(world,p,std::move(point));
    return estimate(sample,sample.point.frame);
}

void registerProviders(graph::Module& m, graph::Providers& p, Project project) {
    if (!project) throw std::invalid_argument("substrate needs a surface projection");
    for (const auto key : {materialKey, phaseKey, slopeKey, coverKey})
        if (p.find(key)) throw std::invalid_argument(std::string("Duplicate provider ") + key);
    using R = graph::Requirement;
    std::vector<R> needs{{R::Edge,"star","planet"}, {R::Edge,"planet","moon"}, {R::Edge,"scene","scene"},
                         {R::Property,"star","age","Gyr"}, {R::Property,"scene","latitude","degree"},
                         {R::Property,"scene","longitude","degree"}};
    for (auto key : {"height","x","y","z"}) needs.push_back({R::Property,"scene",key,"m"});
    for (auto kind : {"planet","moon"}) {
        needs.push_back({R::Edge,kind,"scene"});
        needs.push_back({R::Property,kind,"radius","earth"});
        needs.push_back({R::Property,kind,"gravity","m/s2"});
        for (auto key : {"balance","surface-temperature","thermal-peak"}) needs.push_back({R::Property,kind,key,"K"});
        for (auto key : {"ground","sea","sea-of","sea-phase","class","ice","rock","air","water"})
            needs.push_back({R::Property,kind,key});
    }
    m.extend("bodies.sample.substrate",needs,[](auto&){});
    p.add({materialKey,"",hosts,[project](Sample& s, Entry& e){return material(s,e,project);},true,true,"1",
           "Uniform sea constituent or estimated dry relief material"});
    p.add({phaseKey,"",hosts,phase,true,true,"1","Reference sea phase or assumed dry support"});
    p.add({slopeKey,"",hosts,[project](Sample& s, Entry& e){return estimate(s,e,project,true);},true,true,"1",
           "Centre rise over run from the dry relief model at fixed half-degree resolution"});
    p.add({coverKey,"",hosts,[project](Sample& s, Entry& e){return estimate(s,e,project,false);},true,true,"1",
           "Estimated area shares [exposed, outcrops, blocks, chips, fines] at a point or over a 32-sample disk"});
}

Observation fragmentArea(const Observation& cover, double radiusM) {
    if (cover.status != Status::Available) return cover;
    if (radiusM == 0)
        return Observation::absent(Status::Inapplicable,"Projected area requires a positive footprint radius");
    const double disk = M_PI*radiusM*radiusM;
    if (!(radiusM > 0 && disk > 0 && std::isfinite(disk)))
        return Observation::absent(Status::Unsupported,"Invalid disk area");
    const auto& shares = cover.value.list;
    if (!cover.value.is() || cover.value.isText || shares.size() != 5 ||
        std::any_of(shares.begin(),shares.end(),[](double x){ return !(x >= 0 && x <= 1); }) ||
        std::abs(std::accumulate(shares.begin(),shares.end(),0.) - 1.) > 1e-9)
        return Observation::absent(Status::Unknown,"Expected five substrate fractions summing to one");
    Observation out = std::vector<double>{disk*shares[2],disk*shares[3],disk*shares[4]};
    out.resolutionM = cover.resolutionM;
    if (cover.uncertainty) {
        const double error = disk * *cover.uncertainty;
        if (!(error >= 0 && std::isfinite(error)))
            return Observation::absent(Status::Unsupported,"Invalid projected area uncertainty");
        out.uncertainty = error;
    }
    out.validity = "Projected area on a tangent disk before placement. Depth and mobility unresolved.";
    if (!cover.validity.empty()) out.validity += " " + cover.validity;
    return out;
}

static void requireCover(const graph::Module& m, const graph::Providers& p) {
    const auto* cover = p.find(coverKey);
    if (!cover || !cover->unit.empty() || !cover->footprints || !cover->acceptsResolution ||
        (cover->kinds & hosts) != hosts || !m.extensions.count("bodies.sample.substrate"))
        throw std::invalid_argument("Fragment queries require dimensionless substrate cover over a disk");
}

void registerFragmentArea(graph::Module& m, graph::Providers& p) {
    constexpr auto key = "bodies.fragment-area";
    requireCover(m,p);
    if (p.find(key)) throw std::invalid_argument("Duplicate provider bodies.fragment-area");
    m.extend("bodies.sample.fragment-area",m.extensions.at("bodies.sample.substrate"),[](auto&){});
    p.add({key,"m2",hosts,[](Sample& s, Entry& e) {
        return fragmentArea(s.inspect(e.id,coverKey),s.point.radius);
    },true,true,"1","Projected area [blocks, chips, fines] on the sampled disk before placement"});
}

void registerBankRise(graph::Module& m, graph::Providers& p) {
    const auto* profile=p.find("bodies.bank-profile");
    if (!m.extensions.count("bodies.surface.bank-profile") || !profile || profile->unit!="m" ||
        !profile->footprints || !profile->acceptsResolution || (profile->kinds&hosts)!=hosts ||
        p.find("bodies.bank-rise"))
        throw std::invalid_argument("Bank rise needs one terrain profile in metres");
    m.extend("bodies.sample.bank-rise",m.extensions.at("bodies.surface.bank-profile"),[](auto&){});
    p.add({"bodies.bank-rise","m",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& profile=s.inspect(e.id,"bodies.bank-profile");
        if (profile.status!=Status::Available) return profile;
        const auto& z=profile.value.list;
        if (z.size()!=17 || !profile.resolutionM ||
            !std::all_of(z.begin(),z.end(),[&](double h){ return std::isfinite(h-z[0]); }))
            return Observation::absent(Status::Unknown,"Expected seventeen finite heights and a sample pitch");
        Relief relief{z[0],{z[1],z[2],z[3],z[4]}};
        auto& taps=relief.profileM.emplace();
        for (int i=0;i<12;++i) taps[i/3][i%3]=z[5+i];
        const auto bank=std::make_shared<const Bank>(connectedRise(relief));
        Observation out=*std::max_element(bank->begin(),bank->end());
        out.value.whole=bank;
        out.resolutionM=profile.resolutionM;
        out.validity="Maximum uninterrupted rise over four intervals on each chart axis. "+profile.validity;
        return out;
    },true,true,"1","Greatest connected rise over four terrain intervals, without transport history"});
}

namespace {
constexpr auto cellKey="bodies.fragment-cell";
constexpr auto countKey="bodies.fragment-count";
struct Input {
    Cell cell;
    SurfaceEstimate site;
    FragmentScenario rules;
    Limits limits;
};
}

void registerFragmentPlacement(graph::Module& m, graph::Providers& p) {
    // This extension supplies a page profile instead of requesting a second
    // terrain survey. The cell itself is bound only for the current sample.
    requireCover(m,p);
    if (m.extensions.count("bodies.surface.bank-profile") ||
        p.find(cellKey) || p.find("bodies.bank-profile") || p.find("bodies.bank-rise") || p.find(countKey) ||
        m.extensions.count("bodies.sample.bank-rise") || m.extensions.count("bodies.sample.fragment-placement"))
        throw std::invalid_argument("Fragment placement needs substrate and an independent cell registry");
    m.extend("bodies.surface.bank-profile",m.extensions.at("bodies.sample.substrate"),[](auto&){});
    p.add({"bodies.bank-profile","m",hosts,[](Sample& s,Entry& e) -> Observation {
        const auto& bound=s.inspect(e.id,cellKey);
        if (bound.status!=Status::Available) return bound;
        if (!bound.value.whole) return Observation::absent(Status::Unknown,"Missing fragment cell data");
        const auto input=std::static_pointer_cast<const Input>(bound.value.whole);
        const auto& r=input->cell.relief;
        if (!r || !r->profileM) return Observation::absent(Status::Missing,"No intermediate terrain heights");
        std::vector<double> values{r->centreM};
        values.insert(values.end(),r->edgesM.begin(),r->edgesM.end());
        for (const auto& row : *r->profileM) values.insert(values.end(),row.begin(),row.end());
        Observation out=std::move(values);
        out.resolutionM=input->cell.widthM/8;
        out.validity="Cell centre, edges and profiles along -X,+X,-Z,+Z in the placement chart.";
        return out;
    },true,true,"1","Heights from a bound placement cell at nominal chart spacing"});
    registerBankRise(m,p);
    m.extend("bodies.sample.fragment-placement",m.extensions.at("bodies.sample.bank-rise"),[](auto&){});
    p.add({countKey,"1",hosts,[](Sample& s,Entry& e) -> Observation {
        const auto& bound=s.inspect(e.id,cellKey);
        if (bound.status!=Status::Available) return bound;
        if (!bound.value.whole) return Observation::absent(Status::Unknown,"Missing fragment cell data");
        const auto input=std::static_pointer_cast<const Input>(bound.value.whole);
        const auto& [cell,site,rules,limits]=*input;
        const Bank* bank=nullptr;
        if (cell.relief && cell.relief->profileM && site.material.value.text=="mineral") {
            const auto& rise=s.inspect(e.id,"bodies.bank-rise");
            if (rise.status!=Status::Available) return rise;
            bank=static_cast<const Bank*>(rise.value.whole.get());
        }
        auto result=bank ? placeAtBank(cell,site,rules,limits,*bank) : place(cell,site,rules,limits);
        auto out=result.count;
        out.value.whole=std::make_shared<const Placement>(std::move(result));
        return out;
    },true,true,"1","Fragment proposals for one supplied cell before mesh, root and renderer exclusions"});
}

graph::Providers bindCell(graph::Providers p, const Cell& cell, const SurfaceEstimate& site,
                          const FragmentScenario& rules, Limits limits) {
    const auto input=std::make_shared<const Input>(Input{cell,site,rules,limits});
    p.add({cellKey,"",hosts,[input](Sample& s,Entry& e) -> Observation {
        const auto& at=input->site.point;
        const auto& q=s.point;
        if (e.id!=input->site.host || q.frame!=at.frame || q.metres!=at.metres || q.seconds!=at.seconds ||
            q.radius!=at.radius || q.resolutionM!=at.resolutionM || q.reality!=at.reality || q.revision!=at.revision)
            return Observation::absent(Status::Inapplicable,"Cell belongs to a different survey");
        Observation out=input->cell.id;
        out.value.whole=input;
        return out;
    },true,true,"1","One measured cell, substrate observations, scenario and delivery limits"});
    return p;
}

std::shared_ptr<const Placement> placedFragments(Sample& sample) {
    const auto& result=sample.inspect(sample.point.frame,countKey);
    if (result.status!=Status::Available || !result.value.whole)
        throw std::runtime_error("Unavailable fragment placement: "+result.value.none);
    return std::static_pointer_cast<const Placement>(result.value.whole);
}
} // namespace substrate
