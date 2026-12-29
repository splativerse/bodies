#pragma once
#include "graph.h"
#include <cmath>

namespace stars::loose {
// The disk is fixed in the host frame. Consumers decide whether a query
// lies inside it. Never infer a supply or strength from a material name.
inline void install(graph::Module& module) {
    using R = graph::Requirement;
    module.extend("bodies.surface.loose-survey", {{R::Property,"planet","radius","earth"},
                  {R::Property,"moon","radius","earth"}}, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& kind : m.kinds)
            if (kind.name == "planet" || kind.name == "moon") worlds |= kind.bit;
        const auto input = [&](const char* key, const char* unit, const char* description,
                               graph::Range range = {0,HUGE_VAL}) {
            m.rules.push_back({key,unit,worlds,description,
                [](graph::Ask&) { return graph::Value::nothing("no stated loose material observation"); },
                [key](graph::Graph&, graph::Entry& e) { return e.stated.count(key); }});
            m.ranges[key] = range;
        };
        input("loose-latitude","degree","Body-fixed survey centre, north positive",{-90,90});
        input("loose-longitude","degree","Body-fixed survey centre, east positive",{-180,180});
        input("loose-radius","m","Surface distance from the survey centre to its edge",{0,HUGE_VAL,true});
        input("loose-depth","m","Thickness of available loose material in the survey disk");
        input("loose-friction","","Dimensionless friction coefficient in the survey disk");
        input("loose-resistance","m/s2","Additional resisting acceleration in the survey disk");
    });
}
} // namespace stars::loose
