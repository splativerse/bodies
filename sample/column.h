#pragma once
#include "frames.h"
#include "../system/physics.h"
#include <cmath>

namespace frames::column {
using graph::Entry, graph::Observation, graph::Sample, graph::Status, graph::Value;

inline bool scalar(const Value& v) {
    return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number);
}

inline bool positive(const Value& v) {
    return scalar(v) && v.number > 0;
}

inline Observation datum(Sample& s, Entry& e, bool pressure) {
    const auto& air = s.graph.get(e,"air").text;
    const auto& ground = s.graph.get(e,"ground").text;
    const auto& p = s.graph.get(e,"level-pressure");
    const auto& r = s.graph.get(e,"level-radius");
    if (ground == "yes" && (air == "lost" || air == "frozen")) {
        if (p.is() || r.is()) return Value::nothing("Supplied level conflicts with atmospheric loss or freeze-out");
        return Observation::absent(Status::Inapplicable,"No retained gas over the ground");
    }
    const bool surface = ground == "yes" && air == "can stay";
    if (!surface && !(ground == "no" && air == "hydrogen"))
        return Value::nothing("Unresolved atmosphere or ground");

    const auto& radius = s.graph.get(e,"radius");
    if (!surface || p.is() || r.is()) {
        if (!positive(p) || !positive(r))
            return Value::nothing("Need level-pressure and level-radius at the same atmospheric level");
        if (surface && (!positive(radius) || r.number < radius.number*stars::physics::earthRadius))
            return Value::nothing("Need an atmospheric level at or above the ground reference");
        Observation out = pressure ? p : r;
        out.validity = "Supplied spherical pressure level in the body frame. No solid surface implied.";
        return out;
    }
    const auto& initial = s.graph.get(e,"pressure");
    if (!positive(initial) || !positive(radius))
        return Value::nothing("Need positive initial ground pressure and bulk radius");
    Observation out = pressure ? initial.number*1e5 : radius.number*stars::physics::earthRadius;
    if (!positive(out.value)) return Value::nothing("Atmospheric reference outside numeric range");
    out.validity = "Initial ground pressure at the bulk radius. Climate adjustments and relief excluded.";
    return out;
}

// The spherical reference is the only place these bounds describe.
// A missing endpoint must not turn into a point estimate or dry gas.
inline Observation interval(Sample& s, Entry& e, const std::string& key, bool fraction) {
    const auto& level = s.inspect(e.id,"bodies.column-pressure");
    if (!level.value.is()) return level;
    const auto& lo = s.graph.get(e,key+"-min");
    const auto& hi = s.graph.get(e,key+"-max");
    if (lo.origin != graph::Origin::Stated || hi.origin != graph::Origin::Stated ||
        !scalar(lo) || !scalar(hi))
        return Value::nothing("Need stated "+key+"-min and "+key+"-max at the same pressure level");
    if (lo.number > hi.number || (fraction ? lo.number < 0 || hi.number > 1 : lo.number <= 0))
        return Value::nothing("Invalid or reversed bounds for "+key);
    Observation out = std::vector<double>{lo.number,hi.number};
    out.value.origin = graph::Origin::Stated;
    out.validity = level.validity + " Inclusive bounds at this level only.";
    return out;
}

inline void install(graph::Providers& p) {
    constexpr auto hosts = stars::Planet | stars::Moon;
    p.add({"bodies.column-pressure","Pa",hosts,[](Sample& s, Entry& e) { return datum(s,e,true); },
           false,false,"1","Absolute pressure at the body-fixed column reference"});
    p.add({"bodies.column-radius","m",hosts,[](Sample& s, Entry& e) { return datum(s,e,false); },
           false,false,"1","Radius at the body-fixed column reference"});
    p.add({"bodies.column-temperature","K",hosts,[](Sample& s, Entry& e) {
        return interval(s,e,"level-temperature",false);
    },false,false,"1","Stated inclusive gas temperature bounds at the reference"});
    p.add({"bodies.column-water-fraction","",hosts,[](Sample& s, Entry& e) {
        return interval(s,e,"level-water-fraction",true);
    },false,false,"1","Stated inclusive water vapour mole fraction bounds at the reference"});
    p.add({"bodies.column-water-pressure","Pa",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& fraction = s.inspect(e.id,"bodies.column-water-fraction");
        if (!fraction.value.is()) return fraction;
        const auto pressure = s.get(e.id,"bodies.column-pressure").number;
        auto bounds = fraction.value.list;
        for (auto& x : bounds) {
            const double partial = x*pressure;
            if (x > 0 && partial == 0) return Value::nothing("Water vapour pressure below numeric range");
            x = partial;
        }
        Observation out = std::move(bounds);
        out.validity = fraction.validity + " Ideal mixture. No condensation inferred.";
        return out;
    },false,false,"1","Water vapour partial pressure from mole fraction times total pressure"});
    p.add({"bodies.column-gravity","m/s2",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& ref = s.inspect(e.id,"bodies.column-radius");
        if (!ref.value.is()) return ref;
        const auto& r = s.graph.get(e,"radius");
        const auto& g = s.graph.get(e,"gravity");
        if (!positive(r) || !positive(g)) return Value::nothing("Need positive bulk radius and gravity");
        const double scale = r.number*stars::physics::earthRadius/ref.value.number;
        if (scale > 1)
            return Observation::absent(Status::Unsupported,"Enclosed mass below the bulk radius is unresolved");
        Observation out = g.number*scale*scale;
        if (!positive(out.value)) return Value::nothing("Reference gravity outside numeric range");
        out.validity = ref.validity + " Spherical gravity with unchanged enclosed mass. Rotation excluded.";
        return out;
    },false,false,"1","Inverse-square gravity at the column reference"});
    p.add({"bodies.column-mass","kg/m2",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& pressure = s.inspect(e.id,"bodies.column-pressure");
        if (!pressure.value.is()) return pressure;
        const auto& g = s.inspect(e.id,"bodies.column-gravity");
        if (!g.value.is()) return g;
        Observation out = pressure.value.number/g.value.number;
        if (!positive(out.value)) return Value::nothing("Column mass outside numeric range");
        out.validity = g.validity + " Thin hydrostatic column above the level at constant gravity.";
        return out;
    },false,false,"1","Atmospheric mass per area above the reference, pressure divided by gravity"});
}
} // namespace frames::column
