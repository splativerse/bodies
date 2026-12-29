#pragma once
#include <cmath>
#include <numbers>

namespace weather {
struct IceOptics {
    double retainedKgM2, lostKgM2, extinctionM2Kg;
    double radiusM = 0, particlesPerM2 = 0;
    double depth() const { return retainedKgM2 * extinctionM2Kg; }
};

// Equal solid spheres with geometric extinction efficiency 2. The
// visible-band size cut is a study limit. No small-particle extrapolation.
inline IceOptics iceSpheres(double supply, double fraction, double count) {
    constexpr double density = 916.7; // kg/m³
    const double kept = supply*fraction;
    const double radius = std::cbrt((kept/count)*(3/(4*std::numbers::pi*density)));
    return {kept,supply-kept,1.5/(density*radius),radius,count};
}
} // namespace weather
