#pragma once
#include "../../system/physics.h"
#include "../../system/places.h"
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <queue>
#include <utility>
#include <vector>

namespace debris {
namespace detail {
inline double field(const QJsonObject& object, const char* key, const char* unit = nullptr) {
    const auto row = object[key].toObject();
    const double missing = std::numeric_limits<double>::quiet_NaN();
    if (unit ? row["unit"] != unit : row.contains("unit")) return missing;
    return row["value"].toDouble(missing);
}

// Each interval of size ranks has one representative at its low rank.
// Split the widest interval in log rank first. The left representative
// survives with fewer neighbours. Both rank and orbit remain unchanged.
struct Group {
    qint64 first, weight;
};
inline std::vector<Group> groups(qint64 count, int budget) {
    if (!count) return {};
    std::vector<Group> result{{1,1}};
    if (count == 1) return result;
    result.push_back({2,count-1});
    std::priority_queue<std::pair<double,size_t>> queue;
    const auto offer = [&](size_t i) {
        const auto& g = result[i];
        if (g.weight > 1) queue.emplace(double(g.weight)/g.first,i);
    };
    offer(1);
    while (int(result.size()) < budget && qint64(result.size()) < count) {
        const size_t i = queue.top().second;
        queue.pop();
        auto& left = result[i];
        const auto end = left.first + left.weight;
        const auto mid = std::clamp(qint64(std::sqrt(double(left.first)*end)),left.first+1,end-1);
        left.weight = mid-left.first;
        offer(i);
        result.push_back({mid,end-mid});
        offer(result.size()-1);
    }
    return result;
}

// Truncate the Rayleigh distribution before drawing so there is no pile
// of members at an edge. The graph's mean describes the untruncated law.
inline double spread(double u, double mean, double cap) {
    if (mean == 0) return 0;
    const double retained = -std::expm1(-places::pi/4 * (cap/mean) * (cap/mean));
    return mean*std::sqrt(-4/places::pi*std::log1p(-u*retained));
}

inline QJsonArray xyz(const places::Vec& v) { return {v[0],v[1],v[2]}; }

inline QJsonObject member(const QString& id, const QString& root, double inner, double outer,
                          double eccentricity, double inclination, double starMass, double seconds) {
    using namespace places;
    const auto key = (root + "/" + id).toStdString();
    // A circular draw gives independent uniform angles for the shape.
    Path draw, path;
    invent(draw,key+"/shape");
    const double maxE = std::min(.8,(outer-inner)/(outer+inner));
    const double e = spread(draw.node/(2*pi),eccentricity,maxE);
    path.eccentricity = e;
    path.lean = spread(draw.nearest/(2*pi),inclination,pi/2);
    const double low = inner/(1-e), high = outer/(1+e);
    path.size = low*std::pow(high/low,draw.axis/(2*pi));
    invent(path,key);
    const double days = stars::physics::periodOf(path.size/stars::physics::au,starMass);
    path = advance(path,seconds,days);

    // Differentiate the same Kepler ellipse in the shared orbital basis.
    Path basis = path;
    basis.size = 1;
    basis.eccentricity = 0;
    const double c = std::cos(path.place), s = std::sin(path.place);
    const double period = days*stars::physics::day;
    const auto velocity = (basis.at(0)*(-s) + basis.at(pi/2)*(std::sqrt(1-e*e)*c)) *
                          (2*pi*path.size/(period*(1-e*c)));
    return {{"id",id},{"positionM",xyz(path.body())},{"velocityMps",xyz(velocity)},{"periodS",period}};
}

// A directional measurement uses the same aggregate without drawing members.
inline QJsonObject population(const QJsonObject& belt, const QJsonObject& star, double seconds, std::optional<int> limit) {
    using namespace stars::physics;
    using detail::field;
    const auto fail = [](const char* why) { return QJsonObject{{"refused",why}}; };
    const auto id = belt["id"].toString(), parent = star["id"].toString();
    if (id.isEmpty() || parent.isEmpty() || belt["kind"] != "belt" || star["kind"] != "star" ||
        belt["parent"] != parent) return fail("A belt and its parent star are required.");
    if (!std::isfinite(seconds)) return fail("The epoch must be finite.");
    const qint64 seed = star["seed"].toInteger(-1);
    if (seed < 0) return fail("The parent needs a nonnegative integer seed.");
    const double starMass = field(star,"mass","earth"), mass = field(belt,"mass","earth")*earthMass;
    const double inner = field(belt,"inner","km")*1000, outer = field(belt,"outer","km")*1000;
    const double ice = field(belt,"ice"), largest = field(belt,"largest","m"), count = field(belt,"bodies");
    const double e = field(belt,"eccentricity"), tilt = field(belt,"inclination","degree");
    constexpr double floorM = 1000.;
    if (!(inner > 0 && outer > inner && std::isfinite(outer*outer))) return fail("Expected ordered belt edges in km.");
    if (!(starMass > 0 && periodOf(inner/au,starMass) > 0 && std::isfinite(periodOf(outer/au,starMass)*day)))
        return fail("Expected a positive parent mass in Earth masses and finite orbital periods.");
    if (!(e >= 0 && e < 1 && tilt >= 0 && tilt <= 90)) return fail("Expected mean eccentricity and mean inclination (degree).");
    if (!(ice >= 0 && ice <= 1 && mass >= 0 && std::isfinite(mass)))
        return fail("Expected ice fraction and belt mass in Earth masses.");
    if (!(count >= 0 && count < 9007199254740992. && count == std::floor(count) &&
          largest >= 0 && largest < inner*2 && (largest >= floorM) == (count > 0)))
        return fail("Expected a resolved count and a compatible largest diameter in metres.");
    if (limit && (*limit < 1 || *limit > 1024 || (count > 1 && *limit == 1)))
        return fail("Limit must be 1 to 1024 with room for the largest body and any tail.");

    // Same specific volumes as largestIn in system/rules.cpp. Reserve
    // exactly one largest sphere. Fit the residual mass to the surviving
    // count above 1 km with a differential diameter law proportional to D^-3.
    const double density = 1000/(ice/.92 + (1-ice)/3);
    const double kgPerD3 = pi*density/6, tail = std::max(0.,count-1);
    const double maxD3 = count ? largest*largest*largest : 0;
    double span = 1;
    if (count) {
        const double available = mass/kgPerD3 - maxD3;
        if (available < tail*floorM*floorM*floorM) return fail("Mass cannot support the stated diameters.");
        if (tail) {
            // E[(D/min)^3] = 2 x² / (x+1), x the upper/lower tail diameter ratio.
            const double b = available/(tail*floorM*floorM*floorM);
            span = std::min(largest/floorM, .25*(b+std::sqrt(b)*std::sqrt(b+8)));
        }
    }
    const double extent = 1 - 1/(span*span);
    const double meanSquare = floorM*floorM * (span > 1 ? 2*std::log(span)/extent : 1);
    const double tau = ((count ? largest*largest : 0) + tail*meanSquare)/(4*(outer-inner)*(outer+inner));

    QJsonArray members;
    const QString root = QString::number(seed) + "/" + parent;
    if (limit) for (const auto [rank, weight] : detail::groups(qint64(count),*limit)) {
        const auto name = id + ".d" + QString::number(rank);
        auto item = detail::member(name,root,inner,outer,e,tilt*pi/180,starMass,seconds);
        // Count the tail from its large end. Use the midpoint of each rank.
        const double q = rank == 1 ? 0 : (rank-1.5)/tail;
        item["diameterM"] = rank == 1 ? largest : floorM/std::sqrt(1/(span*span)+extent*q);
        item["weight"] = weight;
        members.append(item);
    }
    return {{"seconds",seconds},{"frame","parent"},{"parent",parent},{"population",qint64(count)},
            {"innerM",inner},{"outerM",outer},{"minDiameterM",floorM},{"massKg",mass},{"densityKgM3",density},
            {"opticalDepth",tau},{"tailMaxDiameterM",tail ? span*floorM : 0.},
            {"method","seeded-kepler-ranks-v1"},
            {"assumptions","Spheres, one largest plus a truncated inverse-square cumulative size law. "
                           "Mean normal geometric optical depth for diameters >=1 km only. No dust or interactions."},
            {"members",members}};
}
} // namespace detail

inline QJsonObject sample(const QJsonObject& belt, const QJsonObject& star, double seconds, int limit = 256) {
    return detail::population(belt,star,seconds,limit);
}
} // namespace debris
