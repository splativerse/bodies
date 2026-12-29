#pragma once

#include <sample.h>
#include <cmath>
#include <optional>

namespace substrate {

struct ShoreHost {
    graph::Status status = graph::Status::Unknown;
    const char* reason = "Unconfirmed shore host";
};

// Resolve once for a host. Both the survey and the placement adapter
// supply the same five catalogue values, without an occupancy dependency.
inline ShoreHost shoreHost(const graph::Value& kind, const graph::Value& rock,
                           const graph::Value& sea, const graph::Value& seaOf,
                           const graph::Value& seaPhase) {
    using graph::Status;
    const auto fraction = [](const graph::Value& v) {
        return v.is() && !v.isText && v.list.empty() && v.number >= 0 && v.number <= 1;
    };
    const auto word = [](const graph::Value& v) {
        return v.is() && v.isText && !v.text.empty();
    };
    if (!word(kind)) return {Status::Unknown,"Unresolved host class"};
    if (kind.text != "rock") return {Status::Unsupported,"Shore contact requires a rocky host"};
    if (!fraction(rock)) return {Status::Unknown,"Unresolved rock fraction"};
    if (rock.number == 0) return {Status::Unsupported,"No mineral inventory"};
    if (!fraction(sea)) return {Status::Unknown,"Unresolved sea coverage"};
    if (sea.number == 0 || sea.number == 1)
        return {Status::Unsupported,"Shore contact requires partial sea coverage"};
    if (!word(seaOf)) return {Status::Unknown,"Unresolved sea constituent"};
    if (seaOf.text != "water") return {Status::Unsupported,"Shore contact requires water"};
    if (!word(seaPhase)) return {Status::Unknown,"Unresolved sea phase"};
    if (seaPhase.text != "liquid") return {Status::Unsupported,"Shore contact requires liquid water"};
    return {Status::Available,""};
}

inline ShoreHost shoreHost(graph::Graph& g, graph::Entry& e) {
    return shoreHost(g.get(e,"class"),g.get(e,"rock"),g.get(e,"sea"),
                     g.get(e,"sea-of"),g.get(e,"sea-phase"));
}

struct ShoreContact {
    graph::Observation material, phase;
};

// Compare only the centre heights on one datum. A fragment's footprint
// may include wet neighbours even when the centre itself is exposed.
inline ShoreContact shoreContact(const ShoreHost& host, std::optional<double> groundM,
                                 std::optional<double> seaLevelM) {
    using graph::Observation, graph::Status;
    const auto absent = [](Status status, const char* reason) {
        const auto missing = Observation::absent(status,reason);
        return ShoreContact{missing,missing};
    };
    if (host.status != Status::Available) return absent(host.status,host.reason);
    if (!groundM || !seaLevelM || !std::isfinite(*groundM - *seaLevelM))
        return absent(Status::Unknown,"Centre ground height and sea level required on one datum");
    const bool covered = *groundM <= *seaLevelM;
    ShoreContact out{covered ? "water" : "mineral", covered ? "liquid" : "solid"};
    out.material.validity = out.phase.validity = covered
        ? "Centre at or below the surveyed sea level. Whole-body liquid water phase assumed at the interface."
        : "Centre above the surveyed sea level. Solid mineral support assumed from the rocky host inventory.";
    return out;
}

} // namespace substrate
