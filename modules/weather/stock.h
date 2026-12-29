#pragma once
#include "lift.h"
#include <algorithm>

namespace weather {
// Two explicit parcel histories. Only the carrier contributes heat capacity.
// Condensate remains with the gas. There is no inventory coming in from
// above and no loss of particles through the bottom of the pressure layer.
struct Parcel {
    double startK, startMoleFraction;
    double waterKgM2 = 0, iceKgM2 = 0, topK = 0, centroidM = 0;
    double slabM = 0; // Zero when the pressure samples cannot resolve a width.
    struct Level {
        double pressurePa, riseM, temperatureK;
        double iceMassFraction; // Local ice per unit mass of carrier and all water.
        double iceKgM2 = 0; // This node's trapezoidal contribution to the column.
    };
    std::array<Level,std::tuple_size_v<decltype(Profile::levels)>> levels{};
    double dryExponent = 0; // For locating saturation before the first ice sample.
};
using Stock = std::array<Parcel,2>;

// ice and total are moles per mole of dry carrier. Every mole deposited
// heats the gas, reducing the amount that can reach the condensed phase.
inline bool equilibrate(double p, double total, double heat, double& temperature, double& ice) {
    const double base = temperature - heat*ice;
    const auto excess = [&](double solid) {
        const double gas = total-solid;
        return p*(gas/(1+gas)) - pressurePa(base+heat*solid);
    };
    double lo = 0, hi = total;
    if (base < 50 || base > 273.16) return false;
    if (excess(0) <= 0) {
        ice = 0;
    } else {
        // Limit the root search to the domain of the ice reference.
        if (base+heat*hi > 273.16) {
            hi = (273.16-base)/heat;
            if (excess(hi) > 0) return false;
        }
        for (int step = 0; step < 60; ++step) {
            const double mid = (lo+hi)/2;
            if (excess(mid) > 0) lo = mid;
            else hi = mid;
        }
        ice = (lo+hi)/2;
    }
    temperature = base + heat*ice;
    return std::isfinite(temperature) && temperature <= 273.16;
}

inline bool inventory(const Profile& dry, double gravity, double radius, double molarMassG,
                      double k, Parcel& parcel) {
    constexpr double water = 0.01801528, latent = 2.834e6, R = 8.31446261815324;
    const double molarMass = molarMassG/1000;
    const double total = parcel.startMoleFraction/(1-parcel.startMoleFraction);
    const double mass = molarMass + total*water;
    const double heat = latent*water*k/R;
    double ice = 0, height = 0, temperature = parcel.startK;
    const auto& levels = dry.levels;
    auto& nodes = parcel.levels;
    const double load = (levels.front().pressurePa-levels.back().pressurePa)/gravity;
    parcel.waterKgM2 = load*(total*water/mass);
    parcel.dryExponent = k;
    parcel.iceKgM2 = parcel.centroidM = parcel.slabM = 0;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const double p = levels[i].pressurePa;
        const double previousHeight = height;
        if (i) {
            // Expand to the next pressure before adjusting saturation there.
            const double change = k*std::log(p/levels[i-1].pressurePa);
            height += R*temperature/(molarMass*gravity)*(-std::expm1(change)/k);
            if (!std::isfinite(height) || height > radius*0.01) return false;
            temperature *= std::exp(change);
        }
        if (!equilibrate(p,total,heat,temperature,ice)) return false;
        nodes[i] = {p,height,temperature,ice*water/mass};
        if (i) {
            // Trapezoidal quadrature in pressure, using total column mass dp/g.
            const double half = (levels[i-1].pressurePa-p)/(2*gravity);
            const double before = half*nodes[i-1].iceMassFraction, after = half*nodes[i].iceMassFraction;
            parcel.iceKgM2 += before + after;
            parcel.centroidM += before*previousHeight + after*height;
            nodes[i-1].iceKgM2 += before;
            nodes[i].iceKgM2 = after;
        }
    }
    if (!std::isfinite(parcel.waterKgM2) || !std::isfinite(parcel.iceKgM2) ||
        !std::isfinite(parcel.centroidM) || (total > 0 && parcel.waterKgM2 == 0) ||
        parcel.iceKgM2 > parcel.waterKgM2*(1+1e-12)) return false;
    if (parcel.iceKgM2 > 0) {
        parcel.centroidM /= parcel.iceKgM2;
        // Use the same pressure weights about the adjusted centroid. A
        // single occupied node cannot resolve a spread, even with roundoff.
        int occupied = 0;
        double variance = 0;
        for (const auto& node : nodes) {
            if (node.iceKgM2 <= 0) continue;
            ++occupied;
            const double dz = node.riseM - parcel.centroidM;
            variance += (node.iceKgM2/parcel.iceKgM2)*dz*dz;
        }
        // A uniform slab of full width w has variance w²/12. Keep both
        // faces inside the modelled ascent without moving the centroid.
        if (occupied >= 2 && std::isfinite(variance))
            parcel.slabM = std::min({std::sqrt(12*variance),2*parcel.centroidM,2*(height-parcel.centroidM)});
    }
    parcel.iceKgM2 = std::min(parcel.iceKgM2,parcel.waterKgM2);
    parcel.topK = temperature;
    return true;
}
} // namespace weather
