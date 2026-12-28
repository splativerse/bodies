#pragma once
#include "stars.h"
#include "physics.h"
#include "places.h"
#include <algorithm>

namespace stars::companions {
using graph::Ask, graph::Entry, graph::Graph, graph::Module, graph::Value;

// Preserve the existing S-type system. Estimate a conservative separation
// after resolving the primary's planets and belts, without redrawing them.
inline double clearance(Ask& a) {
    double extent = 0;
    for (const auto* body : a.beside(Planet | Belt)) {
        if (!a.valueOf(*body, "room").is()) continue;
        const double edge = body->kind == Belt ? a.of(*body, "outer") * 1000 / physics::au :
            a.of(*body, "orbit") * (1 + a.of(*body, "eccentricity"));
        extent = std::max(extent, edge);
    }
    const double radii = (a("radius") + a.up("radius")) * physics::earthRadius / physics::au;
    return std::max({.1, 10 * radii, 6 * extent});
}

inline Value room(Ask& a) {
    if (a.self().parent->parent) return Value::nothing("only one companion level is supported");
    for (const auto* other : a.beside(Star))
        if (other->id < a.self().id) return Value::nothing("only one companion is supported");
    if (a("mass") > a.up("mass") || a("mass") < .08 * physics::sunMass || a("age") > a("life"))
        return Value::nothing("requires a living main sequence secondary no heavier than the primary");
    if (a("eccentricity") != 0 || a("inclination") != 0 || a("orbit") < clearance(a) || a("orbit") > 5000)
        return Value::nothing("requires a separated circular coplanar binary within 5000 au");
    if (std::abs(a("period") / physics::periodOf(a("orbit"), a("mass") + a.up("mass")) - 1) > 1e-5)
        return Value::nothing("binary period does not fit the separation and stellar masses");
    return "yes";
}

inline void install(Module& module) {
    using R = graph::Requirement;
    module.extend("bodies.stellar.companion", {
        {R::Property,"star","mass","earth"}, {R::Property,"star","age","Gyr"},
        {R::Property,"star","life","Gyr"}, {R::Property,"star","metals","dex"},
        {R::Property,"star","luminosity","sun"}, {R::Property,"star","radius","earth"},
        {R::Property,"star","temperature","K"}, {R::Property,"star","candidates"},
        {R::Property,"star","belt-places"}, {R::Edge,"star","planet"}, {R::Edge,"star","belt"},
        {R::Property,"planet","room"}, {R::Property,"planet","orbit","au"},
        {R::Property,"planet","eccentricity"}, {R::Property,"belt","room"}, {R::Property,"belt","outer","km"}
    }, [](Module& m) {
        for (auto& kind : m.kinds) if (kind.bit == Star)
            kind.growths.push_back({Star,"companion-candidates","s"});

        // The secondary shares the stellar physics, but hosts no disk of its own.
        for (auto& r : m.rules) if (r.kinds == Star) {
            if (r.name == "mass") {
                r.from += ". Companion mass uniform between max(0.08 Suns, 0.25 primary masses) and the primary mass";
                r.work = [primary=r.work](Ask& a) -> Value {
                    if (!a.self().parent) return primary(a);
                    const double high = a.up("mass"), low = std::max(.08 * physics::sunMass, .25 * high);
                    return low + (high-low) * a.dice();
                };
            } else if (r.name == "age" || r.name == "metals") {
                r.from += ". A companion inherits this from the primary";
                r.work = [primary=r.work, key=r.name](Ask& a) -> Value {
                    return a.self().parent ? Value(a.up(key.c_str())) : primary(a);
                };
            } else if (r.name == "belt-places" || r.name == "candidates") {
                r.work = [primary=r.work](Ask& a) -> Value { return a.self().parent ? Value(0.) : primary(a); };
            } else if (r.name == "disk" || r.name == "solids" || r.name == "gas" ||
                       r.name == "inner-edge" || r.name == "outer-edge") {
                r.shown = [](Graph&, Entry& e) { return !e.parent; };
                r.work = [primary=r.work](Ask& a) {
                    return a.self().parent ? Value::nothing("no secondary disk modeled") : primary(a);
                };
            }
        }

        m.ranges["companion-candidates"] = {0,1};
        m.ranges["binary-phase"] = {0,360};
        m.rules.push_back({"companion-candidates","",Star,
            "Optional wide binary profile. Independent 1 in 4 trial per primary, a design choice",
            [](Ask& a) { return double(!a.self().parent && a.wants("companions") && a.dice() < .25); },
            [](Graph& g, Entry& e) { return !e.parent && (g.parts.count("companions") || e.stated.count("companion-candidates")); }});
        m.rules.push_back({"companions","",Star,"Number of accepted stellar companions",
            [](Ask& a) { return double(a.count(Star)); }, [](Graph&, Entry& e) { return !e.parent; }, "companions"});

        const auto secondary = [&](const char* key, const char* unit, const char* source, auto work) {
            m.rules.push_back({key,unit,Star,source,[work](Ask& a) -> Value {
                if (!a.self().parent) return Value::nothing("the primary defines the origin");
                return work(a);
            }, [](Graph&, Entry& e) { return bool(e.parent); }});
        };
        secondary("room","","Wide binary validity limits",room);
        secondary("orbit","au","Relative circular separation, 1–2 times the minimum clearance over the primary system",
                  [](Ask& a) { return clearance(a) * (1 + a.dice()); });
        secondary("eccentricity","","Circular relative orbit",[](Ask&) { return 0.; });
        secondary("inclination","degree","In the system reference plane",[](Ask&) { return 0.; });
        secondary("period","day","Kepler period of the relative orbit using both stellar masses",
                  [](Ask& a) { return physics::periodOf(a("orbit"), a("mass") + a.up("mass")); });
        secondary("binary-phase","degree","Uniform phase from +X towards -Z at epoch zero",
                  [](Ask& a) { return 360*a.dice(); });
        secondary("to-nearest","","Circular orbit reference direction at zero phase",
                  [](Ask&) { return std::vector<double>{1,0,0}; });
        secondary("ahead","","Circular orbit tangent at zero phase",
                  [](Ask&) { return std::vector<double>{0,0,-1}; });
        secondary("place","au","Secondary relative to the primary at epoch zero",[](Ask& a) {
            const auto v = places::circular(a("orbit"),a("binary-phase")).body();
            return std::vector<double>(v.begin(), v.end());
        });
        secondary("barycenter","au","Stellar center of mass relative to primary at epoch zero",[](Ask& a) {
            auto v = a.value("place").list;
            for (auto& c : v) c *= a("mass") / (a("mass") + a.up("mass"));
            return v;
        });
    });
}
} // namespace stars::companions
