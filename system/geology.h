#pragma once
// A steady heat budget and a test for melting under a cold water-ice shell.
// These rows consume the system graph. No draws, evolution or climate feedback.
#include "physics.h"
#include "stars.h"
#include <algorithm>
#include <cmath>

namespace stars::geology {
using graph::Ask, graph::Value;
using namespace physics;

inline double massPerArea(Ask& a) {
    const double r = earthRadius * a("radius");
    return earthMass * a("mass") / (4 * pi * r * r);
}

inline Value tidal(Ask& a) {
    if (a.value("ground").text != "yes") return Value::nothing("no solid surface");
    const double period = a("period"), e = a("eccentricity");
    // The graph stores day in hours rounded to six significant digits.
    if (std::abs(a("day") / (24 * period) - 1) > 5.1e-6) return Value::nothing("spin is not synchronous");
    if (e > .1) return Value::nothing("eccentricity too large for the leading term");
    const double parent = earthMass * a.up("mass"), n = 2 * pi / (period * day);
    const double r = earthRadius * a("radius"), distance = au * a("orbit");
    // (21/2) (k2/Q) G M^2 R^5 n e^2 / a^6, spread over the whole surface.
    return 10.5 * (solidK2 / solidQ) * G * parent * parent * n * e * e * std::pow(r / (distance * distance), 3) / (4 * pi);
}

constexpr double density = 917; // ice Ih, kg/m3
inline Value shell(Ask& a) {
    const auto column = a.value("ice-column");
    if (!column.is()) return column;
    if (column.number <= 0) return Value::nothing("no water inventory");
    const auto water = a.value("water-by-light");
    if (water.is() && water.text != "frozen") return Value::nothing("light allows an unfrozen surface");
    const auto heat = a.value("heat-below");
    if (!heat.is()) return heat;
    a.note(!heat.note.empty(), heat.note);

    // Thin conductive shell with k = 651/T and a linear approximation to the
    // ice Ih melting curve between the two triple points (see geology.md).
    constexpr double sigma = 5.670374419e-8, low = 611.657, high = 208.566e6;
    const double surface = std::pow(std::pow(a("balance"), 4) + heat.number / sigma, .25);
    const auto air = a.value("pressure");
    const double p0 = air.is() ? air.number * 1e5 : 0., gradient = density * a("gravity");
    if (p0 >= high) return Value::nothing("surface pressure beyond ice Ih");
    const auto melts = [&](double z) {
        const double t = 273.16 - (273.16 - 251.165) * std::max(0., p0 + gradient * z - low) / (high - low);
        // Compare log temperatures so a hot, deep trial column cannot overflow.
        return surface > 0 && heat.number * z >= 651 * std::log(t / surface);
    };
    if (melts(0)) return Value::nothing("too warm for an ice lid");
    const double thin = .1 * earthRadius * a("radius"), limit = (high - p0) / gradient;
    double left = 0., right = std::min({1000 * column.number, thin, limit});
    if (!melts(right)) {
        if (right == 1000 * column.number) return column.number;
        return Value::nothing(right == limit ? "high-pressure ice before melting" : "shell too thick for the thin-shell model");
    }
    for (int i = 0; i < 32; ++i) {
        const double middle = (left + right) / 2;
        if (melts(middle)) right = middle;
        else left = middle;
    }
    if (p0 + gradient * right < low) return Value::nothing("too little pressure for liquid water");
    return right / 1000;
}

inline void install(graph::Module& to) {
    using namespace graph;
    using R = Requirement;
    std::vector<R> needs{{R::Edge, "star", "planet"}, {R::Edge, "planet", "moon"},
                         {R::Property, "star", "age", "Gyr"}, {R::Property, "star", "mass", "earth"}};
    for (const char* kind : {"planet", "moon"}) {
        for (const char* name : {"ground", "rock", "ice", "eccentricity", "water-by-light"})
            needs.push_back({R::Property, kind, name});
        needs.insert(needs.end(), {{R::Property, kind, "mass", "earth"}, {R::Property, kind, "radius", "earth"},
                                   {R::Property, kind, "period", "day"}, {R::Property, kind, "day", "hour"},
                                   {R::Property, kind, "orbit", "au"}, {R::Property, kind, "balance", "K"},
                                   {R::Property, kind, "pressure", "bar"}, {R::Property, kind, "gravity", "m/s2"}});
    }
    to.extend("bodies.geology.ice", needs, [](Module& m) {
        constexpr Kinds worlds = Planet | Moon;
        const auto solid = [](Graph& g, Entry& b) { return g.get(b, "ground").text == "yes"; };
        const auto wet = [solid](Graph& g, Entry& b) { return solid(g, b) && g.get(b, "ice").number > 0; };
        m.rules.push_back({"heat-rock", "W/m2", worlds, "radiogenic heat from the silicate mass, 3.4 pW/kg at 4.5 Gyr and tenfold at birth (after Nimmo and Pappalardo 2016)", [](Ask& a) -> Value {
            if (a.value("ground").text != "yes") return Value::nothing("no solid surface");
            return massPerArea(a) * a("rock") * 3.4e-12 * std::pow(10., 1 - a.root("age") / 4.5);
        }, solid});
        m.rules.push_back({"heat-tide", "W/m2", worlds, "synchronous eccentricity tide, k2/Q = .003 as in lock-time, zero obliquity assumed", tidal, solid});
        m.rules.push_back({"heat-below", "W/m2", worlds, "radiogenic heat plus the eccentricity tide where known", [](Ask& a) -> Value {
            const auto rock = a.value("heat-rock");
            if (!rock.is()) return rock;
            const auto tide = a.value("heat-tide");
            a.note(!tide.is(), "radiogenic only, " + tide.none);
            return rock.number + (tide.is() ? tide.number : 0.);
        }, solid});
        m.rules.push_back({"ice-column", "km", worlds, "all water spread over the surface at the density of ice Ih, 917 kg/m3", [](Ask& a) -> Value {
            if (a.value("ground").text != "yes") return Value::nothing("no solid surface");
            return massPerArea(a) * a("ice") / (1000 * density);
        }, wet});
        m.rules.push_back({"ice-shell", "km", worlds, "conductive ice down to the first melt or the end of the water column, whichever comes first", shell, wet});
        m.rules.push_back({"buried-water", "", worlds, "can the ice reach melting before the water runs out under steady conduction?", [](Ask& a) -> Value {
            const auto lid = a.value("ice-shell");
            if (!lid.is()) return lid;
            const auto column = a.value("ice-column");
            if (!column.is()) return column;
            a.note(!lid.note.empty(), lid.note);
            return lid.number < column.number ? "possible" : "frozen";
        }, wet});
        for (const char* name : {"heat-rock", "heat-tide", "heat-below", "ice-column", "ice-shell"})
            m.ranges[name] = {0, HUGE_VAL};
    });
}
} // namespace stars::geology
