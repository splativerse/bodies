#pragma once
#include "ice.h"
#include <array>
#include <string>

namespace weather {
using Interval = std::array<double,2>;
struct Level {
    double pressurePa;
    Interval riseM, temperatureK, iceRatio;
};
struct Profile {
    std::array<Level,9> levels;
    std::string state;
};

// A hypothetical dry adiabat. Keep trace water mixed even after crossing
// saturation so the result brackets potential crossings, not cloud mass.
// The return value explains why a profile cannot be used.
inline std::string lift(double pressure, double radius, double gravity,
                        double molarMassG, double k, Interval temperature,
                        Interval water, Profile& out) {
    for (const double value : {pressure, radius, gravity, molarMassG, k})
        if (!(value > 0 && std::isfinite(value)))
            return "Dry lift needs finite positive pressure, radius, gravity, molar mass and exponent";
    if (k >= 1) return "Dry lift requires an exponent below one";
    if (!(water[0] >= 0 && water[0] <= water[1] && water[1] <= 0.01))
        return "Dry lift requires at most 1% water vapour by mole";
    if (!(temperature[1] <= 273.16 && temperature[0] <= temperature[1] &&
          temperature[0]*std::exp2(-k) >= 50))
        return "Entire lift must stay within 50 to 273.16 K for ice Ih";
    constexpr double R = 8.31446261815324; // J/(mol K)
    const double scale = (R*1000/molarMassG)/gravity;
    bool possible = false, above = false;
    for (std::size_t i = 0; i < out.levels.size(); ++i) {
        auto& level = out.levels[i];
        const double log2p = -double(i)/(out.levels.size()-1);
        level.pressurePa = pressure*std::exp2(log2p);
        if (!(level.pressurePa > 0) || (i && level.pressurePa >= out.levels[i-1].pressurePa))
            return "Lift pressure outside numeric range";
        // Integrate hydrostatic balance with T/T0 = (p/p0)^k. Use expm1
        // to retain precision for nearly isothermal profiles.
        const double rise = scale*(-std::expm1(k*log2p*std::log(2.))/k);
        for (int j : {0,1})
            level.temperatureK[j] = temperature[j]*std::exp2(k*log2p);
        for (int j : {0,1}) {
            level.riseM[j] = temperature[j]*rise;
            if (!std::isfinite(level.riseM[j]) || (i && level.riseM[j] <= out.levels[i-1].riseM[j]))
                return "Lift height outside numeric range";
            // The cold end maximises saturation at a given vapour pressure.
            const double equilibrium = pressurePa(level.temperatureK[1-j]);
            const double ratio = water[j]*level.pressurePa/equilibrium;
            if (!std::isfinite(ratio) || (water[j] > 0 && ratio == 0))
                return "Lift ice ratio outside numeric range";
            level.iceRatio[j] = ratio;
        }
        if (level.riseM[1] > radius*0.01)
            return "Lift exceeds 1% of the reference radius for constant gravity";
        possible |= level.iceRatio[1] >= 1;
        above |= level.iceRatio[0] > 1;
    }
    out.state = water[1] == 0 ? "dry" : above ? "above" : possible ? "possible" : "below";
    return {};
}
} // namespace weather
