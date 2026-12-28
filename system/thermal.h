#pragma once
// An exposed surface in vacuum. The graph supplies emitted power separately
// from reflected light. The caller supplies the direction of illumination.
#include "graph.h"
#include "physics.h"
#include <cmath>

namespace stars::thermal {
using graph::Ask, graph::Value;
using physics::stefanBoltzmann;

inline double power(double kelvin) { return stefanBoltzmann * std::pow(kelvin, 4); }
inline double temperature(double flux) { return std::pow(flux / stefanBoltzmann, .25); }

// Planck's law, per nanometre. The negative exponential also works far
// into the visible tail of an extremely cold spectrum.
inline double radiance(double kelvin, double nm) {
    if (kelvin == 0) return 0;
    constexpr double h = 6.62607015e-34, c = 299792458., k = 1.380649e-23;
    const double wavelength = nm * 1e-9, x = h * c / (wavelength * k * kelvin);
    return 2 * h * c * c * 1e-9 / std::pow(wavelength, 5) * std::exp(-x) / -std::expm1(-x);
}

inline bool scalar(const Value& v) {
    return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number) && v.number >= 0;
}

// These are derived outputs of a single model. Independent inputs such
// as surface-temperature or heat-below may themselves be stated.
inline bool validTerms(const std::string& model, double base, double direct) {
    return std::isfinite(base) && base >= 0 && std::isfinite(direct) && direct >= 0 &&
           (model == "vacuum-equilibrium" || (model == "uniform-temperature" && direct == 0));
}

inline bool resolved(const Value& model, const Value& base, const Value& direct) {
    using graph::Origin;
    return model.origin == Origin::Follows && base.origin == Origin::Follows && direct.origin == Origin::Follows &&
           model.is() && model.isText && scalar(base) && scalar(direct) &&
           validTerms(model.text,base.number,direct.number);
}

inline Value model(Ask& a) {
    if (a.value("ground").text != "yes") return Value::nothing("requires exposed ground");
    if (a.value("air").text != "lost") return Value::nothing("requires an airless surface");
    const auto& pressure = a.value("pressure");
    if (pressure.is() && (!scalar(pressure) || pressure.number != 0))
        return Value::nothing("pressure contradicts a vacuum");
    const auto& sea = a.value("sea");
    if (!scalar(sea)) return Value::nothing("sea coverage unknown");
    if (sea.number != 0) return Value::nothing("requires dry ground");
    const auto& temperature = a.value("surface-temperature");
    if (temperature.is()) {
        if (!scalar(temperature)) return Value::nothing("invalid surface temperature");
        a.note(true, "Uniform stated temperature. Unit emissivity.");
        return "uniform-temperature";
    }
    if (!scalar(a.value("balance"))) return Value::nothing("equilibrium temperature unavailable");
    const auto& heat = a.value("heat-below");
    if (!scalar(heat)) return Value::nothing("internal heat flux unavailable");
    a.note(true, "Annual mean illumination. Unit emissivity, no thermal inertia or heat redistribution.");
    return "vacuum-equilibrium";
}

inline Value flux(Ask& a, bool direct) {
    const auto& source = a.value("thermal-model");
    if (!source.is()) return Value::nothing(source.none);
    // A caller can state any row. A stated model label alone supplies no inputs.
    if (source.origin != graph::Origin::Follows) return Value::nothing("requires a resolved thermal model");
    if (source.text == "uniform-temperature" || direct) {
        // The projected disk has a quarter of the area of the sphere.
        const double value = source.text == "uniform-temperature" ? (direct ? 0. : power(a("surface-temperature")))
                                                                  : 4 * power(a("balance"));
        return std::isfinite(value) ? Value(value) : Value::nothing("thermal power outside numeric range");
    }
    const auto& heat = a.value("heat-below");
    a.note(!heat.note.empty(), heat.note);
    return heat;
}

inline void install(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto kind : {"planet", "moon"}) {
        for (const auto name : {"ground", "air", "sea"}) needs.push_back({R::Property, kind, name});
        needs.insert(needs.end(), {{R::Property, kind, "pressure", "bar"},
                                   {R::Property, kind, "balance", "K"},
                                   {R::Property, kind, "heat-below", "W/m2"}});
    }
    module.extend("bodies.surface.thermal", needs, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& kind : m.kinds)
            if (kind.name == "planet" || kind.name == "moon") worlds |= kind.bit;
        m.rules.push_back({"surface-temperature", "K", worlds, "Independent uniform ground temperature if supplied",
            [](Ask&) { return Value::nothing("surface temperature unknown"); }});
        m.rules.push_back({"thermal-model", "", worlds, "Dry vacuum blackbody reference model", model});
        m.rules.push_back({"thermal-base", "W/m2", worlds, "Uniform emitted flux from a stated temperature or internal heating",
            [](Ask& a) { return flux(a, false); }});
        m.rules.push_back({"thermal-solar", "W/m2", worlds, "Additional emitted flux at normal incidence, four times the global absorbed mean in equilibrium",
            [](Ask& a) { return flux(a, true); }});
        m.rules.push_back({"thermal-peak", "K", worlds, "Blackbody reference temperature at normal incidence",
            [](Ask& a) -> Value {
                const auto& base = a.value("thermal-base");
                if (!base.is()) return Value::nothing(base.none);
                const auto& direct = a.value("thermal-solar");
                if (!direct.is()) return Value::nothing(direct.none);
                if (!resolved(a.value("thermal-model"),base,direct))
                    return Value::nothing("requires a derived thermal model and fluxes");
                const double peak = temperature(base.number + direct.number);
                return std::isfinite(peak) ? Value(peak) : Value::nothing("temperature outside numeric range");
            }});
        m.rules.push_back({"thermal-spectrum", "W/m2/sr/nm", worlds,
            "Planck spectral radiance at 640, 550 and 440 nm at normal incidence, emission alone",
            [](Ask& a) -> Value {
                const auto& peak = a.value("thermal-peak");
                if (!peak.is()) return Value::nothing(peak.none);
                if (!scalar(peak)) return Value::nothing("invalid peak temperature");
                return std::vector<double>{radiance(peak.number, 640), radiance(peak.number, 550), radiance(peak.number, 440)};
            }});
        for (const auto name : {"surface-temperature", "thermal-base", "thermal-solar", "thermal-peak"})
            m.ranges[name] = {0, HUGE_VAL};
    });
}
} // namespace stars::thermal
