#include "soil.h"
#include "fines.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using graph::Observation, graph::Status;
#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
void balanced(const soil::Result& result) {
    CHECK(result.budget.has_value());
    const auto& b = *result.budget;
    const auto water = b.initialKgM2 + b.precipitationKgM2;
    const auto accounted = b.runoffKgM2 + b.evaporationKgM2 + b.overflowKgM2 + b.finalKgM2;
    CHECK(std::abs(water - accounted) < 1.e-10);
    CHECK(b.finalKgM2 >= 0 && b.finalKgM2 <= b.capacityKgM2);
    CHECK(b.evaporationKgM2 >= 0 && b.evaporationKgM2 <= b.evaporationLimitKgM2);
    CHECK(result.moisture.value.number >= 0 && result.moisture.value.number <= 1);
}

void finePatch() {
    using soil::FinePatch;
    const auto flooded = Observation::absent(Status::Inapplicable,"Inundated centre");
    FinePatch all, reverse, half, edge, submerged;
    for (int z=-5; z<=5; ++z) for (int x=-5; x<=5; ++x) {
        all.observe(x,z,1.);
        reverse.observe(-x,-z,1.);
        half.observe(x,z,.5);
        edge.observe(x,z,x < 0 ? flooded : Observation(z <= 0 ? 1. : 0.));
        submerged.observe(x,z,flooded);
    }
    const auto grid = all.resolve(7);
    CHECK(grid.size() == 353*353 && reverse.resolve(7) == grid && all.resolve(8) != grid);
    CHECK(grid.front() == 118 && grid[176*353+176] == 97 && grid.back() == 124);
    const auto thin = half.resolve(7), wet = submerged.resolve(7);
    for (std::size_t i=0; i<grid.size(); ++i) CHECK(thin[i] == grid[i]/2 && wet[i] == 0);

    const auto shore = edge.resolve(7);
    const auto at = FinePatch::at;
    CHECK(at(shore,-88,-88) == 0 && at(shore,88,88) == 0);
    CHECK(at(shore,-8,0) == at(grid,-8,0) && at(shore,-8,0) > 0); // flooded neighbour
    CHECK(at(shore,0,8) == at(thin,0,8)); // dry neighbour with zero rooting
    CHECK(at(grid,-88,-88) == grid.front()/255. && at(grid,88,88) == grid.back()/255.);
    CHECK(at(grid,-87.75,-87.75) == (grid[0]+grid[1]+grid[353]+grid[354])/(4.*255.));

    const auto rejects = [](auto call) {
        try { call(); CHECK(false); } catch (const std::invalid_argument&) {}
    };
    FinePatch incomplete;
    rejects([&] { incomplete.resolve(7); });
    rejects([&] { all.observe(0,0,1.); });
    rejects([&] { incomplete.observe(-6,0,0.); });
    rejects([&] { incomplete.observe(0,0,Observation::absent(Status::Unknown,"No survey")); });
    rejects([&] { incomplete.observe(0,0,1.1); });
    rejects([&] { at({},0,0); });
    rejects([&] { at(grid,0,89); });
}
}

int main() try {
    CHECK(soil::rootableFraction(0.,0.,.5) == 0.);
    CHECK(soil::rootableFraction(.25,.25,.5) == .375);
    CHECK(soil::rootableFraction(.25,1.,.5) == .75);
    const graph::Point contact{"plot",{1,2,3},42,4,2,"fixture","1"};
    const auto reference = soil::exampleAssumptions();
    soil::Inputs fields{0.,.2,0.,0.,0.,.5,200.};
    fields.wetShare.resolutionM = 4;
    fields.precipitationKgM2Day.resolutionM = 1e6;
    fields.precipitationKgM2Day.validity = "Modeled downward flux";
    const auto sample = [&] {return soil::estimate(contact,fields,reference);};
    const auto quiet = sample();
    balanced(quiet);
    CHECK(quiet.moisture.value.number == .5 && quiet.rooting.value.number == .8);
    CHECK(quiet.point.radius == 4 && quiet.point.seconds == 42);
    CHECK(quiet.inputs.precipitationKgM2Day.validity == "Modeled downward flux");
    CHECK(quiet.moisture.resolutionM == 1e6 && quiet.rooting.resolutionM == 4);
    CHECK(!quiet.moisture.uncertainty && quiet.moisture.validity.find("Assumed") != std::string::npos);
    CHECK(quiet.budget->capacityKgM2 == 75 && quiet.budget->days == 100);

    fields.lightWm2 = 75 * 2.5e6 / (100 * 86400 * reference.evaporationEnergyFraction);
    const auto drought = sample();
    balanced(drought);
    CHECK(drought.budget->finalKgM2 == 0 && drought.budget->evaporationKgM2 == 37.5);
    CHECK(std::abs(drought.moisture.value.number - .125) < 1e-12);
    fields.lightWm2 = 0.;
    fields.precipitationKgM2Day = 1.5;
    const auto wet = sample();
    balanced(wet);
    CHECK(wet.budget->overflowKgM2 == 112.5 && wet.moisture.value.number == .9375);
    fields.slope = reference.runoffGrade;
    const auto grade = sample();
    balanced(grade);
    CHECK(grade.budget->runoffKgM2 == 75 && grade.moisture.value.number == .875);
    auto shallow = reference;
    shallow.depthM /= 2;
    const auto thin = soil::estimate(contact,fields,shallow);
    CHECK(thin.budget->capacityKgM2 == 37.5 && thin.rooting.value.number == .4);

    fields.liquidFraction = 0.;
    CHECK(sample().moisture.status == Status::Inapplicable);
    fields.liquidFraction = .5;
    fields.precipitationKgM2Day = Observation::absent(Status::Missing,"unmeasured");
    const auto missing = sample();
    CHECK(missing.moisture.status == Status::Unknown && !missing.budget);
    CHECK(missing.moisture.value.none.find("unmeasured") != std::string::npos);
    CHECK(missing.rooting.value.number == .8);
    fields.precipitationKgM2Day = -1.;
    CHECK(sample().moisture.status == Status::Unknown);
    fields.inundated = 1.;
    CHECK(sample().rooting.status == Status::Inapplicable && sample().moisture.status == Status::Inapplicable);
    CHECK(soil::estimate(contact,{},reference).rooting.status == Status::Unknown);
    try {soil::estimate(contact,fields,{}); CHECK(false);}
    catch (const std::invalid_argument&) {}
    auto invalid = contact;
    invalid.seconds = std::numeric_limits<double>::infinity();
    try {soil::estimate(invalid,fields,reference); CHECK(false);}
    catch (const std::invalid_argument&) {}

    graph::Module module;
    module.root = "plot";
    module.kinds.push_back({1,"plot"});
    graph::Graph world(module,7);
    graph::Providers providers;
    int calls = 0;
    try {soil::registerProviders(providers,1,{},reference); CHECK(false);}
    catch (const std::invalid_argument&) {}
    CHECK(providers.registered().empty());
    soil::registerProviders(providers,1,[&](auto&,auto&){++calls; return missing.inputs;},reference);
    graph::Sample query(world,providers,contact);
    CHECK(query.get("plot","bodies.soil-rooting").number == .8);
    CHECK(query.inspect("plot","bodies.soil-moisture").status == Status::Unknown);
    CHECK(calls == 1);
    finePatch();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
