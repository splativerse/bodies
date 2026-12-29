#pragma once
#include "looks.h"

namespace looks {
enum class Sheets { Unsupported, Thin, Band, Detail };
Sheets registerSheet(graph::Module& module);
QString sheet(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
              double radiusM, std::optional<double> epoch, Sheets supported, const QString& maps,
              QJsonObject& record, QStringList& notices);
}
