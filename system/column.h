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
        const auto input = [&](const char* key, const char* unit, const char* description) {
            m.rules.push_back({key,unit,worlds,description,
                [](graph::Ask&) { return graph::Value::nothing("no stated atmospheric reference"); },
                [key](graph::Graph&, graph::Entry& e) { return e.stated.count(key) || e.given.count(key); }});
            m.ranges[key] = {0,HUGE_VAL,true};
        };
        input("level-pressure","Pa","Absolute atmospheric pressure at level-radius");
        input("level-radius","m","Distance from the body centre at level-pressure");
    });
}
} // namespace stars::column
