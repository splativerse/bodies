#pragma once
// The initial dry mixture, before any optional climate adjustment.
#include "graph.h"
#include <array>
#include <cmath>

namespace stars::molecular {
using graph::Ask, graph::Value;

// Rayleigh cross sections per molecule at 640, 550, 440 nm in 10^-31 m2.
// See atmosphere.md for dispersion, King factors and reference densities.
constexpr std::array<const char*,3> species{"nitrogen","carbon-dioxide","methane"};
constexpr double masses[]{28.01,44.01,16.04}; // g/mol
constexpr double sigma[][3]{{2.50339,4.63457,11.5557}, {6.24747,11.6145,29.1972}, {5.33611,9.91943,24.9567}};
constexpr std::array<const char*,3> absorption{"gas-absorb-640","gas-absorb-550","gas-absorb-440"};

inline bool scalar(const Value& v) {
    return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number) && v.number >= 0;
}

inline Value column(Ask& a) {
    if (a.value("ground").text != "yes") return Value::nothing("requires a reference ground");
    if (a.value("air").text != "can stay") return Value::nothing("requires retained gas");
    const auto& pressure = a.value("pressure");
    const auto& gravity = a.value("gravity");
    if (!scalar(pressure) || !pressure.number) return Value::nothing("requires positive surface pressure");
    if (!scalar(gravity) || !gravity.number) return Value::nothing("requires positive gravity");
    double total = 0, weight = 0;
    for (size_t i = 0; i < species.size(); ++i) {
        const auto& fraction = a.value(species[i]);
        if (!scalar(fraction) || fraction.number > 1) return Value::nothing("incomplete or invalid gas composition");
        total += fraction.number;
        weight += fraction.number * masses[i];
    }
    const auto& molar = a.value("air-weight");
    if (!scalar(molar) || !molar.number) return Value::nothing("requires a molar mass");
    // Resolved rows carry six significant digits.
    if (std::abs(total-1.) > 2e-6 || std::abs(weight/molar.number-1.) > 1e-5)
        return Value::nothing("inconsistent mole fractions or molar mass");
    const auto count = pressure.number * 1e5 * 6.02214076e23 / (gravity.number * molar.number * .001);
    if (!(std::isfinite(count) && count > 0)) return Value::nothing("molecular column outside numeric range");
    a.note(true, "Initial dry mixture under constant gravity. Climate adjustments excluded.");
    return count;
}

inline Value scatter(Ask& a) {
    const auto& count = a.value("gas-column");
    if (!count.is()) return Value::nothing(count.none);
    if (!scalar(count) || count.origin != graph::Origin::Follows)
        return Value::nothing("requires a resolved molecular column");
    std::vector<double> depths(3);
    for (size_t i = 0; i < species.size(); ++i)
        for (size_t k = 0; k < depths.size(); ++k)
            depths[k] += count.number * 1e-31 * a(species[i]) * sigma[i][k];
    a.note(true, "Dilute gas estimate. Nitrogen represents the residual gas. No aerosols or dense gas corrections.");
    return depths;
}

inline Value absorb(Ask& a) {
    std::vector<double> depths;
    for (const auto key : absorption) {
        const auto& v = a.value(key);
        if (scalar(v)) depths.push_back(v.number);
        else if (a.stated(key)) return Value::nothing("invalid stated absorption");
    }
    if (depths.empty()) return Value::nothing("no absorption model supplied");
    if (depths.size() != 3) return Value::nothing("incomplete absorption spectrum");
    return depths;
}

inline void install(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (auto kind : {"planet","moon"}) {
        for (auto key : species) needs.push_back({R::Property,kind,key});
        needs.insert(needs.end(), {{R::Property,kind,"ground"}, {R::Property,kind,"air"},
            {R::Property,kind,"pressure","bar"}, {R::Property,kind,"gravity","m/s2"},
            {R::Property,kind,"air-weight","g/mol"}, {R::Property,kind,"air-height","km"}});
    }
    module.extend("bodies.atmosphere.molecular", needs, [](graph::Module& m) {
        graph::Kinds worlds = 0;
        for (const auto& k : m.kinds)
            if (k.name == "planet" || k.name == "moon") worlds |= k.bit;
        m.rules.push_back({"gas-column","molecule/m2",worlds,
            "Hydrostatic molecular count per area from initial pressure, mixture and gravity",column});
        m.rules.push_back({"gas-height","m",worlds,"Isothermal scale height at equilibrium temperature",
            [](Ask& a) -> Value {
                const auto& count = a.value("gas-column");
                if (!count.is()) return Value::nothing(count.none);
                const auto& h = a.value("air-height");
                if (!scalar(h) || !h.number) return Value::nothing("requires a positive atmospheric scale height");
                return h.number * 1000;
            }});
        m.rules.push_back({"gas-scatter","",worlds,
            "Vertical Rayleigh optical depths at 640, 550 and 440 nm from the initial gas column (Sneep and Ubachs 2005, He et al. 2021)",scatter});
        for (const auto key : absorption) {
            m.rules.push_back({key,"",worlds,"Stated vertical absorption optical depth at this wavelength in nm",
                [](Ask&) { return Value::nothing("unspecified"); },
                [key](graph::Graph&, graph::Entry& e) { return e.stated.count(key) != 0; }});
            m.ranges[key] = {0,HUGE_VAL};
        }
        m.rules.push_back({"gas-absorb","",worlds,
            "Vertical absorption optical depths at 640, 550 and 440 nm when all three are supplied",absorb});
        for (auto key : {"gas-height","gas-column"}) m.ranges[key] = {0,HUGE_VAL,true};
    });
}
} // namespace stars::molecular
