#pragma once
#include "jet_scale.h"
#include "physics.h"
#include "graph.h"
#include <cmath>

namespace stars::envelope {
using graph::Ask, graph::Value;

// One global reference layer. No vertical column or particular cloud
// pressure follows from the bulk hydrogen fraction.
inline Value level(Ask& a) {
    if (a.value("ground").text != "no" || a.value("air").text != "hydrogen")
        return Value::nothing("requires a hydrogen envelope without exposed ground");
    a.note(true, "The visible layer is placed at the bulk radius. Its pressure is unknown.");
    return "visible-proxy";
}

inline Value beta(Ask& a) {
    const double latitude = a("envelope-latitude"), radius = a("envelope-radius"), spin = a("envelope-rotation");
    if (!(std::abs(latitude) < 90 && radius > 0 && spin > 0))
        return Value::nothing("needs positive radius and rotation away from a pole");
    if (spin * spin * radius >= a("gravity"))
        return Value::nothing("rotation reaches the equatorial breakup limit");
    const double gradient = jets::gradient(spin, radius, std::cos(latitude * physics::pi / 180));
    if (!(std::isfinite(gradient) && gradient > 0)) return Value::nothing("invalid Coriolis gradient");
    return gradient;
}

inline Value spacing(Ask& a) {
    const auto& gradient = a.value("envelope-beta");
    if (!gradient.is()) return Value::nothing(gradient.none);
    const double wind = a("envelope-wind");
    if (!(gradient.number > 0 && wind > 0))
        return Value::nothing("jet spacing needs nonzero eddy speed and a positive Coriolis gradient");
    const double metres = jets::spacing(gradient.number,wind);
    if (!(metres > 0 && metres <= physics::pi * a("envelope-radius")))
        return Value::nothing("no resolved spacing within a pole-to-pole arc");
    a.note(true, "Estimated alternating band spacing. No measured circulation or error bounds.");
    return metres;
}

struct Field {
    const char* key;
    const char* unit;
    const char* method;
    Value (*resolve)(Ask&);
};
inline constexpr Field fields[] = {
    {"envelope-level", "", "Visible layer proxy at the graph radius", level},
    {"envelope-radius", "m", "Bulk radius in metres", [](Ask& a) -> Value {
        return a("radius") * physics::earthRadius;
    }},
    {"envelope-rotation", "rad/s", "Angular speed from the sidereal day", [](Ask& a) -> Value {
        return 2 * physics::pi / (3600 * a("day"));
    }},
    {"envelope-wind", "m/s", "Assumed RMS eddy speed, log-uniform from 20 to 150 m/s", [](Ask& a) -> Value {
        a.note(true, "Illustrative prior. Local wind, direction and uncertainty are unknown.");
        return 20 * std::pow(7.5,a.dice());
    }},
    {"envelope-latitude", "degree", "Representative midlatitude for a single global jet scale", [](Ask&) -> Value {
        return 45.;
    }},
    {"envelope-beta", "1/(m*s)", "Northward Coriolis gradient at the reference latitude", beta},
    {"envelope-jet-spacing", "m", "Half a wavelength at the Rhines (1975) transition wavenumber", spacing}
};

inline void install(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (auto kind : {"planet","moon"})
        needs.insert(needs.end(), {{R::Property,kind,"ground"}, {R::Property,kind,"air"},
            {R::Property,kind,"radius","earth"}, {R::Property,kind,"day","hour"}, {R::Property,kind,"gravity","m/s2"}});
    module.extend("bodies.atmosphere.envelope", needs, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& k : m.kinds)
            if (k.name == "planet" || k.name == "moon") worlds |= k.bit;
        for (const auto& field : fields) {
            m.rules.push_back({field.key,field.unit,worlds,field.method,[field](Ask& a) -> Value {
                if (field.resolve != level && (a.value("envelope-level").text != "visible-proxy" ||
                    a.value("ground").text != "no" || a.value("air").text != "hydrogen"))
                    return Value::nothing("no reference envelope layer");
                return field.resolve(a);
            }, [field](graph::Graph& g, graph::Entry& e) {
                return e.stated.count(field.key) || g.get(e,"ground").text == "no";
            }});
        }
        m.ranges["envelope-latitude"] = {-90,90};
        m.ranges["envelope-wind"] = {0,HUGE_VAL};
        for (auto name : {"envelope-rotation","envelope-radius","envelope-beta","envelope-jet-spacing"})
            m.ranges[name] = {0,HUGE_VAL,true};
    });
}
} // namespace stars::envelope
