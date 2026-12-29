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
};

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
    for (const double h : neighboursM) {
        const double rise = std::max(h,seaM)-std::max(centreM,seaM);
        if (!std::isfinite(h) || !std::isfinite(rise))
            throw std::invalid_argument("Invalid neighbouring elevation");
        out.wetSamples += h <= seaM;
        const double transfer = std::min(s.looseDepthM/4, mobility*std::abs(rise));
        if (rise > 0) out.incomingM += transfer;
        else out.outgoingM += transfer;
    }
    out.depthM = (wet ? 0. : s.looseDepthM) - out.outgoingM + out.incomingM;
    return out;
}
} // namespace regolith
