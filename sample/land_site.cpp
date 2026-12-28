#include "land_site.h"
#include "../climate/site.h"
#include "../climate/climate.h"
#include "../modules/surface/shoreline.h"
#include "../system/stars.h"
#include "../system/places.h"
#include <life/community.h>
#include <life/stages.h>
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

const auto growthAssumptions = life::exampleGrowthScenario();

Observation growth(graph::Sample& s, graph::Entry& e) {
    const auto& cover = s.inspect(e.id,"life.cover");
    if (!cover.value.is()) return cover;
    const auto community = std::static_pointer_cast<const life::Community>(cover.value.whole);
    if (!community) return Observation::absent(Status::Missing,"Missing resolved local community");

    life::GrowthSite loads;
    if (!community->members.empty()) {
        const auto& pressure = s.graph.get(e,"climate-pressure"); // bar
        const auto& molar = s.graph.get(e,"air-weight"); // g/mol
        const auto& temp = community->site.temperatureK;
        const auto positive = [](const graph::Value& v) {
            return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number) && v.number > 0;
        };
        if (!positive(pressure) || !positive(molar) || !positive(temp.value))
            return Observation::absent(Status::Unknown,"Need climate pressure, molar mass and liquid-season temperature");
        loads.gravityMps2 = s.graph.get(e,"gravity");
        loads.gasDensityKgM3 = (pressure.number * 1e5) * (molar.number / 1000.) / (climate::gas * temp.value.number);
        loads.gasDensityKgM3.resolutionM = temp.resolutionM;
        loads.availablePa = 800000.;
        loads.windMps = 5.;
        loads.gustMps = 15.;
        loads.source = "Graph gravity and ideal gas density from modeled sea-level pressure, bulk air molar mass "
                       "and seasonal ground temperature. Assumed water potential because soil fill does not "
                       "determine pressure. Assumed steady wind and gust because local wind loads are unresolved.";
    }
    const auto report = std::make_shared<const life::GrowthReport>(
        life::resolveGrowth(*community,loads,growthAssumptions));
    auto result = report->viable;
    if (result.value.is()) result.value.whole = report;
    return result;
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
        local.add({"life.growth","1",stars::Planet,growth,true,true,"1",
                   "Count of local lineages with a viable tested size under illustrative loading conditions"});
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
        {R::Property,"planet","gravity","m/s2"},{R::Property,"planet","air-weight","g/mol"},
        {R::Property,"planet","climate-pressure","bar"},{R::Property,"planet","sea-of"},{R::Property,"planet","sea-phase"}},[](auto&){});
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

void describeGrowth(QJsonObject& output, const graph::Value& growth) {
    const auto report = std::static_pointer_cast<const life::GrowthReport>(growth.whole);
    const auto budget = [](const life::Budget& b) {
        return QJsonObject{{"liftPa",b.liftPa},{"flowLossPa",b.flowLossPa},{"remainingPa",b.remainingPa},
                           {"steadyNm",b.steadyNm},{"gustNm",b.gustNm},{"stemRemainingNm",b.stemRemainingNm},
                           {"anchorageRemainingNm",b.anchorageRemainingNm},{"heightRemainingM",b.heightRemainingM}};
    };
    QJsonArray shapes, rejected;
    for (const auto& shape : report->shapes)
        shapes.append(QJsonObject{{"id",QString::fromStdString(shape.lineageId)},{"form",life::nameOf(shape.form)},
                                  {"stratum",life::nameOf(shape.stratum)},{"fraction",shape.fraction},
                                  {"heightM",shape.heightM},{"crownRadiusM",shape.crownRadiusM},{"budget",budget(shape.budget)}});
    for (const auto& trial : report->trials) if (!trial.exclusions.empty()) {
        QJsonArray reasons;
        for (const auto& reason : trial.exclusions) reasons.append(QString::fromStdString(reason));
        QJsonObject row{{"id",QString::fromStdString(trial.check.lineageId)},{"heightM",trial.plant.heightM},
                        {"reasons",reasons}};
        if (trial.check.budget) row["budget"] = budget(*trial.check.budget);
        rejected.append(row);
    }
    output["shapes"] = shapes;
    output["rejected"] = rejected;
    if (report->trials.empty()) return; // no loading assumptions needed for an empty community
    const auto& loads = report->site;
    output["loads"] = QJsonObject{{"gravityMps2",loads.gravityMps2.value.number},
                                  {"gasDensityKgM3",loads.gasDensityKgM3.value.number},
                                  {"source",QString::fromStdString(loads.source)}};
    const auto& scenario = growthAssumptions;
    QJsonArray fractions;
    for (double f : scenario.heightFractions) fractions.append(f);
    QJsonObject forms;
    for (const auto& [kind,f] : scenario.forms)
        forms[life::nameOf(kind)] = QJsonObject{{"crownRadiusRatio",f.crownRadiusRatio},
            {"stemRadiusRatio",f.stemRadiusRatio},{"frontalFraction",f.frontalFraction},
            {"crownLeverRatio",f.crownLeverRatio},{"crownDrag",f.crownDrag}};
    output["assumptions"] = QJsonObject{{"source",QString::fromStdString(scenario.source)},
        {"windMps",loads.windMps.value.number},{"gustMps",loads.gustMps.value.number},
        {"availablePa",loads.availablePa.value.number},{"heightFractions",fractions},{"forms",forms},
        {"liquidDensityKgM3",scenario.liquidDensityKgM3},{"flowM3sPerM2",scenario.flowM3sPerM2},
        {"resistancePaSPerM2",scenario.resistancePaSPerM2},{"reservePa",scenario.reservePa},
        {"stemStrengthPa",scenario.stemStrengthPa},{"stemDrag",scenario.stemDrag},
        {"anchorageNmPerM2",scenario.anchorageNmPerM2}};
}
} // namespace land
