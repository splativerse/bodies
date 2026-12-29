#pragma once
#include "frames.h"
#include <cmath>

namespace frames::ice_reference {
// IAPWS R14-08(2011), equation 6. The caller excludes temperatures
// outside 50–273.16 K. This is the pure ice Ih / vapour reference.
inline double pressurePa(double kelvin) {
    const double t = kelvin/273.16;
    const double exponent = -21.2144006 * std::pow(t,0.00333333333)
                           + 27.3203819 * std::pow(t,1.20666667)
                           - 6.10598130 * std::pow(t,1.70333333);
    return 611.657 * std::exp(exponent/t);
}

inline void install(graph::Providers& p) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    p.add({"bodies.column-ice-equilibrium","Pa",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& temperature = s.inspect(e.id,"bodies.column-temperature");
        if (!temperature.value.is()) return temperature;
        const auto& t = temperature.value.list;
        if (t.size() != 2 || t[0] < 50 || t[1] > 273.16)
            return Observation::absent(Status::Unsupported,
                "The full temperature interval must be within 50 to 273.16 K for ice Ih");
        // Sublimation pressure increases throughout the supported interval.
        Observation out = std::vector<double>{pressurePa(t[0]), pressurePa(t[1])};
        out.validity = "Pure ice Ih, IAPWS R14-08(2011) eq. 6. Temperature bounds only, "
                       "excluding fit uncertainty and mixture effects. No ice presence inferred.";
        return out;
    },false,false,"1","Equilibrium vapour pressure above ice Ih at the reference temperature"});
    p.add({"bodies.column-ice-ratio","",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& ice = s.inspect(e.id,"bodies.column-ice-equilibrium");
        if (!ice.value.is()) return ice;
        const auto& water = s.inspect(e.id,"bodies.column-water-pressure");
        if (!water.value.is()) return water;
        const auto& a = water.value.list;
        const auto& b = ice.value.list;
        const double low = a[0]/b[1], high = a[1]/b[0];
        if (!std::isfinite(high) || (a[0] > 0 && low == 0) || (a[1] > 0 && high == 0))
            return Observation::absent(Status::Unsupported,"Ice saturation ratio outside numeric range");
        Observation out = std::vector<double>{low,high};
        out.validity = ice.validity + " Ideal partial pressure. Independent bounds at one level. "
                                     "A ratio above one does not establish cloud or precipitation.";
        return out;
    },false,false,"1","Water vapour partial pressure divided by the ice equilibrium pressure"});
}
} // namespace frames::ice_reference
