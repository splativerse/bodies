// The causes of a climate, read from the bodies as system prints them. The same as in rows.cpp.
#pragma once
#include "climate.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace climate {
inline QJsonObject printedBody(const QJsonArray& bodies, const QString& id) {
    for (const auto& b : bodies) if (b.toObject()["id"] == id) return b.toObject();
    return {};
}
inline QJsonValue printedValue(const QJsonObject& body, const char* name) { return body[name].toObject()["value"]; }
inline Body fromPrinted(const QJsonArray& bodies, const QString& id) {
    const auto body = printedBody(bodies, id);
    auto round = body; // a moon has the year of its planet
    while (round["kind"].toString() == "moon") round = printedBody(bodies, round["parent"].toString());
    const auto of = [&](const char* name) { return printedValue(body, name).toDouble(); };
    Body b;
    b.period = printedValue(round, "period").toDouble(), b.eccentricity = printedValue(round, "eccentricity").toDouble();
    b.light = of("light"), b.tilt = of("tilt"), b.day = of("day"), b.faces = !printedValue(body, "sun-day").isDouble();
    const auto unit = body["gravity"].toObject()["unit"];
    b.gravity = unit.isUndefined() || unit == "m/s2" ? of("gravity") : 0;
    for (const auto& s : bodies) if (s.toObject()["kind"] == "star") b.star = printedValue(s.toObject(), "temperature").toDouble();
    b.pressure = of("pressure");
    if (b.pressure > 0) b.nitrogen = of("nitrogen"), b.carbonDioxide = of("carbon-dioxide"), b.methane = of("methane"), b.airWeight = of("air-weight");
    b.sea = of("sea"), b.volcanoes = of("volcanoes"), b.warm = printedValue(body, "start").toString() == "warm";
    if (const auto falls = printedValue(body, "sea-of"); falls.isString()) b.falls = falls.toString().toStdString();
    return b;
}
// A null observation may have no reason string. Never let an empty reason
// masquerade as a successful latitude calculation with unfilled samples.
inline Climate latitudeClimate(const QJsonArray& bodies, const QJsonObject& body) {
    const auto air = printedValue(body, "air").toString();
    const auto pressure = body["pressure"].toObject(), warmth = body["warmth"].toObject();
    // Airless bodies can still supply a thermal table. A missing pressure
    // alone cannot establish a vacuum on a body that retains air.
    const bool airless = air == "lost" || air == "frozen";
    if (!airless && (pressure["unit"] != "bar" || !(pressure["value"].toDouble() > 0)))
        return nothing("no positive air pressure in bar is available");
    if (airless && pressure["value"].toDouble() != 0) return nothing("pressure conflicts with the absence of air");
    if (!warmth["value"].isDouble()) {
        const auto reason = warmth["none"].toString().trimmed();
        return nothing(reason.isEmpty() ? "surface temperature is unavailable" : qPrintable(reason));
    }
    if (warmth["unit"] != "K") return nothing("surface temperature in K is unavailable");
    return climateOf(fromPrinted(bodies, body["id"].toString()));
}
} // namespace climate
