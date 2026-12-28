#pragma once
#include "looks.h"
#include "../system/places.h"

namespace looks {
bool registerDebris(graph::Module& module);
Scene debrisView(const QJsonObject& belt, const QJsonObject& star, const QJsonObject& distribution,
                 const Wish& wish, bool available);
places::Vec canonicalCamera(const places::Vec& world);
QString orbitSun(const QJsonObject& star, const places::Vec& relativeM);
}
