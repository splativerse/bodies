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

// Hypothetical low land at a native 10 degree latitude. No local land
// coverage or instantaneous weather is implied.
std::optional<ParcelSeason> parcelSeason(graph::Graph&, graph::Entry& host, double latitudeDeg, std::string& reason);

} // namespace climate
