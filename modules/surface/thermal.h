#pragma once
#include "requirements.h"
#include "../../system/thermal.h"
#include <QJsonObject>
#include <QStringList>
#include <QLocale>

namespace surface {
// Bind the provider's two fluxes only on a compatible local ground scene.
// Received JSON may be edited or supplied by another producer.
inline QString thermal(const QJsonObject& body, QStringList& said) {
    const auto field = [&](const char* key) { return body[key].toObject(); };
    const auto dimensionless = [&](const char* key) {
        const auto row = field(key);
        return row.contains("unit") ? QJsonValue{} : row["value"];
    };
    const auto pressure = field("pressure");
    if (dimensionless("ground") != "yes" || dimensionless("air") != "lost" || dimensionless("sea") != 0 ||
        pressure["unit"] != "bar" || !(pressure["value"].isNull() || pressure["value"] == 0)) {
        said << "Thermal emission requires dry ground in vacuum.";
        return {};
    }
    const auto flux = [&](const char* key) {
        const auto row = field(key);
        return row["unit"] == "W/m2" ? row["value"].toDouble(-1) : -1.;
    };
    const auto base = flux("thermal-base"), direct = flux("thermal-solar");
    const auto model = dimensionless("thermal-model");
    const bool uniform = model == "uniform-temperature";
    for (const auto key : {"thermal-model","thermal-base","thermal-solar"})
        if (field(key)["origin"] != graph::nameOf(graph::Origin::Follows)) {
            said << "Thermal emission omitted. The model and both fluxes must follow from physical inputs.";
            return {};
        }
    if (!stars::thermal::validTerms(model.toString().toStdString(),base,direct) || base > 1e12 || direct > 1e12) {
        said << "Thermal emission omitted. Missing or inconsistent model or fluxes in W/m2.";
        return {};
    }
    said << (uniform ? "Thermal emission uses a uniform blackbody temperature."
                     : "Thermal emission uses annual illumination and internal heating, with no heat transport or storage.");
    // Ray's scene numbers use fixed decimal notation even for tiny fluxes.
    return QString(" (thermal %1 %2)").arg(QString::number(base, 'f', QLocale::FloatingPointShortest),
                                           QString::number(direct, 'f', QLocale::FloatingPointShortest));
}

inline decltype(&thermal) registerThermal(graph::Module& module) {
    using Need = graph::Requirement;
    std::vector<Need> needs{{Need::Capability, "ray", "planet", {}, {"bare", "ice", "air", "thermal"}}};
    if (!offered(module, needs)) return nullptr;
    for (auto kind : {"planet", "moon"}) {
        for (auto key : {"ground", "sea", "air", "thermal-model"}) needs.push_back({Need::Property, kind, key});
        needs.push_back({Need::Property, kind, "pressure", "bar"});
        for (auto key : {"thermal-base", "thermal-solar"}) needs.push_back({Need::Property, kind, key, "W/m2"});
    }
    module.extend("bodies.ray.thermal", needs, [](auto&) {});
    return thermal;
}
} // namespace surface
