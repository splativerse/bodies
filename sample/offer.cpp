// A deliberately artificial test module. The threshold and coin flip exercise
// registration and independence, and have no astronomical interpretation.
#include "frames.h"
#include "checks.h"

using namespace graph;
using checks::check;
constexpr Kinds Cloud = 64;

static void dust(Module& m) {
    m.rules.push_back({"dust-count", "", stars::Star, "test one candidate", [](Ask&) { return 1.; }});
    m.offer({Cloud, "dust"}, stars::Star, "dust-count", "dust");
    m.rules.push_back({m.there, "", Cloud, "test eligibility before a draw", [](Ask& a) -> Value {
        if (a.up("age") > 1) return Value::nothing("outside the test age");
        return a.dice() < .5 ? Value(1.) : Value::nothing("test draw");
    }});
    m.rules.push_back({m.order, "au", Cloud, "test distance", [](Ask&) { return 2.; }});
}

int main() {
    auto module = frames::world();
    module.extend("test.dust", {{Requirement::Property, "star", "age", "Gyr"}}, dust);
    int appeared = 0;
    for (uint64_t seed = 1; seed <= 16; ++seed) {
        const auto young = fromLines(module, R"({"id":"star","age":0.1})");
        Graph before(frames::world(), seed, young.statements);
        Graph after(module, seed, young.statements);
        auto candidate = after.find("dust1");
        check(candidate && candidate->parent == &after.root(), "missing candidate");
        if (!candidate) return 1;
        const bool exists = after.there(*candidate);
        appeared += exists;
        for (auto entry : before.entries()) {
            auto same = after.find(entry->id);
            check(same && after.there(*same), "existing entry moved");
            if (!same) return 1;
            for (const auto key : {"mass", "orbit", "place"}) if (before.module.rule(entry->kind, key))
                check(before.get(*entry, key).same(after.get(*same, key)), "changed " + entry->id + "." + key);
        }
        Graph again(module, seed, young.statements);
        again.entries();
        check(again.there(*again.find("dust1")) == exists, "draw depends on query order");
    }
    check(appeared > 0 && appeared < 16, "missing outcome of test draw");
    const auto old = fromLines(module, R"({"id":"star","age":2})");
    Graph outside(module, 1, old.statements);
    const auto& why = outside.get(*outside.find("dust1"), module.there);
    check(why.none == "outside the test age" && why.origin == Origin::Follows, "drew before checking age");
    Graph kept(module, 1, old.statements, "example");
    check(!kept.find("dust1"), "changed a kept system");
    return checks::bad != 0;
}
