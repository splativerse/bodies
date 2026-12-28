#include "land_site.h"
#include "../climate/site.h"
#include "../modules/surface/shoreline.h"
#include "../system/stars.h"
#include "../system/places.h"
#include <life/community.h>
#include <soil.h>
#include <QJsonArray>

namespace land {
namespace {
using graph::Observation, graph::Status;
constexpr auto contactKey = "bodies.land-contact";

std::shared_ptr<const life::Pool> candidates(graph::Sample& sample, graph::Entry& host) {
    if (sample.graph.get(host,"biosphere").text != "established") return {};
    // The generator key identifies the planet even when a route, catalogue
    // edit or observer clock changes the enclosing request digest.
    return std::make_shared<life::Pool>(life::Pool::generate(host.id,"1",host.seed));
}

// Use the same declarations to publish the schema and to evaluate the
// providers locally. All callbacks expire with this one projected query.
struct Fields {
    climate::Season season;
    soil::Inputs inputs;
    graph::Providers rules(const Observation& pool) const {
        graph::Providers local;
        const auto field = [&](const char* name, const char* unit, const Observation& value, const char* method) {
            local.add({name,unit,stars::Planet,[value](auto&,auto&){return value;},true,true,"1",method});
        };
        field("bodies.land-temperature","K",season.temperatureK,"Zonal liquid-season mean at ground elevation");
        field("bodies.land-light","W/m2",season.lightWm2,"Zonal liquid-season incident light including darkness at sea level");
        field("bodies.land-liquid","1",season.liquidFraction,"Fraction of orbit admitting liquid water");
        field("bodies.land-rain","kg/m2/day",season.precipitationKgM2Day,"Potential liquid supply before runoff");
        field("bodies.land-grade","1",inputs.slope,"Central differences across the surveyed footprint");
        soil::registerProviders(local,stars::Planet,[this](auto&,auto&){return inputs;},soil::exampleAssumptions());
        life::registerCommunity(local,stars::Planet,
            [pool](auto&,auto&){return std::static_pointer_cast<const life::Pool>(pool.value.whole);},
            [this](graph::Sample& s, graph::Entry& e) {
                life::Site site;
                site.source = "Seasonal climate, static plate survey and assumed soil column";
                const auto& state = s.graph.get(e,"biosphere").text;
                if (state == "established") site.occupancy = life::Occupancy::Established;
                if (state == "sterile") site.occupancy = life::Occupancy::Sterile;
                site.temperatureK = season.temperatureK;
                site.lightWm2 = season.lightWm2;
                site.rooting = s.inspect(e.id,"bodies.soil-rooting");
                site.moisture = s.inspect(e.id,"bodies.soil-moisture");
                return site;
            });
        return local;
    }
};
using Readings = std::map<std::string,Observation>;
Observation contact(graph::Sample& s, graph::Entry& e) {
    if (!s.point.radius)
        return Observation::absent(Status::Unsupported,"Select a positive footprint radius to sample land");
    const auto& wet = s.inspect(e.id,"ray.terrain.wet-share");
    if (!wet.value.is()) return wet;
    const auto site = std::static_pointer_cast<const surface::Footprint>(wet.value.whole);
    if (!site || !wet.resolutionM)
        return Observation::absent(Status::Missing,"Need a calibrated terrain footprint");
    if (site->inundated)
        return Observation::absent(Status::Inapplicable,"Centre below the shoreline");
    if (s.graph.get(e,"sea-of").text != "water" || s.graph.get(e,"sea-phase").text != "liquid")
        return Observation::absent(Status::Unsupported,"Land model requires a liquid water sea");
    const double lat = site->latitudeDeg, lon = site->longitudeDeg;
    const double a = lat * places::pi / 180, o = lon * places::pi / 180;
    const double r = site->referenceRadiusM + site->groundM;
    auto point = s.point;
    point.frame = e.id;
    point.metres = {r*std::cos(a)*std::sin(o), r*std::sin(a), r*std::cos(a)*std::cos(o)};
    point.resolutionM = wet.resolutionM;
    Fields f{climate::landSeason(s.graph,e,lat,site->groundM-site->seaLevelM),{}};
    auto& in = f.inputs;
    in.inundated = 0.;
    in.inundated.resolutionM = wet.resolutionM;
    in.wetShare = wet;
    in.slope = site->grade;
    in.slope.resolutionM = std::max(2*point.radius,*point.resolutionM);
    in.precipitationKgM2Day = f.season.precipitationKgM2Day;
    in.lightWm2 = f.season.lightWm2;
    in.liquidFraction = f.season.liquidFraction;
    in.yearDays = s.graph.get(e,"period");
    const auto rules = f.rules(s.inspect(e.id,"life.pool"));
    graph::Sample local(s.graph,rules,point);
    auto fields = std::make_shared<Readings>();
    for (const auto& [key,_] : rules.registered())
        fields->emplace(key,local.inspect(e.id,key));
    Observation out(std::vector<double>(point.metres.begin(),point.metres.end()));
    out.value.whole = std::move(fields);
    out.resolutionM = point.resolutionM;
    out.validity = "Plate terrain Cartesian metres in the target frame. Wet share uses five samples as an area proxy.";
    return out;
}
} // namespace

void registerProviders(graph::Module& module, graph::Providers& registry) {
    using R = graph::Requirement;
    module.extend("bodies.sample.land",{{R::Property,"planet","period","day"},{R::Property,"planet","biosphere"},
        {R::Property,"planet","sea-of"},{R::Property,"planet","sea-phase"}},[](auto&){});
    registry.add({contactKey,"m",stars::Planet,
        contact,true,true,"1","Body-fixed ground position on surveyed terrain"});
    const Fields schema{{0.,0.,0.,0.},{}};
    const auto local = schema.rules(0.);
    for (auto [key,rule] : local.registered()) {
        if (key == "life.pool") {
            rule.evaluate = [](auto& s,auto& e) -> Observation {
                const auto& state = s.graph.get(e,"biosphere");
                if (!state.is()) return Observation::absent(Status::Unknown,state.none);
                auto pool = candidates(s,e);
                if (!pool) return Observation::absent(Status::Inapplicable,"No established biosphere");
                Observation result(pool->id);
                result.value.whole = std::move(pool);
                return result;
            };
        } else {
            rule.evaluate = [name=key](graph::Sample& s, graph::Entry& e) -> Observation {
                const auto& ground = s.inspect(e.id,contactKey);
                if (!ground.value.is()) return ground;
                return std::static_pointer_cast<const Readings>(ground.value.whole)->at(name);
            };
        }
        registry.add(std::move(rule));
    }
}

void describe(QJsonObject& output, const graph::Value& cover) {
    const auto community = std::static_pointer_cast<const life::Community>(cover.whole);
    QJsonArray members;
    for (const auto& m : community->members)
        members.append(QJsonObject{{"id",QString::fromStdString(m.lineage.id)},{"stratum",life::nameOf(m.lineage.stratum)},
                                   {"form",life::nameOf(m.lineage.form)},{"fraction",m.fraction}});
    output["members"] = members;
    output["patchWidthM"] = community->patchWidthM();
}
} // namespace land
