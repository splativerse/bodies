#include "surface.h"
#include <cmath>

namespace surface {
namespace {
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
} // namespace surface
