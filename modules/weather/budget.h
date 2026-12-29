#pragma once
#include "season.h"
#include <numbers>

namespace weather {
// Each latitude represents half the distance to its neighbours, clipped
// at the pole. Missing columns contribute neither area nor mass.
inline double zoneFraction(int latitudeDeg) {
    const auto sine = [](int degrees) {
        return std::sin(std::clamp(degrees,-90,90)*(std::numbers::pi/180));
    };
    return (sine(latitudeDeg+5)-sine(latitudeDeg-5))/2;
}

struct IceBudget {
    int available = 0;
    double areaFraction = 0;
    double meanKgM2 = 0;
    double centroidM = 0;
    double slabM = 0;
};

inline IceBudget budget(const IceZones& zones) {
    IceBudget out;
    double mass = 0;
    for (const auto& zone : zones) {
        if (!zone.parcel) continue;
        const double area = zoneFraction(zone.latitudeDeg);
        const double weight = area*zone.parcel->iceKgM2;
        ++out.available;
        out.areaFraction += area;
        mass += weight;
        out.centroidM += weight*zone.parcel->centroidM;
    }
    out.areaFraction = std::min(out.areaFraction,1.);
    if (mass == 0) return out;
    out.meanKgM2 = mass/out.areaFraction;
    out.centroidM /= mass;

    // Ray has one radial slab for this layer. Match the first two moments
    // of the local uniform slabs, including the separation of their centres.
    double width2 = 0;
    for (const auto& zone : zones) {
        if (!zone.parcel) continue;
        const auto& local = *zone.parcel;
        const double offset = local.centroidM-out.centroidM;
        width2 += zoneFraction(zone.latitudeDeg)*local.iceKgM2*(local.slabM*local.slabM + 12*offset*offset);
    }
    out.slabM = std::sqrt(width2/mass);
    return out;
}
} // namespace weather
