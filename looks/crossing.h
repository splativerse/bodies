#pragma once
#include <QJsonObject>
#include <QString>

namespace looks {
// A finite, catalogue-relative frame. The consumer places the camera and
// owns travel time. Rebuild this view from the seed and ID on resume.
QJsonObject crossing(quint64 seed, const QString& destination);
}
