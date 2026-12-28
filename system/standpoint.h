#pragma once

#include <string_view>

// A standpoint describes the reference a body offers. Availability of
// climate, terrain, local physics and rendering are independent questions.
namespace stars::standpoint {
struct Profile {
    const char* name; // null when the reference is unknown
    const char* surface; // exposed ground in this model, including seabeds
    const char* atmosphere; // retention or envelope, independent of surface ice
    const char* summary;
};

inline Profile describe(std::string_view kind, std::string_view ground = {}, std::string_view air = {}) {
    if (kind == "star")
        return {"photosphere", "absent", "not-applicable", "Stellar photosphere with no solid ground."};
    if (kind == "belt" || kind == "ring")
        return {"annulus", "absent", "not-applicable", "Orbiting material with no continuous ground."};
    if (kind != "planet" && kind != "moon")
        return {nullptr, "unknown", "unknown", "No standpoint provider for this kind of object."};
    if (ground == "no") {
        if (air == "hydrogen")
            return {"envelope", "absent", "hydrogen", "Hydrogen envelope with no exposed ground."};
        return {nullptr, "absent", "unknown", "No exposed ground. Envelope composition is unknown."};
    }
    if (ground != "yes" || air == "hydrogen")
        return {nullptr, "unknown", "unknown", "Ground and atmosphere data are incomplete or inconsistent."};
    if (air == "lost") return {"ground", "present", "lost", "Airless ground."};
    if (air == "frozen") return {"ground", "present", "frozen", "Ground with a frozen-out atmosphere."};
    if (air == "can stay") return {"ground", "present", "retained", "Ground where an atmosphere can persist."};
    return {"ground", "present", "unknown", "Ground with unknown atmospheric conditions."};
}
} // namespace stars::standpoint
