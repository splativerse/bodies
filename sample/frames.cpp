#include "frames.h"
#include "../system/physics.h"
#include "../system/envelope.h"
#include "sea.h"
#include "column.h"
#include "ice_reference.h"
#include "scene/scene.h"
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
    graph::attachScenes(m, Scene, bodies, "au");
    for (const std::string key : {"latitude", "longitude", "height"}) {
        const auto unit = key == "height" ? "m" : "degree";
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

graph::Module withScenes(graph::Module m) {
    m.program = "sample";
    using R = graph::Requirement;
    m.extend("bodies.scenes", {
        {R::Node, "star"}, {R::Edge, "star", "planet"}, {R::Edge, "planet", "moon"},
        {R::Property, "planet", "radius", "earth"}, {R::Property, "moon", "radius", "earth"}
    }, addScenes);
    // A scene ID can be reused at another point in the same catalogue.
    m.extend("bodies.sample.geographic-anchor", {
        {R::Property, "scene", "latitude", "degree"}, {R::Property, "scene", "longitude", "degree"},
        {R::Property, "scene", "height", "m"}
    }, [](auto&) {});
    // Discover which point sources to query independently of any viewer.
    m.extend("bodies.sample.irradiance", {
        {R::Node, "star"}, {R::Property, "star", "luminosity", "sun"},
        {R::Property, "star", "radius", "earth"}
    }, [](auto&) {});
    return m;
}

double number(Graph& g, Entry& e, const char* property) {
    const auto& v = g.get(e, property);
    if (!v.is()) throw Unavailable(graph::Status::Unknown, e.id + " needs " + property + ": " + v.none);
    if (v.isText || !v.list.empty() || !std::isfinite(v.number))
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
    graph::sceneSource(g, e);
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
    for (const auto key : {"place","axis","to-nearest","ahead"})
        if (body.stated.count(key)) throw Unavailable(graph::Status::Unsupported, body.id + " has an unsupported stated frame " + key);
    Path p;
    p.size = number(g, body, "orbit") * au;
    if (body.kind == Star)
        return advance(circular(p.size, number(g,body,"binary-phase")), seconds, number(g,body,"period"));
    p.eccentricity = std::clamp(number(g, body, "eccentricity"), 0., .99);
    p.lean = number(g, body, "inclination") * degree;
    invent(p, body.id);
    return advance(p, seconds, seconds ? number(g, body, "period") : 0);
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
    const auto pole = axisOf(path, number(g, e, "tilt") * degree);
    const auto axes = surfaceAxes(pole, sun, seconds, seconds ? number(g, e, "day") : 0);
    return {axes[0], axes[1], axes[2]};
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
    // Rigid attachments share the motion of their common ancestor.
    // No orbital position or rotation period is needed inside that frame.
    const auto local = [](const auto& chain) {
        return std::all_of(chain.begin(),chain.end(),[](auto* e) { return e->kind == Scene; });
    };
    if (local(from) && local(to)) {
        Vec point{};
        for (auto* e : to) {
            const auto a = anchor(g,*e);
            point = a.offset + a.axes.out(point);
        }
        for (auto i = from.rbegin(); i != from.rend(); ++i) {
            const auto a = anchor(g,**i);
            point = a.axes.in(point - a.offset);
        }
        return vector(point - s.point.metres);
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

places::Path planetaryOrbit(Graph& g, Entry& planet, double seconds) {
    if (planet.kind != Planet || !planet.parent || planet.parent->kind != Star)
        throw Unavailable(graph::Status::Unsupported,"Requires a direct circumstellar orbit");
    return orbit(g,planet,seconds);
}

graph::Module world(graph::Module base) { return withScenes(std::move(base)); }

const graph::Module& world() {
    static const auto module = withScenes(stars::systems());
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

graph::Observation radialSite(Sample& s, Entry& body) {
    using graph::Observation, graph::Status;
    // Attached frames share their host's motion at every epoch. Compose only
    // their local transforms, never subtract positions measured from the star.
    auto point = s.point.metres;
    Entry* meridian = nullptr;
    for (auto* e = &s.frame; e != &body; e = e->parent) {
        if (!e || e->kind != Scene)
            return Observation::absent(Status::Inapplicable, "requires this body or an attached scene as the frame");
        const auto a = anchor(s.graph, *e);
        if (e->stated.count("latitude") && point[0] == 0 && point[2] == 0 &&
            point[1] > -dot(a.offset, a.axes.y)) meridian = e;
        point = a.offset + a.axes.out(point);
    }
    const auto [x,y,z] = point;
    const auto horizontal = std::hypot(x,z), distance = std::hypot(horizontal,y);
    if (!std::isfinite(distance) || distance <= 1e-6)
        return Observation::absent(Status::Unsupported, "no stable radial direction at this distance from the centre");
    // A geographic anchor specifies an exact meridian even at the poles.
    // Preserve it and the authored decimals for moves along the same ray.
    if (meridian)
        return std::vector<double>{number(s.graph,*meridian,"latitude"), number(s.graph,*meridian,"longitude")};
    return std::vector<double>{std::atan2(y,horizontal) / degree, horizontal ? std::atan2(x,z) / degree : 0.};
}

void registerProviders(graph::Providers& p) {
    p.add({"bodies.offset", "m", bodies | Scene, offset, false, false, "1", "Frame transform at the requested epoch"});
    p.add({"bodies.distance", "m", bodies | Scene, [](Sample& s, Entry& e) {
        const auto v = xyz(s.get(e.id, "bodies.offset"));
        return std::hypot(v[0], v[1], v[2]);
    }, false, false, "1", "Euclidean distance to the target origin"});
    p.add({"bodies.height", "m", bodies, [](Sample& s, Entry& e) {
        return s.get(e.id, "bodies.distance").number - earth * number(s.graph, e, "radius");
    }, false, false, "1", "Radial height above the reference sphere"});
    p.add({"bodies.gravity", "m/s2", bodies, [](Sample& s, Entry& e) -> graph::Observation {
        const auto distance = s.get(e.id, "bodies.distance").number;
        const auto radius = earth * number(s.graph, e, "radius");
        if (distance < radius - 1e-6) return graph::Observation::absent(graph::Status::Inapplicable, "inside the reference sphere");
        const auto ratio = radius / distance;
        const auto pull = number(s.graph, e, "gravity") * ratio * ratio;
        return vector(xyz(s.get(e.id, "bodies.offset")) * (pull / distance));
    }, false, false, "1", "Exterior inverse-square acceleration"});
    p.add({"bodies.irradiance", "W/m2", Star, [](Sample& s, Entry& e) -> graph::Observation {
        const auto distance = s.get(e.id, "bodies.distance").number;
        if (distance <= earth * number(s.graph, e, "radius"))
            return graph::Observation::absent(graph::Status::Inapplicable, "at or inside the stellar photosphere");
        const auto flux = stars::physics::lightEarth(number(s.graph,e,"luminosity"), distance / au);
        return stars::physics::solarFlux * flux;
    }, false, false, "1", "Normal irradiance without attenuation"});
    p.add({"bodies.sea-covered", "", seaHosts, uniformSea, false, false, "1", "Projection onto uniform whole-body coverage"});
    registerSea(p);
    column::install(p);
    ice_reference::install(p);
    for (const auto& field : stars::envelope::fields) {
        p.add({std::string("bodies.") + field.key, field.unit, Planet | Moon, [field](Sample& s, Entry& e) {
            if (s.graph.get(e,"ground").text == "yes")
                return graph::Observation::absent(graph::Status::Inapplicable, "the target has exposed ground");
            if (s.graph.get(e,"envelope-level").text != "visible-proxy" ||
                s.graph.get(e,"ground").text != "no" || s.graph.get(e,"air").text != "hydrogen")
                return graph::Observation::absent(graph::Status::Unknown, "no reference envelope layer");
            graph::Observation out = s.graph.get(e,field.key);
            out.validity = "Global reference layer at the bulk radius. Local weather and pressure are unknown.";
            return out;
        }, false, false, "1", field.method});
    }
}
} // namespace frames
