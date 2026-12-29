#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <vector>

namespace exposure {

struct Survey {
    double gradeEast, gradeNorth; // Ground rise/run over two grid intervals.
    double radiusM;              // Reach along the reference sphere.
    double skyView;              // Cosine-weighted view from a horizontal receiver.
    std::array<double,72> horizonDeg; // Elevation above horizontal, clockwise from north.
};

inline constexpr double degree = 3.14159265358979323846 / 180;

// Row y, column x is y*n+x. Increasing x points east, increasing y north.
// Elevations and the optional sea level are relative to the reference sphere.
inline Survey analyze(int n, double spacingM, const std::vector<double>& elevationM,
                      std::optional<double> seaLevelM, double referenceRadiusM) {
    if (n < 3 || n%2 == 0 || elevationM.size()/n != std::size_t(n) || elevationM.size()%n)
        throw std::invalid_argument("Exposure requires an odd square grid at least 3 by 3");
    const int mid = n/2;
    Survey out{};
    out.radiusM = mid*spacingM;
    if (!(spacingM > 0 && std::isfinite(out.radiusM) &&
          referenceRadiusM > 0 && std::isfinite(referenceRadiusM) &&
          out.radiusM/referenceRadiusM <= 90*degree))
        throw std::invalid_argument("Exposure requires a positive spacing and radius within a local hemisphere");
    const auto valid = [&](double height) {
        return referenceRadiusM+height > 0 && std::isfinite(referenceRadiusM+height);
    };
    if (!std::all_of(elevationM.begin(),elevationM.end(),valid) || (seaLevelM && !valid(*seaLevelM)))
        throw std::invalid_argument("Exposure requires finite positive surface radii");
    const auto ground = [&](int x, int y) { return elevationM[std::size_t(y)*n+x]; };
    const double centre = ground(mid,mid);
    if (seaLevelM && centre <= *seaLevelM)
        throw std::invalid_argument("Ground exposure requires a centre above sea level");
    out.gradeEast = (ground(mid+1,mid)-ground(mid-1,mid))*.5/spacingM;
    out.gradeNorth = (ground(mid,mid+1)-ground(mid,mid-1))*.5/spacingM;
    if (!std::isfinite(out.gradeEast) || !std::isfinite(out.gradeNorth))
        throw std::invalid_argument("Exposure gradient outside numeric range");

    // Interpolate the exposed surface, including a level sea over submerged nodes.
    const auto surface = [&](int x, int y) {
        const double z = ground(x,y);
        return (seaLevelM ? std::max(z,*seaLevelM) : z) - centre;
    };
    const auto height = [&](double x, double y) {
        x = std::clamp(mid+x,0.,double(n-1));
        y = std::clamp(mid+y,0.,double(n-1));
        const int i = std::min(int(x),n-2), j = std::min(int(y),n-2);
        const double fx = x-i, fy = y-j;
        const auto row = [&](int k) { return (1-fx)*surface(i,k) + fx*surface(i+1,k); };
        return (1-fy)*row(j) + fy*row(j+1);
    };
    for (std::size_t i = 0; i < out.horizonDeg.size(); ++i) {
        const double azimuth = i*(360.*degree/out.horizonDeg.size());
        const double east = std::sin(azimuth), north = std::cos(azimuth);
        double horizon = 0;
        const auto consider = [&](double steps) {
            const double dz = height(steps*east,steps*north);
            if (dz <= 0) return;
            const double angle = steps*spacingM/referenceRadiusM;
            const double r = referenceRadiusM+centre+dz, half = std::sin(angle/2);
            // r*cos(angle) - (referenceRadiusM+centre) without subtracting
            // two nearly equal radii for short baselines on large bodies.
            const double rise = dz - r*(2*half*half);
            horizon = std::max(horizon,std::atan2(rise,r*std::sin(angle)));
        };
        // Visit each crossed grid line and the edge of the inscribed disk.
        for (const double rate : {std::abs(east),std::abs(north)})
            for (int k = 1; k < mid*rate; ++k) consider(k/rate);
        consider(mid);
        out.horizonDeg[i] = horizon/degree;
        const double c = std::cos(horizon);
        out.skyView += c*c;
    }
    out.skyView /= out.horizonDeg.size();
    return out;
}

struct Projection {
    double incidence = 0;
    double elevationDeg = 0;
    std::optional<double> azimuthDeg, horizonDeg;
    const char* visibility = "below-horizontal";
};

// Project a point source onto the local ground normal, with terrain shadow.
// Direction points from the receiver toward the source and need not be unit.
inline Projection project(const Survey& survey, double east, double up, double north) {
    const double length = std::hypot(east,up,north);
    if (!(length > 0 && std::isfinite(length)))
        throw std::invalid_argument("Exposure requires a finite nonzero source direction");
    Projection result;
    const double horizontal = std::hypot(east,north);
    result.elevationDeg = std::atan2(up,horizontal)/degree;
    if (horizontal > 0) {
        const auto& h = survey.horizonDeg;
        double azimuth = std::atan2(east,north);
        if (azimuth < 0) azimuth += 360*degree;
        const double index = azimuth*(h.size()/(360*degree));
        const auto i = std::size_t(index);
        const double f = index-i;
        const double horizon = (1-f)*h[i%h.size()] + f*h[(i+1)%h.size()];
        result.azimuthDeg = std::fmod(azimuth/degree,360.);
        result.horizonDeg = horizon;
    }
    if (up <= 0) return result;
    if (result.horizonDeg && result.elevationDeg <= *result.horizonDeg) {
        result.visibility = "terrain";
        return result;
    }
    const double norm = std::hypot(survey.gradeEast,1.,survey.gradeNorth);
    const double incidence = up/length - survey.gradeEast*(east/length) - survey.gradeNorth*(north/length);
    result.incidence = std::clamp(incidence/norm,0.,1.);
    result.visibility = result.incidence > 0 ? "lit" : "back-facing";
    return result;
}

inline double direct(const Survey& survey, double east, double up, double north) {
    return project(survey,east,up,north).incidence;
}

} // namespace exposure
