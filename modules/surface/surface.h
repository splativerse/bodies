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
