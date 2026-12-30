#pragma once
#include "graph.h"
#include <cmath>

namespace stars::column {
// Optional inputs describe the same body-fixed spherical level. Neither
// the bulk radius nor the visible-layer proxy fixes its pressure.
inline void install(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (auto kind : {"planet", "moon"})
        needs.insert(needs.end(), {{R::Property,kind,"ground"}, {R::Property,kind,"air"},
            {R::Property,kind,"pressure","bar"}, {R::Property,kind,"radius","earth"},
            {R::Property,kind,"gravity","m/s2"}});
    module.extend("bodies.atmosphere.reference", needs, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& kind : m.kinds)
            if (kind.name == "planet" || kind.name == "moon") worlds |= kind.bit;
        const auto input = [&](const char* key, const char* unit, const char* description,
                               graph::Range range = {0,HUGE_VAL,true}) {
            m.rules.push_back({key,unit,worlds,description,
                [](graph::Ask&) { return graph::Value::nothing("no stated atmospheric reference"); },
                [key](graph::Graph&, graph::Entry& e) { return e.stated.count(key) || e.given.count(key); }});
            m.ranges[key] = range;
        };
        input("level-pressure","Pa","Absolute atmospheric pressure at level-radius");
        input("level-radius","m","Distance from the body centre at level-pressure");
        input("level-molar-mass","g/mol","Dry carrier molar mass at the pressure reference");
        input("level-dry-exponent","","Dry carrier gas constant divided by constant-pressure heat capacity",{0,1,true});
        input("level-east-wind","m/s","Equatorial eastward speed relative to the rotating host",{-HUGE_VAL,HUGE_VAL});
        m.rules.push_back({"level-wind-source","",worlds,"Use ascent to estimate drift from a co-rotating parcel",
            [](graph::Ask&) { return graph::Value::nothing("no wind model selected"); },
            [](graph::Graph&, graph::Entry& e) { return e.stated.count("level-wind-source") || e.given.count("level-wind-source"); }});
        input("level-upper-east-wind","m/s","Equatorial eastward speed in the upper half of the ice profile",{-HUGE_VAL,HUGE_VAL});
        input("level-haze-fraction","","Fraction of column mass in suspended aerosol",{0,1});
        input("level-haze-extinction","m2/kg","Aerosol mass extinction in the visible band",{0,HUGE_VAL});
        input("level-haze-base","m","Bottom of the aerosol layer above the pressure reference",{0,HUGE_VAL});
        input("level-haze-top","m","Top of the aerosol layer above the pressure reference");
        input("level-haze-red","","Aerosol single-scattering albedo in red",{0,1});
        input("level-haze-green","","Aerosol single-scattering albedo in green",{0,1});
        input("level-haze-blue","","Aerosol single-scattering albedo in blue",{0,1});
        input("level-ice-slip","","Fraction of torque-free drift difference between ice profile halves",{0,1});
        input("level-ice-deformation","","Strength of zonal deformation in the shared ice envelope",{0,1});
        input("level-ice-taper","","Maximum fractional reduction in local ice profile thickness",{0,.75});
        m.rules.push_back({"level-ice-source","",worlds,"Use regional for the supported seasonal latitudes",
            [](graph::Ask&) { return graph::Value::nothing("no regional ice source selected"); },
            [](graph::Graph&, graph::Entry& e) { return e.stated.count("level-ice-source") || e.given.count("level-ice-source"); }});
        input("level-ice-latitude","degree","Select a sea-level seasonal ascent on the 10 degree climate grid",{-90,90});
        input("level-ice-retained","","Fraction of available ice remaining suspended",{0,1});
        input("level-ice-particles","1/m2","Suspended particle count per square metre after loss",{0,HUGE_VAL});
        input("level-ice-extinction","m2/kg","Mass extinction of suspended ice in the visible band",{0,HUGE_VAL});
        input("level-temperature-min","K","Inclusive lower gas temperature at the pressure reference");
        input("level-temperature-max","K","Inclusive upper gas temperature at the pressure reference");
        input("level-water-fraction-min","","Inclusive lower water vapour mole fraction at the pressure reference",{0,1});
        input("level-water-fraction-max","","Inclusive upper water vapour mole fraction at the pressure reference",{0,1});
    });
}
} // namespace stars::column
