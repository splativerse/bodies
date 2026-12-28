#include "biosphere.h"
#include "stars.h"
#include "../climate/climate.h"
#include <life/occurrence.h>
#include <cmath>

namespace stars {
namespace {
using graph::Ask, graph::Value;

bool scalar(const Value& v) {
    return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number);
}

// A conservative global screen for the current terrestrial scenario. It
// cannot decide whether any particular coast supports a local population.
Value eligible(Ask& a) {
    const auto& ground = a.value("ground");
    if (ground.text == "no") return a.say("No exposed ground"), 0.;
    if (ground.text != "yes") return Value::nothing("Unknown ground state");
    const auto& liquid = a.value("sea-of");
    if (liquid.text == "methane" || liquid.text == "ammonia") return a.say("Requires water"), 0.;
    const auto& sea = a.value("sea");
    if (!scalar(sea) || sea.number < 0 || sea.number > 1) return Value::nothing("Unknown sea coverage");
    if (sea.number == 0 || sea.number == 1) return a.say("Need both exposed land and a sea"), 0.;
    if (liquid.text != "water") return Value::nothing("Unknown sea material");
    const auto& settled = a.value("settled");
    if (settled.text != "yes") return Value::nothing("No converged climate for this world");
    const auto& pressure = a.value("climate-pressure");
    const auto& temperature = a.value("warmth");
    if (!scalar(pressure) || pressure.number < 0 || !scalar(temperature) || temperature.number <= 0)
        return Value::nothing("Need modeled surface pressure and temperature");
    const auto state = climate::water.at(temperature.number,pressure.number * 1e5);
    // Generated classes cover light alone or seasonal thaw. They do not
    // independently measure this mean. A host assertion is separate evidence.
    if (a.stated("water")) {
        const auto& water = a.value("water").text;
        if (water != "may be liquid" && water != "frozen" && water != "boils away")
            return Value::nothing("Unknown supplied water class");
        if ((water == "frozen" && state != climate::Substance::Solid) ||
            (water == "boils away" && state != climate::Substance::Gas))
            return Value::nothing("Supplied water class conflicts with the mean climate");
    }
    if (a.stated("sea-phase")) {
        const auto& phase = a.value("sea-phase").text;
        if (phase != "solid" && phase != "liquid") return Value::nothing("Unknown supplied sea-phase");
        if (state != (phase == "liquid" ? climate::Substance::Liquid : climate::Substance::Solid))
            return Value::nothing("Supplied sea-phase conflicts with the mean climate");
    }
    if (state != climate::Substance::Liquid) return a.say("Water unstable as liquid at the global mean"), 0.;
    a.say("Liquid water at annual mean sea-level temperature and climate pressure with partial sea coverage");
    return 1.;
}
} // namespace

const graph::Module& withBiosphere() {
    static const auto profile = [] {
        graph::Module m = systems();
        using R = graph::Requirement;
        m.extend("bodies.biosphere.inputs",{{R::Edge,"star","planet"},{R::Property,"star","age","Gyr"},
            {R::Property,"planet","ground"},{R::Property,"planet","sea"},{R::Property,"planet","sea-of"},
            {R::Property,"planet","water"},{R::Property,"planet","sea-phase"},
            {R::Property,"planet","settled"},{R::Property,"planet","climate-pressure","bar"},
            {R::Property,"planet","warmth","K"}},[](graph::Module& host) {
            host.rules.push_back({"biosphere-world","",Planet,"Planet identifier within the generated system",
                [](Ask& a){return a.self().id;},{},"biosphere"});
            host.rules.push_back({"biosphere-key","",Planet,"Full generator key as decimal text",
                [](Ask& a){return std::to_string(a.self().seed);},{},"biosphere"});
            host.rules.push_back({"biosphere-age","Gyr",Planet,"Host age assuming coeval planet formation",
                [](Ask& a){return a.rootValue("age");},{},"biosphere"});
            host.rules.push_back({"biosphere-eligible","",Planet,
                "Partial water sea and exposed land with stable liquid at converged mean climate conditions",
                eligible,{},"biosphere"});
        });
        life::registerOccurrence(m,{"star","planet","biosphere-world","biosphere-key",
                                   "biosphere-eligible","biosphere-age","biosphere"},
                                 {.fraction=.5, .minimumAgeGyr=.5});
        for (const auto* key : {"biosphere","biosphere-eligible","biosphere-age","biosphere-draw",
                                "biosphere-reason","biosphere-revision","biosphere-fraction","biosphere-min-age",
                                "biosphere-key","climate-pressure"})
            m.tells.push_back(key);
        return m;
    }();
    return profile;
}
} // namespace stars
