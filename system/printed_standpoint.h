#pragma once

#include "physics.h"
#include "standpoint.h"
#include <QJsonObject>

namespace stars::standpoint {
// Share the graph's reference decision between consumers of resolved rows.
// A legacy row can omit ground. An explicit null must stay unknown.
inline Profile fromPrinted(const QJsonObject& body) {
    const auto state = [&](const char* key) {
        const auto fact = body[key].toObject();
        return fact.contains("unit") ? QString() : fact["value"].toString();
    };
    auto ground = state("ground");
    const auto air = state("air");
    if (!body.contains("ground")) {
        const auto hydrogen = body["hydrogen"].toObject();
        const auto fraction = hydrogen["value"].toDouble(-1);
        if (fraction >= 0 && fraction <= 1 && !hydrogen.contains("unit"))
            ground = physics::groundFor(fraction);
        else if (!body.contains("hydrogen") && (state("class") == "rock" || state("class") == "ice and rock") &&
                 (air == "can stay" || air == "lost" || air == "frozen"))
            ground = "yes"; // compact dry terrain inputs predate both rows
    }
    return describe(body["kind"].toString().toStdString(), ground.toStdString(), air.toStdString());
}

inline bool hasGround(const Profile& profile) {
    return std::string_view(profile.surface) == "present";
}
} // namespace stars::standpoint
