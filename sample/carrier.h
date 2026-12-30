#pragma once
#include "column.h"
#include "../system/molecular.h"

namespace frames {
// An explicit parcel can use a different gas. Only the initial ground
// reference has a validated dry mixture, independent of climate adjustments.
inline void registerCarrier(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status, graph::Origin;
    constexpr auto hosts = stars::Planet | stars::Moon;
    const auto* pressure = providers.find("bodies.column-pressure");
    if (!pressure || pressure->unit != "Pa" || (pressure->kinds & hosts) != hosts)
        throw std::invalid_argument("Dry carrier requires reference pressure in Pa on planets and moons");
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.insert(needs.end(), {{R::Property,kind,"level-molar-mass","g/mol"},
            {R::Property,kind,"level-dry-exponent",""},
            {R::Property,kind,"level-pressure","Pa"}, {R::Property,kind,"level-radius","m"},
            {R::Property,kind,"gas-column","molecule/m2"}, {R::Property,kind,"air-weight","g/mol"}});
        for (const auto* gas : stars::molecular::species)
            needs.push_back({R::Property,kind,gas,""});
    }
    module.extend("bodies.atmosphere.carrier",needs,[](auto&){});
    providers.add({"bodies.column-molar-mass","g/mol",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& p = s.inspect(e.id,"bodies.column-pressure");
        if (!p.value.is()) return p;
        if (!column::positive(p.value))
            return Observation::absent(Status::Unsupported,"Invalid pressure for dry gas");
        const auto& stated = s.graph.get(e,"level-molar-mass");
        if (stated.origin != Origin::Follows || stated.is()) {
            if (stated.origin != Origin::Stated || !column::positive(stated))
                return Observation::absent(Status::Unsupported,"Invalid stated level-molar-mass");
            Observation out = stated;
            out.validity = "Supplied dry gas at this pressure reference only.";
            return out;
        }
        if (s.graph.get(e,"level-pressure").is() || s.graph.get(e,"level-radius").is())
            return graph::Value::nothing("Need level-molar-mass at the supplied pressure level");
        // gas-column checks retention, pressure, gravity, species fractions
        // and their weighted mean. A caller-supplied count bypasses that rule.
        const auto& count = s.graph.get(e,"gas-column");
        const auto& mass = s.graph.get(e,"air-weight");
        if (count.origin != Origin::Follows || !column::positive(count) || !column::positive(mass))
            return graph::Value::nothing("Need a validated initial dry mixture or stated level-molar-mass");
        Observation out = mass.number;
        out.validity = "Initial dry mixture at the ground reference. Climate adjustments excluded.";
        return out;
    },false,false,"1","Dry carrier molar mass at the column reference"});
    providers.add({"bodies.column-dry-exponent","",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& p = s.inspect(e.id,"bodies.column-pressure");
        if (!p.value.is()) return p;
        if (!column::positive(p.value))
            return Observation::absent(Status::Unsupported,"Invalid pressure for dry gas");
        const auto& stated = s.graph.get(e,"level-dry-exponent");
        if (stated.origin != Origin::Follows || stated.is()) {
            if (stated.origin != Origin::Stated || !column::positive(stated) || stated.number >= 1)
                return Observation::absent(Status::Unsupported,"Invalid stated level-dry-exponent");
            Observation out = stated;
            out.validity = "Supplied dry exponent at this pressure reference only.";
            return out;
        }
        // Only the derived mass certifies the initial mixture and reference.
        // Even an equal stated mass can describe a different gas.
        const auto& mass = s.inspect(e.id,"bodies.column-molar-mass");
        if (mass.status == Status::Unsupported) return mass;
        if (!mass.value.is() || mass.value.origin != Origin::Follows)
            return graph::Value::nothing("Need the initial dry mixture or stated level-dry-exponent");

        // Molar Cp in J/(mol K) near 250 K. Convert the climate model's
        // N2 and CO2 values from J/(kg K). For methane use the midpoint
        // of the NIST Chemistry WebBook values at 200 and 298.15 K.
        using stars::molecular::species, stars::molecular::masses;
        constexpr std::array cp{masses[0]*.001*1040, masses[1]*.001*790, 34.6};
        static_assert(cp.size() == species.size());
        constexpr double R = 8.31446261815324;
        double total = 0, heat = 0;
        for (size_t i = 0; i < species.size(); ++i) {
            const double x = s.graph.get(e,species[i]).number;
            total += x;
            heat += x*cp[i];
        }
        // Normalize the rounded catalogue fractions within gas-column's tolerance.
        Observation out = R*total/heat;
        out.validity = "Initial dry mixture at the ground reference. Ideal gas with fixed molar "
                       "heat capacities near 250 K. Climate adjustments excluded.";
        return out;
    },false,false,"1","Dry gas constant divided by constant-pressure heat capacity at the column reference"});
}
} // namespace frames
