#pragma once
#include "looks.h"

namespace looks {
enum class Scatter { Unsupported, Strict, Sample, Layered, Meadow, Provider };
// Bounded, opt-in diagnostic centred on the surveyed coast. Attach the
// immutable resource only after all requested contacts have been verified.
void attachPatch(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                 Scatter mode, bool material, Scene& scene, QJsonObject& files, QJsonObject& report, const QString& entityId);
}
