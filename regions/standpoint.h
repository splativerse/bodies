#pragma once

#include "../system/printed_standpoint.h"
#include <QJsonArray>
#include <QJsonObject>

// Old resolved catalogues omit the optional standpoint property. Use the
// same descriptor as the graph, without running a new generation pass.
namespace regions {
inline QJsonObject standpoint(const QJsonObject& body, const QJsonObject& map, bool climateKnown, QJsonArray limits) {
    const auto kind = body["kind"].toString();
    const auto profile = stars::standpoint::fromPrinted(body);
    QJsonArray layers;
    QJsonObject facts;
    // Preserve units, provenance and explicit nulls. Omitted inputs remain
    // omitted. Never reinterpret a fact declared in a different unit.
    const auto copy = [&](const char* key, const char* unit = "") {
        const auto fact = body[key].toObject();
        if (!fact.contains("value")) return;
        if (fact["unit"].toString() != unit) {
            limits << QString("Unexpected unit for %1.").arg(key);
            return;
        }
        facts[key] = fact;
    };
    copy("class");
    copy("mass", "earth");
    if (kind == "star" || kind == "planet" || kind == "moon") {
        copy("radius", "earth");
        copy("gravity", "m/s2");
    }
    if (kind == "star") {
        copy("age", "Gyr");
        copy("temperature", "K");
        copy("luminosity", "sun");
        limits << "No spatial model of the photosphere.";
    } else if (kind == "ring" || kind == "belt") {
        copy("inner", "km");
        copy("outer", "km");
        copy("ice");
        copy("largest", "m");
        copy("smallest", "m");
        copy("lets-through");
        copy("bodies");
        limits << "The aggregate has no resolved surfaces of individual particles.";
    } else if (kind == "planet" || kind == "moon") {
        for (const char* key : {"ground", "air", "ice", "rock", "iron", "hydrogen", "albedo"}) copy(key);
        copy("day", "hour");
        copy("light", "earth");
        copy("balance", "K");
        copy("pressure", "bar");
        if (stars::standpoint::hasGround(profile)) {
            for (const char* key : {"nitrogen", "carbon-dioxide", "methane", "sea-of", "sea", "water", "buried-water",
                                    "freezes", "cloud", "white", "thawed"}) copy(key);
            copy("sea-phase");
            copy("sea-density", "kg/m3");
            copy("sea-solid-density", "kg/m3");
            copy("sea-tension", "N/m");
            copy("sea-index");
            copy("sea-rms-slope");
            copy("heat-below", "W/m2");
            copy("ice-shell", "km");
            copy("warmth", "K");
            copy("climate-pressure", "bar");
            if (!climateKnown) {
                const auto why = body["warmth"].toObject()["none"].toString();
                limits << (why.isEmpty() ? QStringLiteral("No latitude-based climate is available.") : why);
            }
            limits << "Bulk composition and possible liquids do not establish local material phases.";
        } else if (profile.name) {
            copy("envelope-level");
            copy("envelope-radius", "m");
            copy("envelope-rotation", "rad/s");
            copy("envelope-latitude", "degree");
            copy("envelope-wind", "m/s");
            copy("envelope-beta", "1/(m*s)");
            copy("envelope-jet-spacing", "m");
            if (facts.contains("envelope-level"))
                limits << "One representative latitude and wind speed describe the visible layer. Local weather is unknown.";
            limits << "No pressure or temperature profile through the envelope.";
        }
    }
    if (!profile.name) limits << profile.summary;
    if (map.contains("terrain")) layers << "terrain";
    if (map.contains("relief")) layers << "relief";
    if (climateKnown) layers << "climate";
    for (const char* key : {"coasts", "snow"})
        if (!map[key].toObject()["fine"].toArray().isEmpty()) layers << key;
    return {{"profile", profile.name ? QJsonValue(profile.name) : QJsonValue(QJsonValue::Null)},
            {"summary", profile.summary}, {"surface", profile.surface}, {"atmosphere", profile.atmosphere},
            {"facts", facts}, {"layers", layers}, {"limitations", limits}};
}
} // namespace regions
