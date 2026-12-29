#pragma once
#include "column.h"
#include "season.h"

namespace frames {
struct EpochIce {
    int latitudeDeg, step;
    double yearFraction, yearSeconds, solarDeclinationDeg;
    double pressurePa;
    weather::Parcel parcel;
    // Keep the spring-aligned starts for consumers that need a stable
    // scale across the orbital year, including when queried out of order.
    climate::ParcelSeason season;
};

inline graph::Observation iceAtLatitude(graph::Sample& s, graph::Entry& e, int latitude) {
    using graph::Observation, graph::Status;
    const auto& ground = s.graph.get(e,"ground").text;
    const auto& air = s.graph.get(e,"air").text;
    if (ground == "no" || air == "lost" || air == "frozen")
        return Observation::absent(Status::Inapplicable,"No seasonal land column with retained air");
    const auto& period = s.graph.get(e,"period");
    const auto& tilt = s.graph.get(e,"tilt");
    const auto& eccentricity = s.graph.get(e,"eccentricity");
    if (!column::positive(period) || !std::isfinite(period.number*86400) ||
        !column::scalar(tilt) || !column::scalar(eccentricity))
        return Observation::absent(Status::Unknown,"Need a year, tilt and eccentricity");
    if (eccentricity.number < 0 || eccentricity.number > climate::maxSeasonalEccentricity || tilt.number < 0 || tilt.number > 180)
        return Observation::absent(Status::Unsupported,"Outside the seasonal orbit model");

    const auto path = planetaryOrbit(s.graph,e,s.point.seconds);
    const auto pole = places::axisOf(path,tilt.number*places::pi/180);
    const double declination = std::asin(std::clamp(-places::dot(pole,places::unit(path.body())),-1.,1.));
    // The pole leans toward true anomaly axis. The primary crosses the
    // equator northward a quarter turn later. With no tilt use periapsis.
    const double spring = tilt.number == 0 || tilt.number == 180 ? 0 :
                          std::remainder(path.axis+places::pi/2,climate::tau);
    const double mean = path.place-path.eccentricity*std::sin(path.place);
    double phase = (mean-climate::meanAnomaly(spring,path.eccentricity))/climate::tau;
    phase -= std::floor(phase);
    constexpr int count = climate::ParcelYear{}.size();
    if (phase >= 1) phase = 0;
    const int step = int(count*phase);
    std::string reason;
    const auto year = climate::parcelSeason(s.graph,e,latitude,reason,spring);
    if (!year) return Observation::absent(Status::Unknown,reason);
    const auto parcel = weather::seasonalIce(*year,step,reason);
    if (!parcel) return Observation::absent(Status::Unsupported,
        "Step " + std::to_string(step+1) + "/" + std::to_string(count) + " unavailable. " + reason);
    Observation out = parcel->iceKgM2;
    out.value.whole = std::make_shared<EpochIce>(EpochIce{
        latitude, step, phase, period.number*86400, declination*180/places::pi,
        year->pressurePa, *parcel, *year});
    out.resolutionM = year->resolutionM;
    out.validity = "Primary orbit only. Equal time steps from northern spring or periapsis for zero tilt. "
                   "End-of-step sea-level land conditions with fixed climate composition, model humidity "
                   "and full retention. No particle count, opacity or local weather inferred.";
    return out;
}

inline graph::Observation epochIce(graph::Sample& s, graph::Entry& e) {
    const auto direction = radialSite(s,e);
    if (!direction.value.is()) return direction;
    return iceAtLatitude(s,e,climateLatitude(direction.value.list.front()));
}

// The source of a zonal sheet belongs to the host, independently of the
// observer's current probe. Never move the band with the camera.
inline graph::Observation bandIce(graph::Sample& s, graph::Entry& e) {
    using graph::Observation, graph::Status;
    const auto& latitude = s.graph.get(e,"level-ice-latitude");
    if (!column::scalar(latitude) || latitude.origin != graph::Origin::Stated)
        return Observation::absent(Status::Unknown,"Need stated level-ice-latitude");
    if (std::abs(latitude.number) > 90 || std::fmod(latitude.number,10) != 0)
        return Observation::absent(Status::Unsupported,"Choose a 10 degree climate grid latitude");
    for (const auto name : {"level-radius","level-pressure","level-temperature-min","level-temperature-max",
                            "level-water-fraction-min","level-water-fraction-max","level-dry-exponent","level-molar-mass"})
        if (e.stated.contains(name) || e.given.contains(name))
            return Observation::absent(Status::Unsupported,"Cannot combine a seasonal band with a supplied parcel");
    const auto here = radialSite(s,e);
    if (here.value.is() && climateLatitude(here.value.list.front()) == latitude.number)
        return s.inspect(e.id,"bodies.column-epoch-ice");
    return iceAtLatitude(s,e,int(latitude.number));
}

inline void registerEpochIce(graph::Module& module, graph::Providers& providers) {
    using R = graph::Requirement;
    auto needs = parcelRequirements("planet");
    for (auto [key,unit] : {std::pair{"orbit","au"},{"inclination","degree"},{"tilt","degree"},
                            {"eccentricity",""},{"period","day"},{"light","earth"}})
        needs.push_back({R::Property,"planet",key,unit});
    needs.push_back({R::Edge,"star","planet"});
    module.extend("bodies.atmosphere.epoch-ice",needs,[](auto&){});
    providers.add({"bodies.column-epoch-ice","kg/m2",stars::Planet,epochIce,false,false,"1",
                   "Retained ice on a half-pressure lift during the current orbital season"});
    needs.push_back({R::Property,"planet","level-ice-latitude","degree"});
    module.extend("bodies.atmosphere.band-ice",needs,[](auto&){});
    providers.add({"bodies.column-band-ice","kg/m2",stars::Planet,bandIce,false,false,"1",
                   "Retained ice at the selected climate latitude for a zonal layer"});
}
} // namespace frames
