#pragma once
#include "stock.h"
#include "../../climate/climate.h"
#include <optional>

namespace weather {
// Trial ascent from the same sea-level parcel as the seasonal land model.
// The nine dry levels are a conservative screen for carrier freeze-out.
// Only the parcel water load bounds the supply. The retained ice is one
// equilibrium scenario, with no information about real particles or wind.
inline std::optional<Parcel> seasonalIce(const climate::ParcelSeason& season, int step, std::string& reason) {
    reason.clear();
    if (step < 0 || step >= int(season.starts.size())) {
        reason = "Outside the seasonal parcel year";
        return std::nullopt;
    }
    const auto& start = season.starts[step];
    if (start.carbonFrost) {
        reason = "Carbon dioxide frost at the parcel source";
        return std::nullopt;
    }
    const double p = season.pressurePa;
    if (!(season.carbonPa >= 0 && season.carbonPa <= p && season.heatJkgK > 0)) {
        reason = "Invalid climate carrier";
        return std::nullopt;
    }
    const double t = start.temperatureK, x = start.waterPa / p;
    const double k = climate::gas / (season.molarMassG * .001 * season.heatJkgK);
    Profile dry;
    reason = lift(p, season.radiusM, season.gravity, season.molarMassG, k, {t,t}, {x,x}, dry);
    if (!reason.empty()) return std::nullopt;
    for (const auto& level : dry.levels) {
        const double ratio = level.pressurePa / p;
        if (season.carbonPa > 0 && level.temperatureK[0] <= climate::dioxide.frost(season.carbonPa * ratio)) {
            reason = "Dry lift reaches carbon dioxide frost";
            return std::nullopt;
        }
        // As in the climate model, represent the residual carrier by nitrogen.
        if (p > season.carbonPa && level.temperatureK[0] <= climate::nitrogen.frost((p - season.carbonPa) * ratio)) {
            reason = "Dry lift reaches nitrogen frost";
            return std::nullopt;
        }
    }
    Parcel parcel{t,x};
    if (!inventory(dry, season.gravity, season.radiusM, season.molarMassG, k, parcel)) {
        reason = "Adjusted ice ascent outside model limits";
        return std::nullopt;
    }
    return parcel;
}

struct IceZone {
    int latitudeDeg;
    std::optional<Parcel> parcel;
    std::string reason;
};
using IceZones = std::array<IceZone,climate::Climate::places>;

inline IceZone liftZone(const climate::ParcelSeason& year, int step) {
    IceZone zone{year.latitudeDeg,{},{}};
    zone.parcel = seasonalIce(year,step,zone.reason);
    if (!zone.parcel)
        zone.reason = "Step " + std::to_string(step+1) + "/" + std::to_string(year.starts.size()) +
                      " unavailable. " + zone.reason;
    return zone;
}

inline IceZones regionalIce(const std::array<climate::ParcelSeason,climate::Climate::places>& years, int step) {
    IceZones zones;
    for (size_t i = 0; i < years.size(); ++i) zones[i] = liftZone(years[i],step);
    return zones;
}
} // namespace weather
