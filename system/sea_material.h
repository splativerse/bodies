#pragma once
// Reference properties for the surface of a sea. A potential condensate,
// a buried reservoir and a sea with positive coverage are different facts.
#include "graph.h"
#include "physics.h"
#include <optional>

namespace stars::material {
using graph::Ask, graph::Value;

inline Value coverage(const Value& ground, const Value& sea) {
    if (ground.text == "no") return Value::nothing("no ground");
    if (ground.text != "yes") return Value::nothing("ground unknown");
    if (!sea.is()) return Value::nothing("sea coverage unknown: " + sea.none);
    if (sea.isText || !sea.list.empty() || !(sea.number >= 0 && sea.number <= 1))
        return Value::nothing("invalid sea coverage");
    return sea.number;
}

inline Value phase(Ask& a) {
    const auto fraction = coverage(a.value("ground"), a.value("sea"));
    if (!fraction.is()) return fraction;
    if (fraction.number == 0) return Value::nothing("no sea");
    if (a.value("sea-of").text != "water") return Value::nothing("no phase model for this condensate");
    const auto water = a.value("water");
    if (water.text == "frozen" || water.text == "may be liquid") {
        a.note(true, "Whole-body water estimate. Local phase and seasonal variation are unresolved.");
        return Value(water.text == "frozen" ? "solid" : "liquid");
    }
    return Value::nothing(water.text == "boils away" ? "water boils away" : "unknown water phase");
}

struct Reference {
    const char* name;
    const char* unit;
    const char* source;
    double water;
    std::optional<double> ice;
};

// OpenStax University Physics vol. 1 table 14.2, vol. 3 table 1.1 and
// IAPWS G14-19 table 2 (ordinary water column). See README for conditions.
inline constexpr Reference density{"sea-density", "kg/m3", "Reference mass density (OpenStax University Physics 1, table 14.2)", 998.2, physics::iceDensity};
inline constexpr Reference references[] = {
    density,
    {"sea-index", "", "Refractive index at 589 nm (OpenStax University Physics 3, table 1.1)", 1.333, 1.309},
    {"sea-tension", "N/m", "Liquid surface tension against vapor (IAPWS G14-19, table 2)", .0727361, std::nullopt}
};

// Even a stated phase does not establish a sea. Check the underlying
// inventory before consulting either side of the reference table.
inline Value referenceSea(Ask& a) {
    const auto fraction = coverage(a.value("ground"), a.value("sea"));
    if (!fraction.is()) return fraction;
    if (fraction.number == 0) return Value::nothing("no sea");
    if (a.value("sea-of").text != "water") return Value::nothing("no reference for this condensate");
    return fraction;
}

inline Value solidDensity(Ask& a) {
    const auto sea = referenceSea(a);
    if (!sea.is()) return sea;
    a.note(true, "Reference ice at 0 °C. This does not establish ice presence or formation.");
    return *density.ice;
}

inline Value coefficient(Ask& a, Reference ref) {
    const auto state = a.value("sea-phase");
    if (!state.is()) return Value::nothing(state.none);
    const auto sea = referenceSea(a);
    if (!sea.is()) return sea;
    if (state.text == "solid") {
        if (!ref.ice) return Value::nothing("liquid surface tension does not apply to ice");
        a.note(true, "Reference ice at 0 °C. Local conditions are unresolved.");
        return *ref.ice;
    }
    if (state.text != "liquid") return Value::nothing("unsupported sea phase");
    a.note(true, "Reference pure water at 20 °C. Local conditions and salinity are unresolved.");
    return ref.water;
}

// An optical preview assumption. The graph can substitute a stated slope
// without changing either the phase or the refractive index.
inline Value rmsSlope(Ask& a) {
    const auto fraction = coverage(a.value("ground"), a.value("sea"));
    if (!fraction.is()) return fraction;
    if (fraction.number == 0) return Value::nothing("no sea");
    if (fraction.number != 1) return Value::nothing("solid slope unresolved for a partial sea");
    const auto state = a.value("sea-phase");
    if (!state.is()) return Value::nothing(state.none);
    if (state.text != "solid") return Value::nothing("solid slope requires a solid sea");
    a.note(true, "Preview assumption of isotropic RMS slope per axis. No measured local roughness.");
    return .015;
}

inline void install(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto kind : {"planet", "moon"})
        for (const auto key : {"ground", "sea", "sea-of", "water"})
            needs.push_back({R::Property, kind, key});
    module.extend("bodies.surface.material", needs, [](graph::Module& m) {
        graph::Kinds bodies = 0;
        for (const auto& kind : m.kinds)
            if (kind.name == "planet" || kind.name == "moon") bodies |= kind.bit;
        m.rules.push_back({"sea-phase", "", bodies,
            "Whole-body sea reference phase from coverage, condensate and possible surface water", phase});
        m.rules.push_back({"sea-rms-slope", "", bodies,
            "Assumed dimensionless RMS slope per axis for a continuous solid sea", rmsSlope});
        m.ranges["sea-rms-slope"] = {0, HUGE_VAL};
        for (const auto ref : references) {
            m.rules.push_back({ref.name, ref.unit, bodies, ref.source,
                               [ref](Ask& a) { return coefficient(a, ref); }});
            m.ranges[ref.name] = {0, HUGE_VAL, true};
        }
        m.rules.push_back({"sea-solid-density", density.unit, bodies,
            std::string("Companion solid phase. ") + density.source, solidDensity});
        m.ranges["sea-solid-density"] = {0, HUGE_VAL, true};
    });
}
} // namespace stars::material
