#include "surface.h"
#include "requirements.h"
#include "../../system/physics.h"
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

// A complete sea has a known level everywhere. Its reference sphere
// does not depend on the height-map generator or the surface material.
template<bool Frozen>
std::optional<double> seaRadius(const QJsonObject& body, bool clearGas, QStringList& notes) {
    const auto field = [&](const char* key, const char* unit = nullptr) {
        const auto row = body[key].toObject();
        if (unit ? row["unit"] != unit : row.contains("unit")) return QJsonValue(QJsonValue::Undefined);
        return row.value("value");
    };
    if (field("ground") != "yes" || field("sea") != 1 || field("sea-phase") != (Frozen ? "solid" : "liquid")) {
        notes << (Frozen ? "A physical ice radius needs a confirmed solid sea over the entire surface."
                         : "A physical sea radius needs a confirmed liquid over the entire surface.");
        return {};
    }
    const auto cloud = field("cloud"), pressure = field("pressure", "bar"), air = field("air");
    const bool vacuum = (air == "lost" || air == "frozen") &&
        (!body.contains("pressure") || pressure.isNull() || pressure == 0);
    // The registered gas adapter has already checked the column and optical depths.
    if ((!vacuum && !clearGas) || (body.contains("cloud") && !cloud.isNull() && cloud != 0)) {
        notes << "A physical sea radius requires vacuum or a resolved clear gas without cloud cover.";
        return {};
    }
    const double metres = field("radius", "earth").toDouble() * stars::physics::earthRadius;
    const auto datum = std::round(metres);
    if (!(datum >= 100000 && datum <= 20000000)) {
        notes << "The sea needs a radius in Earth units that rounds to 100000 through 20000000 m.";
        return {};
    }
    if (clearGas && datum < 50 * field("gas-height", "m").toDouble()) {
        notes << "The sea radius must span at least 50 scale heights for this gas model.";
        return {};
    }
    return metres;
}

// A material can be authored independently of coverage and phase. Require
// all three to agree before using coefficients for an active liquid surface.
std::optional<Liquid> liquid(const QJsonObject& body) {
    const auto read = [&](const char* key, const char* unit, double low, double high) -> std::optional<double> {
        const auto row = body[key].toObject();
        const auto n = row["value"].toDouble(-1);
        if (!(*unit ? row["unit"] == unit : !row.contains("unit")) || !(n >= low && n <= high)) return {};
        return n;
    };
    const auto sea = read("sea", "", 0, 1);
    const auto phase = body["sea-phase"].toObject(), ground = body["ground"].toObject();
    if (!sea || !*sea || phase["value"] != "liquid" || phase.contains("unit") ||
        ground["value"] != "yes" || ground.contains("unit")) return {};
    const auto density = read("sea-density", "kg/m3", 10, 30000);
    const auto tension = read("sea-tension", "N/m", 1e-4, 1);
    const auto index = read("sea-index", "", 1, 100);
    if (!(density && tension && index)) return {};
    return Liquid{*density, *tension, *index};
}

// Never apply a whole-surface estimate to a partial sea or dry terrain.
// Authored inputs can replace either coefficient, including IOR 1.
std::optional<Facets> solidFacets(const QJsonObject& body) {
    const auto fact = [&](const char* key) {
        const auto field = body[key].toObject();
        return field.contains("unit") ? QJsonValue{} : field.value("value");
    };
    if (fact("ground") != "yes" || fact("sea") != 1 || fact("sea-phase") != "solid") return {};
    const double index = fact("sea-index").toDouble(), slope = fact("sea-rms-slope").toDouble();
    if (!(index >= 1 && index <= 3 && slope >= .001 && slope <= .5)) return {};
    return Facets{index, slope};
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

template<bool Frozen>
static SeaRadius registerCompleteSea(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {},
        {"sea", "sea-full", "radius", Frozen ? "radius-sea-ice" : "radius-sea-full", "bare", "air", "cover-zero"}}};
    if (Frozen) needs.front().fields.push_back("ice");
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet", "moon"}) {
        for (auto key : {"ground", "sea", "sea-phase", "air", "cloud"})
            needs.push_back({Need::Property, kind, key});
        needs.push_back({Need::Property, kind, "pressure", "bar"});
        needs.push_back({Need::Property, kind, "radius", "earth"});
        needs.push_back({Need::Property, kind, "gas-height", "m"});
    }
    module.extend(Frozen ? "bodies.surface.ice-radius" : "bodies.surface.sea-radius", needs, [](auto&) {});
    return seaRadius<Frozen>;
}

SeaRadius registerSeaRadius(graph::Module& module) { return registerCompleteSea<false>(module); }
SeaRadius registerIceRadius(graph::Module& module) { return registerCompleteSea<true>(module); }

SeaMaterial registerSeaMaterial(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"sea"}},
                            {Need::Capability, "ray", "material", {}, {"liquid", "density", "tension", "ior"}}};
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet", "moon"}) {
        for (auto key : {"ground", "sea", "sea-phase", "sea-index"})
            needs.push_back({Need::Property, kind, key});
        needs.push_back({Need::Property, kind, "sea-density", "kg/m3"});
        needs.push_back({Need::Property, kind, "sea-tension", "N/m"});
    }
    module.extend("bodies.surface.liquid", needs, [](auto&) {});
    return liquid;
}

SolidFacets registerSolidFacets(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"sea", "sea-full", "bare", "ice", "solid-facets"}}};
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet", "moon"})
        for (auto key : {"ground", "sea", "sea-phase", "sea-index", "sea-rms-slope"})
            needs.push_back({Need::Property, kind, key});
    module.extend("bodies.surface.solid-facets", needs, [](auto&) {});
    return solidFacets;
}

void omitGravity(const QJsonObject&, QString&, QStringList& said) {
    said << "The renderer did not advertise surface-gravity. Ray uses its default gravity.";
}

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
                                                {Need::Capability, "ray", "planet", {}, {"air"}}}, [](auto&) {});
    return airColumn;
}
} // namespace surface
