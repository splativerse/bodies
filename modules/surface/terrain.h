#pragma once

#include "relief.h"
#include "../../climate/printed.h"
#include "../../system/physics.h"
#include "../../system/printed_standpoint.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QtEndian>
#include <bit>
#include <QIODevice>
#include <stdexcept>

namespace terrain {
constexpr int wide = 720, high = 360;
constexpr double step = 360. / wide;
inline double latitudeOf(int j) { return (j + .5) * step - 90; }

// The ID covers the static field at every point, independent of the grid or
// camera. Change the model revision whenever sampling or physical rules change.
struct Source {
    surface::relief::Shape shape;
    double limitM;
    QJsonObject metadata;

    float sample(double latitude, double longitude) const {
        constexpr double degree = M_PI / 180.;
        const double north = latitude * degree, east = (longitude == 180 ? -180 : longitude) * degree;
        const double around = std::abs(latitude) == 90 ? 0. : std::cos(north);
        return float(shape.elevationM({around * std::sin(east), std::sin(north), around * std::cos(east)}, limitM));
    }
    float cell(int i, int j) const { return sample(latitudeOf(j), (i + .5) * step - 180); }

    QByteArray mapHeader() const {
        // Ray's "from" is the southwest corner. The first sample is half a
        // step east and north of it. Stream one row at a time.
        return "ray-map 1\nsize " + QByteArray::number(wide) + " " + QByteArray::number(high) +
               "\nfrom -180 -90\nstep " + QByteArray::number(step) +
               "\nfields height\nnote terrain " + metadata["id"].toString().toLatin1() + "\ndata\n";
    }

    void writeMap(QIODevice& out) const {
        const auto header = mapHeader();
        if (out.write(header) != header.size()) throw std::runtime_error("Cannot write terrain header.");
        quint32 row[wide];
        for (int j = 0; j < high; ++j) {
            for (int i = 0; i < wide; ++i) row[i] = qToLittleEndian(std::bit_cast<quint32>(cell(i, j)));
            if (out.write(reinterpret_cast<const char*>(row), sizeof(row)) != sizeof(row)) throw std::runtime_error("Cannot write terrain map.");
        }
    }
};

inline double require(const QJsonObject& entry, const char* name, const char* unit = "") {
    const auto fact = entry[name].toObject();
    if (!fact["value"].isDouble() || fact["unit"].toString() != unit)
        throw std::runtime_error(std::string("Terrain requires a numeric ") + name + (*unit ? std::string(" in ") + unit : ""));
    return fact["value"].toDouble();
}

inline Source fromPrinted(const QJsonArray& bodies, const QJsonObject& body) {
    using climate::printedValue;
    using namespace surface::relief;
    const QString id = body["id"].toString(), kind = body["kind"].toString();
    const auto material = printedValue(body, "class").toString();
    if ((kind != "planet" && kind != "moon") || (material != "rock" && material != "ice and rock"))
        throw std::runtime_error("Terrain requires a rocky or icy planet or moon.");
    if (!stars::standpoint::hasGround(stars::standpoint::fromPrinted(body)))
        throw std::runtime_error("Terrain requires known ground.");
    if (require(body, "sea") != 0) throw std::runtime_error("Terrain requires a dry surface (sea = 0).");
    auto star = climate::printedBody(bodies, body["parent"].toString());
    if (kind == "moon" && star["kind"] == "planet") star = climate::printedBody(bodies, star["parent"].toString());
    const auto seed = star["seed"].toInteger(-1);
    if (star["kind"] != "star" || seed < 0) throw std::runtime_error("Terrain requires a host star with an integer seed in [0, 2^63).");
    const double age = require(star, "age", "Gyr"), radius = require(body, "radius", "earth") * stars::physics::earthRadius;
    const double gravity = require(body, "gravity", "m/s2"), kelvin = require(body, "balance", "K"), ice = require(body, "ice");
    const auto air = printedValue(body, "air").toString();
    if (age < 0 || !std::isfinite(radius) || radius <= 0 || gravity <= 0 || kelvin < 0 || ice < 0 || ice > 1)
        throw std::runtime_error("Terrain requires positive radius and gravity, nonnegative age and temperature, and an ice fraction in [0, 1].");
    if (air != "lost" && air != "frozen" && air != "can stay") throw std::runtime_error("Terrain requires the air retention state.");
    const bool icy = icySurface(material.toStdString(), ice, kelvin);
    Shape shape(Odds{bodySeed(uint64_t(seed), id.toStdString())}, air == "can stay", icy, age);
    const double limit = shape.limitM(radius, gravity);
    const QString model = "dry-v1";
    QJsonObject meta{{"model", model}, {"seed", QString::number(seed)}, {"body", id}, {"ageGyr", age},
                     {"radiusM", radius}, {"gravityMS2", gravity}, {"material", icy ? "ice" : "rock"}, {"holdsAir", shape.air},
                     {"frame", "body-fixed"}, {"datum", "reference sphere"}, {"unit", "m"}, {"limitM", limit}};
    const auto key = QCryptographicHash::hash(QJsonDocument(meta).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
    meta["id"] = model + "-" + QString::fromLatin1(key.toHex());
    return {std::move(shape), limit, meta};
}
} // namespace terrain
