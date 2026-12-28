#pragma once
#include "looks.h"

namespace looks {
// Bounded, opt-in diagnostic centred on the surveyed coast. Attach the
// immutable resource only after all requested contacts have been verified.
void attachPatch(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                 bool supported, Scene& scene, QJsonObject& files, QJsonObject& report);
}
