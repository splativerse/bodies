// A composition of named frames. The physical system generator has its own
// vocabulary, root and saved worlds. Browse can sample density without creating stars or solving orbits.
#include "scene/scene.h"
#include "space.h"
#include "history.h"
#include "browse.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace graph;
using Names = std::initializer_list<const char*>;

Kinds selected(const Module& m, Names names) {
    Kinds mask = 0;
    for (const auto& k : m.kinds) for (auto name : names) if (k.name == name) mask |= k.bit;
    return mask;
}

// Optional hosts contribute edges only when present. Kinds can be selected
// independently, so allocate a bit locally and use names across modules.
void frame(Module& m, const char* name, Names parents) {
    const auto hosts = selected(m, parents);
    Kinds bit = 1, used = 0;
    for (const auto& k : m.kinds) used |= k.bit;
    while (bit & used) bit <<= 1;
    if (!bit) throw std::invalid_argument("too many frame kinds");
    m.attach({bit, name, {{selected(m, {"scene"}), "", ""}}}, hosts);
    m.rules.push_back({m.there, "", bit, "named frame", [](Ask&) { return 1.; }});
    m.rules.push_back({m.order, "", bit, "order by id", [](Ask&) { return 0.; }});
}

// A reference records a chosen orbital centre. It never moves a frame.
void orbits(Module& m, Names sources, Names centres) {
    auto from = selected(m, sources), to = selected(m, centres);
    if (!from || !to) return;
    m.rules.push_back({"orbits", "", from, "declared orbital centre",
                       [](Ask&) { return Value::nothing("no declared centre"); }, {}, {}, to});
}

void galaxies(Module& m) {
    frame(m, "supercluster", {"frame"});
    frame(m, "galaxy-cluster", {"frame", "supercluster"});
    frame(m, "galaxy-group", {"frame", "supercluster", "galaxy-cluster"});
    frame(m, "galaxy", {"frame", "supercluster", "galaxy-cluster", "galaxy-group"});
    frame(m, "galaxy-region", {"galaxy"});
    frame(m, "star-cluster", {"frame", "galaxy", "galaxy-region"});
    const auto unknown = [](Ask&) { return Value::nothing("unspecified"); };
    m.rules.push_back({"morphology", "", selected(m, {"galaxy"}), "galaxy morphology", unknown});
    m.rules.push_back({"component", "", selected(m, {"galaxy-region"}), "structural role", unknown});
}

void systems(Module& m) {
    frame(m, "system", {"frame", "galaxy", "star-cluster"});
    frame(m, "barycenter", {"system"});
    frame(m, "cloud", {"frame", "galaxy", "star-cluster", "system"});
}

void stars(Module& m) {
    frame(m, "star", {"frame", "galaxy", "star-cluster", "system"});
    orbits(m, {"star"}, {"barycenter"});
}

void planets(Module& m) {
    frame(m, "planet", {"frame", "galaxy", "star-cluster", "system", "star"});
    frame(m, "moon", {"planet"});
    orbits(m, {"planet"}, {"star", "barycenter"});
    orbits(m, {"moon"}, {"planet"});
}

void debris(Module& m) {
    frame(m, "belt", {"frame", "system", "star"});
    frame(m, "asteroid", {"frame", "system", "star", "belt"});
    frame(m, "ring", {"frame", "planet", "moon", "asteroid"});
    frame(m, "fragment", {"frame", "ring", "belt"});
    orbits(m, {"belt", "asteroid"}, {"star", "barycenter"});
    orbits(m, {"ring", "fragment"}, {"planet", "moon", "asteroid"});
}

struct Extension { const char* name; void (*install)(Module&); bool hostsScenes = true; };
constexpr Extension modules[] = {{"galaxies", galaxies}, {"systems", systems}, {"stars", stars},
                                 {"planets", planets}, {"debris", debris}, {"history", history::install, false}, {"space", space::install, false}};
} // namespace

int main(int argc, char** argv) try {
    auto m = graph::sceneGraph();
    m.program = "atlas";
    std::set<std::string> requested;
    int first = 1;
    while (first + 1 < argc && std::string(argv[first]) == "--with") {
        requested.insert(argv[first+1]);
        first += 2;
    }
    const bool all = requested.empty();
    for (const auto& module : modules) if (all || requested.erase(module.name)) {
        std::vector<Requirement> needs{{Requirement::Node, "frame"}};
        if (module.hostsScenes) needs.push_back({Requirement::Node, "scene"});
        m.extend(std::string("bodies.") + module.name, needs, module.install);
    }
    if (!requested.empty()) throw std::invalid_argument("unknown module " + *requested.begin());
    if (first < argc && (std::string(argv[first]) == "--move" || std::string(argv[first]) == "--delta")) {
        if (!m.extensions.count("bodies.space")) throw std::invalid_argument("requires space");
        if (first + 7 != argc) throw std::invalid_argument("atlas --move X Y Z DX DY DZ or --delta X Y Z X2 Y2 Z2");
        const auto operation = std::string(argv[first]) == "--move" ? space::move : space::delta;
        std::string result = "[";
        for (int i = 1; i <= 3; ++i) {
            const auto axis = operation(space::parse(argv[first+i]), space::parse(argv[first+i+3]));
            if (i > 1) result += ",";
            result += "\"" + space::address(axis) + "\"";
        }
        std::cout << result << "]\n";
        return 0;
    }
    if (first < argc && (std::string(argv[first]) == "--browse" || std::string(argv[first]) == "--near"))
        return atlas::browse(m, argc - first, argv + first);
    return graph::sceneCommand(std::move(m), argc - first + 1, argv + first - 1);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
