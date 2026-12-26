#include "frames.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace frames {
using namespace places;
using graph::Entry, graph::Graph, graph::Value, graph::Sample;
using stars::Star, stars::Planet, stars::Moon;
namespace {
constexpr double earth = 6371000., au = 149597870700., degree = pi / 180;
constexpr auto bodies = Star | Planet | Moon;

void addScenes(graph::Module& m) {
    m.attach({Scene, "scene"}, bodies | Scene);
    const auto hidden = [](Graph&, Entry&) { return false; };
    // The system's presence and sibling order columns also apply to named children.
    m.rules.push_back({m.there, "", Scene, "explicit scene", [](graph::Ask&) { return 1.; }, hidden});
    m.rules.push_back({m.order, "au", Scene, "named scenes sort together", [](graph::Ask&) { return 0.; }, hidden});
    for (const auto name : {"asset", "generator", "latitude", "longitude", "height", "x", "y", "z"}) {
        const std::string key = name;
        const auto unit = key == "asset" || key == "generator" ? "" : key == "latitude" || key == "longitude" ? "degree" : "m";
        m.rules.push_back({key, unit, Scene, "declared by the scene", [](graph::Ask&) { return Value::nothing("unspecified"); },
                           [key](Graph&, Entry& e) { return e.stated.count(key) != 0; }});
    }
    m.ranges["latitude"] = {-90, 90};
    m.ranges["longitude"] = {-180, 180};
    const auto checkBody = m.check;
    m.check = [checkBody](Graph& g, Entry& e, auto& out) {
        if (e.kind != Scene) checkBody(g, e, out);
    };
}

graph::Module withScenes() {
    auto m = stars::systems();
    m.program = "sample";
    using R = graph::Requirement;
    m.extend("bodies.scenes", {
        {R::Node, "star"}, {R::Edge, "star", "planet"}, {R::Edge, "planet", "moon"},
        {R::Property, "planet", "radius", "earth"}, {R::Property, "moon", "radius", "earth"}
    }, addScenes);
    return m;
}

double number(Graph& g, Entry& e, const char* property) {
    const auto& v = g.get(e, property);
    if (!v.is() || v.isText || !v.list.empty() || !std::isfinite(v.number))
        throw std::invalid_argument(e.id + " needs " + property);
    return v.number;
}

struct Axes {
    Vec x{1,0,0}, y{0,1,0}, z{0,0,1};
    Vec out(const Vec& v) const { return x * v[0] + y * v[1] + z * v[2]; }
    Vec in(const Vec& v) const { return {dot(v,x), dot(v,y), dot(v,z)}; }
};

struct Anchor {
    Vec offset;
    Axes axes;
};
Anchor anchor(Graph& g, Entry& e) {
    const auto has = [&](const char* key) { return e.stated.count(key) != 0; };
    const auto get = [&](const char* key) { return number(g, e, key); };
    const auto& source = g.get(e, has("asset") ? "asset" : "generator");
    if (has("asset") == has("generator") || !source.isText || source.text.empty())
        throw std::invalid_argument(e.id + " needs one asset or generator id");
    constexpr auto letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (source.text.find_first_of(letters) != 0 ||
        source.text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-") != std::string::npos ||
        source.text.find("..") != std::string::npos)
        throw std::invalid_argument(e.id + " has an invalid source id");
    const auto geographic = has("latitude") || has("longitude") || has("height");
    if (!geographic) return {{get("x"), get("y"), get("z")}, {}};
    if (has("x") || has("y") || has("z") || !(e.parent->kind & (Planet | Moon)))
        throw std::invalid_argument(e.id + " needs one coordinate system and a planet or moon for latitude");
    const double lat = get("latitude") * degree, lon = get("longitude") * degree;
    const double radius = number(g, *e.parent, "radius") * earth + get("height");
    if (!(radius > 0)) throw std::invalid_argument(e.id + " is at or beyond the centre");
    const Vec up{std::cos(lat)*std::sin(lon), std::sin(lat), std::cos(lat)*std::cos(lon)};
    const Vec east{std::cos(lon), 0, -std::sin(lon)};
    return {up * radius, {east, up, cross(east, up)}};
}

// At zero use the same orbit and noon meridian as looks/sky.cpp. Advance the
// mean anomaly, solving E - e sin E = M on a bounded monotone interval.
Path orbit(Graph& g, Entry& body, double seconds) {
    Path p;
    p.size = number(g, body, "orbit") * au;
    p.eccentricity = std::clamp(number(g, body, "eccentricity"), 0., .99);
    p.lean = number(g, body, "inclination") * degree;
    invent(p, body.id);
    if (seconds) {
        const auto period = number(g, body, "period") * 86400;
        const auto mean = p.place - p.eccentricity * std::sin(p.place) + 2*pi * (std::remainder(seconds, period) / period);
        double lo = mean - 1, hi = mean + 1;
        for (int i = 0; i < 56; ++i) {
            const double mid = (lo + hi) / 2;
            if (mid - p.eccentricity * std::sin(mid) < mean) lo = mid;
            else hi = mid;
        }
        p.place = (lo + hi) / 2;
    }
    return p;
}

// Axes in the system. Translation is kept separate so two nearby objects
// never have to subtract their positions measured from the star.
Axes axes(Graph& g, Entry& e, double seconds) {
    if (e.kind == Star) return {};
    if (e.kind == Scene) {
        const auto parent = axes(g, *e.parent, seconds);
        const auto a = anchor(g, e).axes;
        return {parent.out(a.x), parent.out(a.y), parent.out(a.z)};
    }
    const auto path = orbit(g, e, 0);
    Vec sun = path.body() * -1;
    if (e.kind == Moon) sun = sun - orbit(g, *e.parent, 0).body();
    sun = unit(sun);
    const auto pole = axisOf(path, number(g, e, "tilt") * degree);
    const auto side = sun - pole * dot(sun, pole);
    if (length(side) < 1e-9) throw std::invalid_argument(e.id + " has no noon meridian");
    const auto z = unit(side), x = cross(pole, z);
    if (!seconds) return {x, pole, z};
    const auto day = number(g, e, "day") * 3600;
    const auto angle = 2*pi * (std::remainder(seconds, day) / day);
    const auto forward = z * std::cos(angle) + x * std::sin(angle);
    return {cross(pole, forward), pole, forward};
}

Value vector(const Vec& v) { return std::vector<double>(v.begin(), v.end()); }
Vec xyz(const Value& v) { return {v.list.at(0), v.list.at(1), v.list.at(2)}; }

Value offset(Sample& s, Entry& target) {
    auto& g = s.graph;
    const auto t = s.point.seconds;
    const auto path = [](Entry& e) {
        std::vector<Entry*> out;
        for (auto p = &e; p; p = p->parent) out.push_back(p);
        return out;
    };
    auto from = path(s.frame), to = path(target);
    while (!from.empty() && !to.empty() && from.back() == to.back()) {
        from.pop_back();
        to.pop_back();
    }
    const auto edge = [&](Entry& e) {
        if (e.kind == Scene) return axes(g, *e.parent, t).out(anchor(g,e).offset);
        return orbit(g, e, t).body();
    };
    Vec delta{};
    for (auto p : to) delta = delta + edge(*p);
    for (auto p : from) delta = delta - edge(*p);
    return vector(axes(g, s.frame, t).in(delta) - s.point.metres);
}
} // namespace

const graph::Module& world() {
    static const auto module = withScenes();
    return module;
}

void validate(Graph& g, const std::string& id) {
    auto* entry = g.find(id);
    if (!entry) throw std::invalid_argument("unknown entry " + id);
    if (!(entry->kind & (bodies | Scene))) throw std::invalid_argument(id + " has no frame");
    for (auto e = entry; e; e = e->parent) {
        if (!g.there(*e)) throw std::invalid_argument("absent entry " + e->id);
        if (e->kind == Scene) anchor(g, *e);
    }
}

void registerProviders(graph::Providers& p) {
    p.add({"bodies.offset", "m", bodies | Scene, offset});
    p.add({"bodies.distance", "m", bodies | Scene, [](Sample& s, Entry& e) {
        const auto v = xyz(s.get(e.id, "bodies.offset"));
        return std::hypot(v[0], v[1], v[2]);
    }});
    p.add({"bodies.height", "m", bodies, [](Sample& s, Entry& e) {
        return s.get(e.id, "bodies.distance").number - earth * number(s.graph, e, "radius");
    }});
    p.add({"bodies.gravity", "m/s2", bodies, [](Sample& s, Entry& e) {
        const auto distance = s.get(e.id, "bodies.distance").number;
        const auto radius = earth * number(s.graph, e, "radius");
        if (distance < radius - 1e-6) return Value::nothing("inside the reference sphere");
        const auto ratio = radius / distance;
        const auto pull = number(s.graph, e, "gravity") * ratio * ratio;
        return vector(xyz(s.get(e.id, "bodies.offset")) * (pull / distance));
    }});
}
} // namespace frames
