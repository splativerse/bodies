// Which ground of Ray stands in for that of a body. Whoever draws a map of it has to
// ask here too, or the map and Ray show two different worlds (regions).
#pragma once
#include "../modules/surface/plates.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace looks {
// Linear diffuse ice assumption shared by the continuous surface and its chips.
inline constexpr std::array<double,3> iceReflectance{.62,.70,.78};
enum class Ground {
    Sea,  // coasts of plates, with plants, clouds and water. Only where water stays liquid
    Frozen, // the same coasts around a sea of ice, without plants
    Ice,  // dry mountains, white all year
    Rock, // dry mountains, bare
};
inline std::optional<double> seaFraction(const QJsonObject& body) {
    const auto sea = body["sea"].toObject();
    const double fraction = sea["value"].toDouble(-1);
    if (sea.contains("unit") || !(fraction >= 0 && fraction <= 1)) return {};
    return fraction;
}
inline Ground groundOf(const QJsonObject& body) {
    const auto of = [&](const char* name) -> QJsonValue { return body[name].toObject()["value"]; }; // here and below not auto, which would be a reference into an object that is gone
    const auto water = of("water").toString();
    const auto sea = seaFraction(body);
    if (sea && *sea > 0) {
        // Legacy catalogues only report water. A present but unresolved
        // phase must not borrow an unrelated condensate's classification.
        if (body.contains("sea-phase")) {
            const auto phase = of("sea-phase").toString();
            if (of("ground") == "yes" && !body["sea-phase"].toObject().contains("unit")) {
                if (phase == "liquid") return Ground::Sea;
                if (phase == "solid") return Ground::Frozen;
            }
        } else {
            if (water == "may be liquid") return Ground::Sea;
            if (water == "frozen") return Ground::Frozen;
        }
    }
    return water == "frozen" || of("class").toString() == "ice and rock" ? Ground::Ice : Ground::Rock;
}

// How many percent of the ground lie under the sea in Ray. Each has a planet of its own there, with
// other coasts (shares.h). Above 95 Ray may find no dry place to start,
// and below 3 the sea lies deeper than an address there can say, so no place could be found on the ground.
using surface::usualSea, surface::leastSea, surface::mostSea;
inline int seaPercent(const QJsonObject& body) {
    return surface::plateSea(seaFraction(body)).percent;
}

// What bare ground sends back of red, green and blue. This is the place to say so for any kind of body.
// Nothing if the data have no color for it.
inline std::optional<std::array<double, 3>> groundColor(const QJsonObject& body) {
    const auto of = [&](const char* name) -> QJsonValue { return body[name].toObject()["value"]; };
    const auto color = of("ground-color").toArray();
    if (color.size() != 3) return {};
    std::array<double, 3> out;
    for (int k = 0; k < 3; ++k) out[size_t(k)] = std::clamp(color[k].toDouble(), 0., 1.);
    return out;
}

// The words for the clouds of a planet, or nothing where nobody knows, and then a sea has those of the Earth.
// Ray draws no less than .05 and no more than .95, and only of a weather that has a name.
// All but the fair one put their clouds above the start of the scene.
inline QString cloudsOf(const QJsonObject& body) {
    const QJsonValue cloud = body["cloud"].toObject()["value"];
    if (!cloud.isDouble() && groundOf(body) == Ground::Sea) return {};
    const double share = cloud.toDouble();
    return " (weather fair) (cover " + QString::number(std::clamp(share, .05, .95), 'f', 2) + ")";
}
} // namespace looks
