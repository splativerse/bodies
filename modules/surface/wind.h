#pragma once
#include "surface.h"
#include "requirements.h"
#include <algorithm>
#include <QLocale>
#include "../../system/wind.h"

namespace surface {
inline bool hasWindObservation(const QJsonObject& body) {
    const auto& fields = stars::wind::fields;
    return std::any_of(fields.begin(), fields.end(), [&](auto f) { return body.contains(f.name); });
}

inline void omitSeaWind(const QJsonObject& body, QString&, QStringList& said) {
    if (hasWindObservation(body))
        said << "Sea wind omitted. The renderer did not advertise all required planet and sea-wind fields.";
}

inline void seaWind(const QJsonObject& body, QString& scene, QStringList& said) {
    if (!hasWindObservation(body)) return;
    const auto& fields = stars::wind::fields;
    if (body["ground"].toObject()["value"] != "yes" || body["sea-phase"].toObject()["value"] != "liquid" ||
        !(body["sea"].toObject()["value"].toDouble() > 0)) {
        said << "Sea wind requires an exposed liquid surface.";
        return;
    }
    std::array<double, 6> values{};
    const size_t count = body.contains("wind-east") || body.contains("wind-north") ? fields.size() : 4;
    for (size_t i = 0; i < count; ++i) {
        const auto& f = fields[i];
        const auto row = body[f.name].toObject();
        const auto x = row["value"].toDouble(NAN);
        if (row["unit"] != f.unit || !std::isfinite(x) || x < f.low || x > f.high) {
            said << QString("Sea wind omitted. Supply %1 in %2.").arg(f.name, f.unit);
            return;
        }
        values[i] = x;
    }
    const auto [lat, lon, speed, toward, east, north] = values;
    if (speed > 60 || std::abs(east) > 1e6 || std::abs(north) > 1e6) {
        said << "Sea wind exceeds the renderer's speed or offset limits.";
        return;
    }
    const auto n = [](double x) { return QString::number(x, 'f', QLocale::FloatingPointShortest); };
    scene += QString("\n(sea-wind (at %1 %2) (offset %3 %4) (toward %5) (speed %6))\n")
        .arg(n(lat), n(lon), n(east), n(north), n(toward), n(speed));
}

inline Adapter registerSeaWind(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<R> needs{{R::Capability, "ray", "sea-wind", {}, {"at", "offset", "toward", "speed"}},
                         {R::Capability, "ray", "planet", {}, {"sea"}}};
    if (!offered(module, needs)) return omitSeaWind;
    for (auto kind : {"planet", "moon"}) {
        for (auto key : {"ground", "sea", "sea-phase"}) needs.push_back({R::Property, kind, key});
        for (auto f : stars::wind::fields) needs.push_back({R::Property, kind, f.name, f.unit});
    }
    module.extend("bodies.surface.sea-wind", needs, [](auto&) {});
    return seaWind;
}
} // namespace surface
