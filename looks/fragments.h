#pragma once
#include "looks.h"

namespace looks {
enum class Fragments { Unsupported, Instances, WithFines };
Fragments registerFragments(graph::Module&);
bool frozenSurface(const Scene& scene, const QJsonObject& body);
void attachFragments(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                     Fragments supported, Scene& scene, QJsonObject& files, QJsonObject& report);
}
