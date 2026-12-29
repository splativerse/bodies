#pragma once
#include "epoch_ice.h"
#include "../modules/weather/budget.h"

namespace frames {
// The same physical parcel can feed different particle and optical models.
// Keep the seasonal solution with its parcel for year-relative calculations.
struct IceSupply {
    weather::Parcel parcel{};
    std::string source;
    double referenceM = 0;
    std::shared_ptr<const EpochIce> band;
    std::optional<double> otherIceKgM2;
    std::shared_ptr<const RegionalIce> regional;
    weather::IceBudget budget;
};

inline graph::Observation regionalSupply(graph::Sample& s, graph::Entry& e) {
    using graph::Observation, graph::Status;
    const auto& choice = s.graph.get(e,"level-ice-source");
    if (choice.origin != graph::Origin::Stated || choice.text != "regional")
        return Observation::absent(Status::Unsupported,"Choose regional for level-ice-source");
    if (e.kind != stars::Planet)
        return Observation::absent(Status::Inapplicable,"Regional ice requires a seasonal planet");
    if (hasSuppliedParcel(e) || e.stated.contains("level-ice-latitude") || e.given.contains("level-ice-latitude"))
        return Observation::absent(Status::Unsupported,"Choose a regional source, a single band or a supplied parcel");
    if (!s.graph.module.extensions.contains("bodies.atmosphere.regional-ice"))
        return Observation::absent(Status::Missing,"Regional ice provider unavailable");
    const auto& source = s.inspect(e.id,"bodies.column-regional-ice");
    if (!source.value.is()) return source;
    if (!source.value.whole || source.value.number == 0)
        return Observation::absent(Status::Unsupported,"No supported ice estimates in the current season");
    auto supply = std::make_shared<IceSupply>();
    supply->source = "bodies.column-regional-ice";
    supply->regional = std::static_pointer_cast<const RegionalIce>(source.value.whole);
    supply->referenceM = supply->regional->seasons.front().radiusM;
    supply->budget = weather::budget(supply->regional->zones);
    Observation out = supply->budget.meanKgM2;
    out.value.whole = supply;
    out.resolutionM = source.resolutionM;
    out.validity = source.validity + " Area-weighted mean over supported latitude cells only.";
    return out;
}

inline void registerSupply(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    const auto require = [&](const std::string& name, const char* unit, graph::Kinds kinds) {
        const auto* rule = providers.find(name);
        if (!rule || rule->unit != unit || (rule->kinds & kinds) != kinds)
            throw std::invalid_argument("Ice supply requires compatible " + name);
    };
    require("bodies.column-band-ice","kg/m2",stars::Planet);
    require("bodies.column-ice-stock","kg/m2",hosts);
    require("bodies.column-radius","m",hosts);
    using R = graph::Requirement;
    module.extend("bodies.atmosphere.ice-supply",{
        {R::Property,"planet","level-ice-source",""},
        {R::Property,"moon","level-ice-source",""},
        {R::Property,"planet","level-ice-latitude","degree"},
        {R::Property,"moon","level-ice-latitude","degree"}},[](auto&){});
    providers.add({"bodies.column-ice-supply","kg/m2",hosts,[](Sample& s, Entry& e) -> Observation {
        if (e.stated.contains("level-ice-source") || e.given.contains("level-ice-source"))
            return regionalSupply(s,e);
        const bool seasonal = e.stated.contains("level-ice-latitude") || e.given.contains("level-ice-latitude");
        const auto* name = seasonal ? "bodies.column-band-ice" : "bodies.column-ice-stock";
        const auto& source = s.inspect(e.id,name);
        if (!source.value.is()) return source;
        if (!source.value.whole) return Observation::absent(Status::Unsupported,"Missing ice inventory");
        auto supply = std::make_shared<IceSupply>();
        supply->source = name;
        if (seasonal) {
            supply->band = std::static_pointer_cast<const EpochIce>(source.value.whole);
            supply->parcel = supply->band->parcel;
            supply->referenceM = supply->band->season.radiusM;
        } else {
            // Stock orders the two histories by retained mass. If only one
            // condenses there is no common conclusion, even about clear air.
            const auto stock = std::static_pointer_cast<const weather::Stock>(source.value.whole);
            if (stock->front().iceKgM2 == 0 && stock->back().iceKgM2 > 0)
                return graph::Value::nothing("Only one trial produced ice. No common stock to distribute.");
            const auto& radius = s.inspect(e.id,"bodies.column-radius");
            if (!radius.value.is()) return radius;
            if (!column::positive(radius.value))
                return Observation::absent(Status::Unsupported,"Invalid ice supply reference radius");
            supply->referenceM = radius.value.number;
            supply->parcel = stock->front();
            supply->otherIceKgM2 = stock->back().iceKgM2;
        }
        Observation out = supply->parcel.iceKgM2;
        out.value.whole = supply;
        out.resolutionM = source.resolutionM;
        out.validity = source.validity + (seasonal ? " Selected source band." :
            " Lesser retained mass of the two trials. No particle size, loss or opacity inferred.");
        return out;
    },false,false,"2","Retained ice supply from supported regions, one seasonal band or two supplied parcel trials"});
}
} // namespace frames
