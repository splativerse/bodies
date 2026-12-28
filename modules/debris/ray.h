#pragma once
#include "sample.h"

namespace debris {
inline constexpr auto rayProvider = "bodies.debris.ray";
inline constexpr auto rayMethod = "uniform-annulus-v1";

namespace detail {
struct Segment {
    long double near, far;
    bool empty() const { return near >= far; }
    void intersect(long double low, long double high) {
        near = std::max(near,low);
        far = std::min(far,high);
    }
};

// Intersect one finite slab and remove the empty inner cylinder. The
// closest-approach form keeps a grazing chord out of a large quadratic.
inline std::vector<Segment> clip(const places::Vec& p, const places::Vec& d, double inner, double outer,
                                 double halfHeight, std::optional<double> limit) {
    Segment span{0,limit.value_or(std::numeric_limits<double>::infinity())};
    if (span.empty()) return {};
    const auto checked = [&](long double a, long double b) {
        if (a == b && a > 0 && a <= span.far)
            throw std::range_error("Intersection outside reported distance precision.");
        return Segment{std::min(a,b),std::max(a,b)};
    };
    const long double x = p[0], y = p[1], z = p[2], dy = d[1];
    if (dy == 0) {
        if (std::abs(y) >= halfHeight) return {};
    } else {
        const auto vertical = checked((-halfHeight-y)/dy,(halfHeight-y)/dy);
        span.intersect(vertical.near,vertical.far);
    }
    if (span.empty()) return {};
    const auto speed = std::hypot(static_cast<long double>(d[0]),static_cast<long double>(d[2]));
    if (speed == 0) {
        const auto r = std::hypot(x,z);
        if (r < inner || r >= outer) return {};
        return {span};
    }
    const auto dx = d[0]/speed, dz = d[2]/speed;
    const auto closest = -(x*dx+z*dz), offset = std::abs(x*dz-z*dx);
    if (offset >= outer) return {};
    const auto chord = [&](long double r) {
        const auto reach = std::sqrt((r-offset)*(r+offset));
        return checked((closest-reach)/speed,(closest+reach)/speed);
    };
    const auto rim = chord(outer);
    span.intersect(rim.near,rim.far);
    if (span.empty()) return {};
    if (offset >= inner) return {span};
    const auto gap = chord(inner);
    std::vector<Segment> spans;
    if (span.near < gap.near) spans.push_back({span.near,std::min(span.far,gap.near)});
    if (span.far > gap.far) spans.push_back({std::max(span.near,gap.far),span.far});
    return spans;
}
} // namespace detail

// Geometric occultation by the full census above the size cutoff. The belt
// is axisymmetric in its parent's axes. No visual samples enter this integral.
inline QJsonObject ray(const QJsonObject& belt, const QJsonObject& star, double seconds, const places::Vec& origin,
                       places::Vec direction, std::optional<double> maxM = {}) {
    using detail::xyz;
    if (!std::isfinite(seconds) || std::abs(seconds) > 1e12 ||
        (maxM && (!std::isfinite(*maxM) || *maxM < 0)))
        throw std::invalid_argument("Expected seconds within +/-1e12 and a finite nonnegative range.");
    double largest = 0;
    for (int i=0; i<3; ++i) {
        if (!std::isfinite(origin[i]) || !std::isfinite(direction[i]))
            throw std::invalid_argument("Expected finite parent-frame coordinates.");
        largest = std::max(largest,std::abs(direction[i]));
    }
    if (!largest) throw std::invalid_argument("The ray needs a nonzero direction.");
    for (auto& x : direction) x /= largest;
    direction = places::unit(direction);
    QJsonObject out{{"provider",rayProvider},{"method",rayMethod},{"revision","1"},
                    {"id",belt["id"]},{"frame","parent"},{"parent",star["id"]},{"seconds",seconds},
                    {"originM",xyz(origin)},{"direction",xyz(direction)},{"maxM",maxM ? QJsonValue(*maxM) : QJsonValue::Null},
                    {"normal",QJsonArray{0,1,0}},{"halfHeightM",QJsonValue::Null},{"normalOpticalDepth",QJsonValue::Null},
                    {"intervalsM",QJsonValue::Null},{"pathM",QJsonValue::Null},{"opticalDepth",QJsonValue::Null},
                    {"transmission",QJsonValue::Null},{"uncertainty",QJsonValue::Null}};
    const auto unavailable = [&](const char* status, const QString& reason) {
        out["status"] = status;
        out["none"] = reason;
        return out;
    };
    const auto population = detail::population(belt,star,seconds,std::nullopt);
    if (population.contains("refused")) return unavailable("unknown",population["refused"].toString());
    const double inner = population["innerM"].toDouble(), outer = population["outerM"].toDouble();
    const double normal = population["opticalDepth"].toDouble();
    if (!(normal >= 0 && std::isfinite(normal))) return unavailable("unsupported","Normal depth outside numeric range.");
    out["normalOpticalDepth"] = normal;
    for (const auto key : {"innerM","outerM","population","minDiameterM"}) out[key] = population[key];
    out["origin"] = population["method"];
    out["note"] = "Uniform annulus matching thin-orbit height variance. Geometric Poisson transmission for bodies "
                  "at least 1 km across. No dust, scattering, spectral extinction or individual encounters.";
    const double tilt = detail::field(belt,"inclination","degree");
    out["meanInclinationDeg"] = tilt;
    const double mean = tilt * places::pi/180;
    // E[i^2]=4 mean^2/pi for the parent Rayleigh law. E[sin^2(phase)]=1/2.
    // A uniform slab has E[y^2]=H^2/3. Average r^2 uniformly over annular area.
    const double h = std::hypot(inner,outer) * std::sqrt(3/places::pi) * mean;
    if (!(mean <= .15 && h > 0 && std::isfinite(h))) {
        if (normal > 0) return unavailable("unsupported","The profile requires a positive mean inclination up to 0.15 rad.");
        // An empty census still gives zero regardless of unresolved thickness.
        out["status"] = "available";
        out["opticalDepth"] = 0.;
        out["transmission"] = 1.;
        return out;
    }
    out["halfHeightM"] = h;
    QJsonArray intervals;
    long double path = 0;
    std::vector<detail::Segment> pieces;
    try {
        pieces = detail::clip(origin,direction,inner,outer,h,maxM);
    } catch (const std::range_error& error) {
        return unavailable("unsupported",error.what());
    }
    for (const auto piece : pieces) {
        const double low = double(piece.near), high = double(piece.far);
        if (!(low < high && std::isfinite(high)))
            return unavailable("unsupported","Intersection outside reported distance precision.");
        intervals.append(QJsonArray{low,high});
        path += piece.far-piece.near;
    }
    const double tau = double(normal*path/(2.L*h));
    if (!std::isfinite(tau) || !std::isfinite(double(path))) return unavailable("unsupported","Path outside numeric range.");
    out["intervalsM"] = intervals;
    out["pathM"] = double(path);
    out["opticalDepth"] = tau;
    out["transmission"] = std::exp(-tau);
    out["status"] = "available";
    return out;
}
} // namespace debris
