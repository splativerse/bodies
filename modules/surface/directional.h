#pragma once
#include "height_map.h"
#include "requirements.h"

namespace surface {
// Incoming catalogs can be edited. Confirm the physical units before
// sharing the primary's scene calibration with the second stellar source.
inline QString directionalCheck(const QJsonObject& host, const QJsonObject& primary, const QJsonObject& other) {
    if (!dryAirless(host)) return "The second light requires dry, airless ground without clouds.";
    if (primary["kind"] != "star" || !primary["parent"].toString().isEmpty() ||
        other["kind"] != "star" || other["parent"] != primary["id"])
        return "The stars need a common primary-centered frame.";
    for (const auto* star : {&primary, &other}) {
        const auto valid = [&](const char* key, const char* unit) {
            const auto row = (*star)[key].toObject();
            return row["unit"] == unit && row["value"].toDouble() > 0;
        };
        if (!valid("temperature", "K") || !valid("luminosity", "sun") || !valid("radius", "earth"))
            return "Each source needs temperature in K, luminosity in Suns and radius in Earth radii.";
    }
    return {};
}

inline decltype(&directionalCheck) registerDirectional(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{
        {Need::Capability, "ray", "directional", {}, {"toward", "color", "intensity", "shadow"}},
        {Need::Capability, "ray", "sun", {}, {"toward"}}, {Need::Capability, "ray", "epoch"},
        {Need::Capability, "ray", "planet", {}, {"height-map", "bare", "air", "cover-zero"}},
        {Need::Edge, "star", "star"}, {Need::Property, "star", "temperature", "K"},
        {Need::Property, "star", "luminosity", "sun"}, {Need::Property, "star", "radius", "earth"},
        {Need::Property, "star", "orbit", "au"}, {Need::Property, "star", "period", "day"},
        {Need::Property, "star", "binary-phase", "degree"}
    };
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet", "moon"}) {
        for (auto key : {"ground", "sea", "air", "cloud"}) needs.push_back({Need::Property, kind, key});
        needs.push_back({Need::Property, kind, "pressure", "bar"});
    }
    module.extend("bodies.ray.directional", needs, [](auto&) {});
    if (module.supports("ray","directional",{"epoch-lights"})) {
        needs.push_back({Need::Capability,"ray","directional",{},{"epoch-lights"}});
        module.extend("bodies.ray.directional.preview",needs,[](auto&) {});
    }
    return directionalCheck;
}
} // namespace surface
