#pragma once
#include "looks.h"

namespace looks {
struct Sheets {
    bool sheet = false, band = false;
    bool detail = false, profile = false; // Independent refinements of a band.
};
Sheets registerSheet(graph::Module& module);
QString sheet(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
              double radiusM, std::optional<double> epoch, Sheets supported, const QString& maps,
              QJsonObject& record, QStringList& notices);
}
