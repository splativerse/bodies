#pragma once
#include "looks.h"

namespace looks {
struct Layers {
    bool sheet = false, band = false;
    bool detail = false, profile = false; // Independent refinements of a band.
    bool shear = false; // Two winds require a profile.
    bool flow = false; // A common envelope requires both winds.
    bool depth16 = false; // Linear optical depth with 16-bit precision.
    bool taper = false; // A single wind, a detail tile and a profile.
    bool veil = false; // Independent of sheet and picture.
};
Layers registerLayers(graph::Module& module);
QString layers(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
               double radiusM, std::optional<double> epoch, Layers supported, const QString& maps,
               QJsonObject& record, QStringList& notices);
}
