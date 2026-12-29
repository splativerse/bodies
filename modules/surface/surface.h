#pragma once
namespace graph { struct Module; }
#include <QJsonObject>
#include <QStringList>
#include <optional>

namespace surface {
// Reads one resolved entry. Scene text and diagnostics belong to this request.
using Adapter = void (*)(const QJsonObject&, QString& scene, QStringList& said);
Adapter registerGravity(graph::Module& module);
void omitGravity(const QJsonObject&, QString&, QStringList&);
// Returns the declared radius in metres, before rounding to the scene datum.
using SeaRadius = std::optional<double> (*)(const QJsonObject&, bool clearGas, QStringList&);
SeaRadius registerSeaRadius(graph::Module& module);
SeaRadius registerIceRadius(graph::Module& module);
struct Liquid {
    double density, tension, index;
};
using SeaMaterial = std::optional<Liquid> (*)(const QJsonObject&);
SeaMaterial registerSeaMaterial(graph::Module& module);
struct Facets {
    double index, rmsSlope;
};
using SolidFacets = std::optional<Facets> (*)(const QJsonObject&);
SolidFacets registerSolidFacets(graph::Module& module);
using AirColumn = std::optional<double> (*)(const QJsonObject&);
AirColumn registerAirColumn(graph::Module& module);
} // namespace surface
