#pragma once
#include "frames.h"
#include "../climate/site.h"
#include "../modules/weather/season.h"

namespace frames {
struct SeasonalIce {
    climate::ParcelSeason season;
    static constexpr size_t steps = std::tuple_size_v<climate::ParcelYear>;
    std::array<std::optional<weather::Parcel>,steps> parcels;
    std::array<std::string,steps> rejected;
};

inline int climateLatitude(double latitude) {
    // Trigonometric round trips can land just below the halfway latitude.
    return int(std::copysign(10*std::floor(std::abs(latitude)/10 + .5 + 1e-14),latitude));
}

inline std::vector<graph::Requirement> parcelRequirements(const char* kind) {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* name : {"ground","air","water","sea","sea-of","settled"})
        needs.push_back({R::Property,kind,name,""});
    needs.push_back({R::Property,kind,"climate-pressure","bar"});
    needs.push_back({R::Property,kind,"climate-carbon-dioxide","bar"});
    needs.push_back({R::Property,kind,"gas-column","molecule/m2"});
    needs.push_back({R::Property,kind,"radius","earth"});
    needs.push_back({R::Property,kind,"gravity","m/s2"});
    return needs;
}

inline void registerSeasonalIce(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    auto needs = parcelRequirements("planet");
    const auto moons = parcelRequirements("moon");
    needs.insert(needs.end(),moons.begin(),moons.end());
    module.extend("bodies.atmosphere.seasonal-ice",needs,[](auto&){});
    providers.add({"bodies.column-seasonal-ice","kg/m2",stars::Planet | stars::Moon,
        [](Sample& s, Entry& e) -> Observation {
            const auto direction = radialSite(s,e);
            if (!direction.value.is()) return direction;
            const auto& ground = s.graph.get(e,"ground").text;
            const auto& air = s.graph.get(e,"air").text;
            if (ground == "no" || air == "lost" || air == "frozen")
                return Observation::absent(Status::Inapplicable,"No seasonal land column with retained air");
            const int band = climateLatitude(direction.value.list.front());
            std::string reason;
            auto year = climate::parcelSeason(s.graph,e,band,reason);
            if (!year) return Observation::absent(Status::Unknown,reason);
            auto result = std::make_shared<SeasonalIce>();
            result->season = *year;
            double peak = -1;
            for (int i = 0; i < int(year->starts.size()); ++i) {
                auto& parcel = result->parcels[i];
                parcel = weather::seasonalIce(*year,i,result->rejected[i]);
                if (parcel) peak = std::max(peak,parcel->iceKgM2);
            }
            if (peak < 0) {
                const auto& why = result->rejected;
                const bool same = std::all_of(why.begin(),why.end(),[&](const auto& x){ return x == why.front(); });
                return Observation::absent(Status::Unsupported,same ? why.front() : "No seasonal step supports a dilute ice ascent");
            }
            Observation out = peak;
            out.value.whole = result;
            out.resolutionM = year->resolutionM;
            out.validity = "Nearest 10 degree band, hypothetical sea-level land, model humidity and full ice retention. "
                           "Climate pressure and season are independent of the stated reference level and session clock. "
                           "No particle count, opacity or local weather inferred.";
            return out;
        },false,false,"1","Peak equilibrium ice among supported half-month trials on a lift to half pressure"});
}
} // namespace frames
