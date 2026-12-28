#include "sea.h"
#include "checks.h"
#include <stdexcept>

using namespace graph;
using checks::check;

int main() {
    Module minimal;
    minimal.kinds = {{1, "planet"}, {2, "moon"}};
    for (auto key : {"ground", "sea-of", "water"})
        minimal.rules.push_back({key, "", 3, "test", [](Ask&) { return Value::nothing("unknown"); }});
    for (auto unit : {"", "km"}) {
        auto m = minimal;
        if (*unit) m.rules.push_back({"sea", unit, 3, "test", [](Ask&) { return 1.; }});
        try {
            stars::material::install(m);
            check(false, "missing or incorrectly dimensioned sea fraction accepted");
        } catch (const std::invalid_argument& ex) {
            check(std::string(ex.what()).find("planet.sea") != std::string::npos, "wrong requirement");
        }
        check(m.extensions.empty() && !m.rule(1, "sea-density"), "partial extension left installed");
    }
    minimal.rules.push_back({"sea", "", 3, "test", [](Ask&) { return 1.; }});
    stars::material::install(minimal);
    check(minimal.rule(1, "sea-phase") && minimal.rule(2, "sea-index"),
          "registration depended on built-in kind bits or other providers");

    Providers p;
    try {
        frames::registerSea(p);
        check(false, "missing surface coverage accepted");
    } catch (const std::invalid_argument&) {}
    // An independent coverage provider supplies different locations on
    // the same partial ocean. No knowledge of the terrain algorithm is needed.
    p.add({"bodies.sea-covered", "", frames::seaHosts, [](Sample& s, Entry&) -> Observation {
        if (s.point.metres[0] < 0) return Observation::absent(Status::Unsupported, "outside coverage");
        return s.point.metres[0];
    }});
    frames::registerSea(p);
    const auto& m = stars::systems();
    const auto data = fromLines(m, R"({"id":"star","candidates":0}
{"id":"test","kind":"planet","orbit":1,"ground":"yes","sea":0.5,"sea-of":"water","water":"may be liquid"})");
    Graph graph(m, data.seed, data.statements);
    const auto at = [&](double x, const char* key) {
        Sample query(graph, p, {"test", {x,0.,0.}});
        return query.get("test", key);
    };
    for (const auto key : {"bodies.sea-density", "bodies.sea-solid-density"})
        check(!at(0, key).is() && !at(.5, key).is(), "dry or ambiguous location acquired a sea reference");
    check(at(1, "bodies.sea-density").number == 998.2, "missing liquid at confirmed wet location");
    check(at(1, "bodies.sea-solid-density").number == 917, "missing companion solid at covered point");
    Sample outside(graph, p, {"test", {-1,0,0}});
    const auto& denied = outside.inspect("test", "bodies.sea-density");
    check(denied.status == Status::Unsupported && denied.value.none == "outside coverage", "lost coverage exclusion");
    Sample wet(graph, p, {"test", {1,0,0}});
    check(wet.inspect("test", "bodies.sea-rms-slope").status == Status::Inapplicable,
          "solid roughness reported for a liquid");
    return checks::bad ? 1 : 0;
}
