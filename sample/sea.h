#pragma once
#include "frames.h"
#include "../system/sea_material.h"

namespace frames {
constexpr auto seaHosts = stars::Planet | stars::Moon;

// Surface at the radial projection of the query point. Use only complete
// or zero coverage until a provider can locate the actual shoreline.
inline graph::Observation uniformSea(graph::Sample& s, graph::Entry& e) {
    const auto& ground = s.graph.get(e, "ground");
    if (ground.text == "no") return graph::Observation::absent(graph::Status::Inapplicable, "no ground");
    const auto& distance = s.inspect(e.id, "bodies.distance");
    if (!distance.value.is()) return distance;
    if (distance.value.number <= 0)
        return graph::Value::nothing("no direction for surface projection");
    auto fraction = stars::material::coverage(ground, s.graph.get(e, "sea"));
    if (!fraction.is()) return fraction;
    if (fraction.number != 0 && fraction.number != 1)
        return graph::Value::nothing("partial sea coverage requires local shoreline data");
    fraction.note = "Radial projection onto uniform whole-body coverage.";
    return fraction;
}

inline void registerSea(graph::Providers& p) {
    const auto* coverage = p.find("bodies.sea-covered");
    if (!coverage || !coverage->unit.empty() || (coverage->kinds & seaHosts) != seaHosts)
        throw std::invalid_argument("sea material requires dimensionless bodies.sea-covered on planets and moons");
    const auto add = [&](const std::string& key, const char* unit, std::string excludedPhase = {}) {
        p.add({"bodies." + key, unit, seaHosts, [key,excludedPhase](graph::Sample& s, graph::Entry& e) -> graph::Observation {
            const auto& site = s.inspect(e.id, "bodies.sea-covered");
            const auto& at = site.value;
            if (!at.is()) return site;
            if (at.isText || !at.list.empty() || (at.number != 0 && at.number != 1))
                return graph::Value::nothing("expected zero or one for local sea coverage");
            if (at.number == 0) return graph::Observation::absent(graph::Status::Inapplicable, "no sea at this point");
            if (!excludedPhase.empty() && s.get(e.id, "bodies.sea-phase").text == excludedPhase)
                return graph::Observation::absent(graph::Status::Inapplicable,
                                                  key + " does not apply to a " + excludedPhase + " sea");
            return s.graph.get(e, key);
        }, false, false, "1", "Reference material at a covered surface point"});
    };
    add("sea-phase", "");
    add("sea-solid-density", stars::material::density.unit);
    add("sea-rms-slope", "", "liquid");
    for (const auto& ref : stars::material::references) add(ref.name, ref.unit, ref.ice ? "" : "solid");
}
} // namespace frames
