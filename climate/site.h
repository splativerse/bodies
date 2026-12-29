// Seasonal evidence for an already identified land site. Link against stars.
#pragma once
#include "climate.h"
#include "sample.h"
#include <optional>

namespace climate {

struct Season {
    // Means over the twelfths of the year that admit liquid water. Radiation
    // is incident on horizontal land at sea level, including night. Potential
    // precipitation is per 86400 s, before runoff or evapotranspiration.
    graph::Observation temperatureK, lightWm2, liquidFraction, precipitationKgM2Day;
};

// Latitude in degrees north, ground height above sea level in metres.
// The caller supplies land coverage independently of this zonal model.
Season landSeason(graph::Graph&, graph::Entry& host, double latitudeDeg, double groundM);

// One orbital solve supplies all native latitude samples, south to north.
using ParcelGrid = std::array<ParcelSeason, Climate::places>;
std::optional<ParcelGrid> parcelGrid(graph::Graph&, graph::Entry& host, std::string& reason,
                                     std::optional<double> springRad = {});

// At higher eccentricity 24 equal time steps can miss the periapsis peak.
inline constexpr double maxSeasonalEccentricity = .6;

// Hypothetical low land at a native 10 degree latitude. No local land
// coverage or instantaneous weather is implied.
// Supply spring's true anomaly in radians to replay the energy balance
// with the sky's orbital orientation at fixed settled composition.
std::optional<ParcelSeason> parcelSeason(graph::Graph&, graph::Entry& host, double latitudeDeg, std::string& reason,
                                         std::optional<double> springRad = {});

} // namespace climate
