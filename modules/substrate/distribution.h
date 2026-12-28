#pragma once

#include "../surface/relief.h"

// Static area estimates for solid surfaces. No instance enumeration or state
// from a previous query. A fragment never seeds another layer of fragments.
namespace substrate {
using surface::relief::V;
using surface::relief::operator+;
using surface::relief::operator*;

struct Site {
    V radial, east, north;
    double radiusM;
    uint64_t seed;

    V direction(double xM, double yM) const {
        const V p = radial + east * (xM / radiusM) + north * (yM / radiusM);
        return p * (1. / std::sqrt(surface::relief::dot(p,p)));
    }
};

inline Site site(double latitude, double longitude, double radiusM, uint64_t seed) {
    constexpr double degree = M_PI / 180.;
    // Canonicalize aliases so the disk stencil also agrees across frames.
    if (longitude == 180) longitude = -180;
    const bool pole = std::abs(latitude) == 90;
    const double lat = latitude * degree, lon = pole ? 0. : longitude * degree;
    const double x = std::sin(lon), z = std::cos(lon), y = std::sin(lat);
    const double r = pole ? 0. : std::cos(lat);
    return {{x*r,y,z*r},{z,0,-x},{-x*y,r,-z*y},radiusM,seed};
}

// The centre grade is a property of the broad relief, even for a very
// narrow request. Use a fixed half-degree baseline like the terrain export.
inline double grade(const Site& s, const surface::relief::Shape& shape, double limitM) {
    const double d = s.radiusM * (M_PI / 720.);
    const auto h = [&](double x, double y) { return shape.elevationM(s.direction(x,y),limitM); };
    return std::hypot(h(d,0) - h(-d,0), h(0,d) - h(0,-d)) / (2*d);
}

using Shares = std::array<double,5>; // exposed base, outcrops, blocks, chips, fines

// Illustrative partition of exposed area. Increasing grade leaves less
// loose cover. The ice prior favours larger pieces. The other coefficients
// set the range of the two correlated fields, not measured transport rates.
inline Shares partition(bool ice, double grade, double patch, double fracture) {
    const double loose = (.56 + .30*patch) / (1. + grade);
    const double outcrop = (1.-loose) * (.36 - .20*fracture);
    const double broken = (ice ? .48 : .67) + .26*fracture;
    const double fines = loose * broken * broken;
    return {1.-loose-outcrop, outcrop, loose*(1.-broken), loose*broken-fines, fines};
}

// Each octave tends to its neutral value when unresolved. Sampling a
// larger disk changes the domain of integration independently of the filter.
inline Shares cover(const Site& s, bool ice, double grade, double footprintM, double filterM) {
    const int count = footprintM > 0 ? 32 : 1;
    Shares mean{};
    for (int i = 0; i < count; ++i) {
        const double r = footprintM * std::sqrt((i+.5) / count);
        const double angle = i * M_PI * (3. - std::sqrt(5.));
        const V p = s.direction(r*std::cos(angle), r*std::sin(angle)) * s.radiusM;
        const auto field = [&](double scaleM, uint64_t key) {
            const double width = filterM / scaleM;
            return surface::relief::noise(p * (1./scaleM), s.seed ^ key) / (1.+width*width);
        };
        const auto shares = partition(ice, grade, field(32., 0x5e17), field(2., 0xb10c));
        for (size_t j = 0; j < shares.size(); ++j) mean[j] += shares[j] / count;
    }
    return mean;
}
} // namespace substrate
