#pragma once
#include "looks.h"

namespace looks {
bool registerSheet(graph::Module& module);
QString sheet(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
              double radiusM, std::optional<double> epoch, bool supported, const QString& maps,
              QJsonObject& record, QStringList& notices);
}
