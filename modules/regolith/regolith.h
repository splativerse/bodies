#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace regolith {

// One synchronous gravity-driven exchange on equal-area cells. Fluxes
// use the initial surface only. A receiver cannot spend its new supply.
struct Scenario {
    double looseDepthM;
    double diffusivityTimeM2; // integrated mobility, not a measured duration
};
struct Column {
    double incomingM = 0, outgoingM = 0;
    double depthM = 0;
    int wetSamples = 0;
    bool inundated = false;
    double mobilityBoundM = 0;
};

// Rates are integrated mobility divided by cell area. Between cap crossings
// the net transfer is affine, so |change| peaks at an endpoint. At the
// nominal rate the change is zero. Sum signed changes before taking their
// magnitude and omit the common starting depth to retain small exchanges.
inline double mobilityBound(const std::array<double,4>& rises, long double nominal, long double cap) {
    const auto change = [&](long double rate) {
        long double delta = 0;
        for (const long double rise : rises)
            delta += std::clamp(nominal*rise,-cap,cap) - std::clamp(rate*rise,-cap,cap);
        return std::abs(delta);
    };
    long double bound = change(0);
    for (const double rise : rises) {
        if (rise == 0) continue;
        const long double rate = cap/std::abs(rise);
        if (rate > 0 && rate < nominal) bound = std::max(bound,change(rate));
    }
    return static_cast<double>(bound);
}

inline Column exchange(const Scenario& s, double radiusM, double seaM, double centreM,
                       const std::array<double,4>& neighboursM) {
    const double area = radiusM*radiusM;
    if (!(s.looseDepthM >= 0 && std::isfinite(2*s.looseDepthM) &&
          s.diffusivityTimeM2 >= 0 && std::isfinite(s.diffusivityTimeM2) &&
          radiusM > 0 && area > 0 && std::isfinite(area) && std::isfinite(s.diffusivityTimeM2/area)
          && std::isfinite(seaM) && std::isfinite(centreM)))
        throw std::invalid_argument("Invalid regolith survey or transport assumptions");

    // Share the available thickness among four faces. The same absolute
    // transfer appears on both sides of a shared edge, even at saturation.
    // Water receives material at its level. A deeper bed adds no driving head.
    const double mobility = s.diffusivityTimeM2/area;
    const bool wet = centreM <= seaM;
    Column out;
    out.inundated = wet;
    out.wetSamples = wet;
    std::array<double,4> rises;
    for (std::size_t i = 0; i < neighboursM.size(); ++i) {
        const double h = neighboursM[i];
        const double rise = std::max(h,seaM)-std::max(centreM,seaM);
        if (!std::isfinite(h) || !std::isfinite(rise))
            throw std::invalid_argument("Invalid neighbouring elevation");
        rises[i] = rise;
        out.wetSamples += h <= seaM;
        const double transfer = std::min(s.looseDepthM/4, mobility*std::abs(rise));
        if (rise > 0) out.incomingM += transfer;
        else out.outgoingM += transfer;
    }
    out.depthM = (wet ? 0. : s.looseDepthM) - out.outgoingM + out.incomingM;
    out.mobilityBoundM = mobilityBound(rises,static_cast<long double>(s.diffusivityTimeM2)/area,
                                      s.looseDepthM/4);
    return out;
}
} // namespace regolith
