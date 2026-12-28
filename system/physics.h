#pragma once
#include <cmath>

namespace stars::physics {
constexpr double G = 6.6743e-11, earthMass = 5.9722e24, earthRadius = 6.371e6, au = 1.495978707e11;
constexpr double pi = 3.14159265358979323846, day = 86400;
constexpr double sunMass = 332946, solarFlux = 1361.; // Earth masses and W/m² at one au
inline double lightEarth(double solarLuminosities, double distanceAu) {
    return solarLuminosities / (distanceAu * distanceAu);
}
inline double periodOf(double orbit, double masses) {
    return 2 * pi * std::sqrt(std::pow(orbit * au, 3) / (G * masses * earthMass)) / day;
}
constexpr double stefanBoltzmann = 5.670374419e-8; // W/(m2 K4)
constexpr double solidQ = 100, solidK2 = .3; // shared by spin locking and tidal heating
constexpr double iceDensity = 917.; // reference ice Ih at 0 °C, kg/m3
// Shared by the graph and readers of resolved rows predating the ground property.
inline const char* groundFor(double hydrogen) { return hydrogen > 0 ? "no" : "yes"; }
} // namespace stars::physics
