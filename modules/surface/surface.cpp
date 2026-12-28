#include "surface.h"
#include <cmath>

namespace surface {
namespace {
// Hydrostatic column mass is p / g. Express it relative to the Earth's
// column because the renderer uses a fixed vertical scattering profile.
std::optional<double> airColumn(const QJsonObject& body) {
    const auto pressure = body["pressure"].toObject(), gravity = body["gravity"].toObject();
    const auto p = pressure["value"].toDouble(), g = gravity["value"].toDouble();
    if (pressure["unit"] != "bar" || gravity["unit"] != "m/s2" || !(p > 0 && g > 0))
        return {};
    const double ratio = (p / 1.01325) * (9.80665 / g);
    if (!std::isfinite(ratio) || ratio <= 0) return {};
    return ratio;
}

void gravity(const QJsonObject& body, QString& scene, QStringList& said) {
    const auto fact = body["gravity"].toObject();
    const auto value = fact["value"];
    const double g = value.toDouble();
    if (fact["unit"] != "m/s2" || !value.isDouble() || !std::isfinite(g) || g < .001 || g > 100) {
        said << "Surface gravity needs a value between 0.001 and 100 m/s2. Ray uses its defaults here.";
        return;
    }
    scene += "\n(surface-gravity " + QString::number(g, 'g', 15) + ")\n";
}
} // namespace

Adapter registerGravity(graph::Module& module) {
    using Need = graph::Requirement;
    // This adapter consumes existing facts and contributes no new world rules.
    // Only return the executable adapter after all declarations have passed.
    module.extend("bodies.surface.gravity", {{Need::Property, "planet", "gravity", "m/s2"},
                                             {Need::Property, "moon", "gravity", "m/s2"},
                                             {Need::Capability, "ray", "surface-gravity"}}, [](auto&) {});
    return gravity;
}

AirColumn registerAirColumn(graph::Module& module) {
    using Need = graph::Requirement;
    module.extend("bodies.surface.air-column", {{Need::Property, "planet", "pressure", "bar"},
                                                {Need::Property, "moon", "pressure", "bar"},
                                                {Need::Property, "planet", "gravity", "m/s2"},
                                                {Need::Property, "moon", "gravity", "m/s2"},
                                                {Need::Capability, "ray", "planet"}}, [](auto&) {});
    return airColumn;
}
} // namespace surface
