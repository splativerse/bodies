#pragma once
#include "looks.h"

namespace looks {
bool registerFragments(graph::Module&);
void attachFragments(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                     bool supported, Scene& scene, QJsonObject& files, QJsonObject& report);
}
