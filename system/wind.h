#pragma once
#include "graph.h"
#include <array>
#include <cmath>

namespace stars::wind {
// A steady, local boundary condition. The centre and offsets name a fixed
// point in the body's tangent chart, independent of any observer or renderer.
struct Field {
    const char *name, *unit, *description;
    double low, high;
};
// systems() can run during static initialization in another translation
// unit. Keep the table constant even where std::nextafter is not constexpr.
inline constexpr double lastBearing = 359.99999999999994; // next double below 360°
inline constexpr std::array fields {
    Field{"wind-latitude", "degree", "Body-fixed wind chart centre, north positive", -90, 90},
    Field{"wind-longitude", "degree", "Body-fixed wind chart centre, east positive", -180, 180},
    Field{"wind-speed", "m/s", "Stated steady local wind speed. Zero means calm", 0, HUGE_VAL},
    Field{"wind-toward", "degree", "Direction of motion clockwise from local north", 0, lastBearing},
    Field{"wind-east", "m", "Optional tangent displacement east from chart centre, paired with wind-north", -HUGE_VAL, HUGE_VAL},
    Field{"wind-north", "m", "Optional tangent displacement north from chart centre, paired with wind-east", -HUGE_VAL, HUGE_VAL}
};

inline void install(graph::Module& module) {
    using R = graph::Requirement;
    module.extend("bodies.wind.observation", {{R::Node, "planet"}, {R::Node, "moon"}}, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& kind : m.kinds)
            if (kind.name == "planet" || kind.name == "moon") worlds |= kind.bit;
        for (const auto& field : fields) {
            m.rules.push_back({field.name, field.unit, worlds, field.description,
                [](graph::Ask&) { return graph::Value::nothing("no wind observation"); },
                [key = field.name](graph::Graph&, graph::Entry& entry) {
                    return entry.stated.count(key) || entry.given.count(key);
                }});
            m.ranges[field.name] = {field.low, field.high};
        }
    });
}
} // namespace stars::wind
