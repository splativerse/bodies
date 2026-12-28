#pragma once
#include "space.h"
#include "galaxy.h"
#include <array>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>

namespace atlas {
using namespace graph;
using Point = std::array<space::Axis, 3>;

inline std::string stringOf(const std::string& s) {
    std::string out = "\"";
    const char* digits = "0123456789abcdef";
    for (unsigned char c : s) {
        if (c < 32) {
            out += "\\u00";
            out += digits[c >> 4];
            out += digits[c & 15];
        } else {
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
    }
    return out + '"';
}

inline double scalar(Graph& g, Entry& e, const std::string& name) {
    if (g.module.rule(e.kind, name)) {
        const auto& v = g.get(e, name);
        if (v.is() && !v.isText && v.list.empty() && std::isfinite(v.number)) return v.number;
    }
    return NAN;
}

inline double span(Graph& g, Entry& e) {
    if (!e.parent && g.module.extensions.count("bodies.space")) return std::ldexp(1., space::periodPower);
    return scalar(g, e, "span");
}

inline std::optional<Point> offset(Graph& g, Entry& e) {
    Point point{};
    const std::string prefix = g.module.kind(e.kind).name == "scene" ? "" : "d";
    // A local scene inherits its parent's frame unless a translation
    // is authored. Partial translations are still incomplete.
    if (prefix.empty() && !e.stated.count("x") && !e.stated.count("y") && !e.stated.count("z"))
        return point;
    for (int i = 0; i < 3; ++i) {
        const double m = scalar(g, e, prefix + "xyz"[i]);
        if (!std::isfinite(m) || std::abs(m) > std::ldexp(1., space::periodPower-1)) return {};
        const auto cell = std::round(m / space::width);
        point[i] = space::canonical(int64_t(cell), m - cell * space::width);
    }
    return point;
}

// Only use a measured centre in this system. Separate binaries in the
// same system or an unplaced centre leave the system's own origin intact.
inline Entry* reference(Graph& g, Entry& focus) {
    if (g.module.kind(focus.kind).name != "system") return nullptr;
    Entry* centre = nullptr;
    for (const auto& child : g.children(focus)) {
        if (g.module.kind(child->kind).name != "star" || !g.there(*child)) continue;
        auto* next = child.get();
        if (g.module.rule(child->kind,"orbits")) {
            const auto& target = g.get(*child,"orbits");
            if (target.is()) {
                next = g.find(target.text);
                if (!next || next->parent != &focus || g.module.kind(next->kind).name != "barycenter" ||
                    !g.there(*next)) return nullptr;
            }
        }
        if (centre && next != centre) return nullptr;
        centre = next;
    }
    return centre && offset(g,*centre) ? centre : nullptr;
}

inline double metres(space::Axis a) { return double(a.cell) * space::width + a.metres; }

struct RangeToFrame {
    Point axes;
    double centre = 0, radius = 0;
};

// Subtract cell indices before converting to metres. Two centres a few
// metres apart can have identical rounded distances across a galaxy.
// |a| - |b| = ((a - b) dot (a + b)) / (|a| + |b|).
inline double compare(const RangeToFrame& a, const RangeToFrame& b) {
    const bool inside = a.centre <= a.radius, other = b.centre <= b.radius;
    if (inside || other) return int(other) - int(inside);
    long double difference = 0;
    for (int i = 0; i < 3; ++i) {
        const auto x = a.axes[i], y = b.axes[i];
        const long double delta = (x.cell - y.cell) * static_cast<long double>(space::width)
                                  + (x.metres - y.metres);
        const long double sum = (x.cell + y.cell) * static_cast<long double>(space::width)
                                + (x.metres + y.metres);
        difference += delta * sum;
    }
    return double(difference / (a.centre + b.centre) - (a.radius - b.radius));
}

// Only the finite named atlas is scanned. Compose frames in cells before
// converting the shortest local displacement to a display distance.
inline Entry& nearest(Graph& g, const std::string& kind, const Point& observer) {
    if (!g.module.extensions.count("bodies.space")) throw std::invalid_argument("requires space");
    Entry* best = nullptr;
    RangeToFrame previous{};
    for (auto* e : g.entries()) {
        if (!e->parent || (kind != "any" && g.module.kind(e->kind).name != kind)) continue;
        Point p{};
        auto* at = e;
        while (at->parent) {
            const auto d = offset(g, *at);
            if (!d) break;
            for (int i = 0; i < 3; ++i) p[i] = space::move(p[i], (*d)[i]);
            at = at->parent;
        }
        if (at->parent) continue;
        RangeToFrame candidate{};
        for (int i = 0; i < 3; ++i) {
            candidate.axes[i] = space::delta(observer[i], p[i]);
            candidate.centre = std::hypot(candidate.centre, metres(candidate.axes[i]));
        }
        candidate.radius = std::max(0., span(g, *e)) / 2;
        const double order = best ? compare(candidate, previous) : -1.;
        if (order < 0 || (order == 0 && std::tie(candidate.radius, e->id) < std::tie(previous.radius, best->id)))
            best = e, previous = candidate;
    }
    if (!best) throw std::invalid_argument("no placed match for " + kind);
    return *best;
}

inline void node(std::ostream& out, Graph& g, Entry& e, const std::optional<Point>& origin = {}) {
    out << R"({"id":)" << stringOf(e.id) << R"(,"kind":)" << stringOf(g.module.kind(e.kind).name);
    const auto width = span(g, e);
    if (width > 0) out << R"(,"span":)" << width;
    if (const auto d = offset(g, e)) {
        out << R"(,"offset":[)" << metres((*d)[0]) << ',' << metres((*d)[1]) << ',' << metres((*d)[2]) << ']';
        if (origin) {
            out << R"(,"relative":[)";
            for (int i = 0; i < 3; ++i)
                out << (i ? "," : "") << metres(space::delta((*origin)[i], (*d)[i]));
            out << ']';
        }
    }
    for (const auto key : {"component", "morphology", "phase", "orbits", "asset"}) {
        if (!g.module.rule(e.kind, key)) continue;
        const auto& v = g.get(e, key);
        if (v.is() && v.isText) out << ',' << stringOf(key) << ':' << stringOf(v.text);
    }
    const double age = scalar(g, e, "age");
    if (std::isfinite(age)) out << R"(,"ageGyr":)" << age;
    out << '}';
}

// A focus-only density sample. Its components can refer to real children,
// but the tracers themselves never enter the graph or the nearest index.
inline void density(std::ostream& out, Graph& g, Entry& focus) {
    if (g.module.kind(focus.kind).name != "galaxy") return;
    const double radius = span(g,focus)/2;
    if (!(radius > 0)) return;
    std::vector<galaxy::Anchor> arms;
    std::string core;
    size_t visible = 0;
    for (const auto& child : g.children(focus)) {
        if (!g.there(*child)) continue;
        if (++visible > 128) break;
        if (!g.module.rule(child->kind,"component")) continue;
        const auto role = g.get(*child,"component").text;
        if (role == "core") core = child->id;
        if (role != "arm") continue;
        if (const auto d = offset(g,*child)) {
            galaxy::Point p{metres((*d)[0]),metres((*d)[1]),metres((*d)[2])};
            if (std::hypot(p[0],p[1]) > 0 && std::hypot(p[0],p[1],p[2]) <= radius)
                arms.push_back({child->id,p});
        }
    }
    const auto sample = galaxy::sample(g.seed,focus.id,g.get(focus,"morphology").text,radius,arms,core,2048);
    if (sample.points.empty()) return;
    out << R"(,"density":{"model":"galaxy/v1","unit":"m","frame":)" << stringOf(focus.id)
        << R"(,"sampleMedianRadius":)" << sample.medianRadius << R"(,"components":[)";
    for (size_t i=0; i<sample.components.size(); ++i)
        out << (i ? "," : "") << stringOf(sample.components[i]);
    out << R"(],"points":[)" << std::setprecision(6);
    for (size_t i=0; i<sample.points.size(); ++i) {
        const auto& t = sample.points[i];
        out << (i ? ",[" : "[") << t.at[0] << ',' << t.at[1] << ',' << t.at[2] << ',' << t.component << ']';
    }
    out << "]}" << std::setprecision(17);
}

inline int browse(const Module& m, int argc, char** argv) {
    const bool near = std::string(argv[0]) == "--near";
    if (argc != (near ? 5 : 2)) throw std::invalid_argument("use --browse ID or --near KIND X Y Z");
    auto data = fromLines(m, {std::istreambuf_iterator<char>(std::cin), {}});
    if (!data.remarks.empty()) throw std::invalid_argument(data.remarks.front());
    Graph g(m, data.seed, std::move(data.statements), data.kept);
    const std::string id = near ? nearest(g, argv[1], {space::parse(argv[2]), space::parse(argv[3]), space::parse(argv[4])}).id : argv[1];
    std::ostringstream out;
    out << std::setprecision(17) << R"({"path":)" << pathOf(g, id)
        << R"(,"reason":)" << (near ? "\"nearest\"" : "\"selected\"");
    auto& focus = *g.find(id);
    out << R"(,"focus":)";
    node(out, g, focus);
    std::optional<Point> origin;
    if (auto* centre = reference(g,focus)) {
        origin = offset(g,*centre);
        out << R"(,"reference":)";
        node(out,g,*centre);
    }
    out << R"(,"spans":[)";
    std::vector<Entry*> route;
    for (auto* e = &focus; e; e = e->parent) route.push_back(e);
    for (auto it = route.rbegin(); it != route.rend(); ++it) {
        if (it != route.rbegin()) out << ',';
        const auto width = span(g, **it);
        if (width > 0) out << width;
        else out << "null";
    }
    out << ']';
    const auto list = [&](Entry& parent, const std::string& key, Entry* skip) {
        out << ',' << stringOf(key) << ":[";
        size_t count = 0;
        for (const auto& child : g.children(parent)) {
            if (child.get() == skip || !g.there(*child)) continue;
            if (++count > 128) continue;
            if (count > 1) out << ',';
            node(out, g, *child, skip ? std::nullopt : origin);
        }
        out << "]," << stringOf(key + "Count") << ':' << count;
    };
    list(focus, "children", nullptr);
    density(out,g,focus);
    if (focus.parent) list(*focus.parent, "siblings", &focus);
    std::cout << out.str() << "}\n";
    return 0;
}
} // namespace atlas
