#pragma once
#include "looks.h"

namespace looks {
enum class Fragments { Unsupported, Instances, WithFines };
Fragments registerFragments(graph::Module&);
void attachFragments(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                     Fragments supported, Scene& scene, QJsonObject& files, QJsonObject& report);
}
