#pragma once
#include <sample.h>
#include <cmath>
#include <algorithm>

namespace regolith {

// Project the body's reference gravity onto the surveyed plane. No assumed
// depth, density or friction. A mobile layer is a separate observation.
inline void registerLoads(graph::Module& module, graph::Providers& providers, graph::Kinds hosts) {
    using namespace graph;
    const auto require = [&](const char* name, const char* unit) {
        const auto* source = providers.find(name);
        if (!source || (source->kinds & hosts) != hosts || !source->footprints || source->unit != unit)
            throw std::invalid_argument(std::string("Slope loads require ") + name + " in the survey footprint");
    };
    require("bodies.site-grade", "1");
    require("bodies.interface-phase", "");
    const auto source = module.extensions.find("bodies.surface.interface");
    if (source == module.extensions.end())
        throw std::invalid_argument("Slope loads require a surveyed interface");
    auto needs = source->second;
    for (auto kind : {"planet","moon"}) {
        if (std::none_of(needs.begin(), needs.end(), [kind](const auto& r) {
            return r.type == Requirement::Property && r.kind == kind &&
                   r.name == "gravity" && r.unit == "m/s2";
        })) needs.push_back({Requirement::Property,kind,"gravity","m/s2"});
    }
    module.extend("bodies.surface.slope-load",needs,[](auto&){});
    for (bool normal : {false,true}) {
        const auto name = normal ? "bodies.slope-normal" : "bodies.slope-downhill";
        providers.add({name,"m/s2",hosts,[normal](Sample& s, Entry& e) -> Observation {
            const auto& phase = s.inspect(e.id,"bodies.interface-phase");
            if (!phase.value.is()) return phase;
            if (phase.value.text != "solid")
                return Observation::absent(Status::Inapplicable,"Requires a solid surface");
            const auto& grade = s.inspect(e.id,"bodies.site-grade");
            if (!grade.value.is()) return grade;
            const auto& g = s.graph.get(e,"gravity");
            const auto numeric = [](const Value& v) {
                return v.is() && !v.isText && v.list.empty() && std::isfinite(v.number) && v.number >= 0;
            };
            if (!numeric(g) || !numeric(grade.value))
                return Observation::absent(Status::Unknown,"Requires nonnegative reference gravity and grade");
            const double slope = grade.value.number;
            const double length = std::hypot(1.,slope);
            Observation result = g.number * (normal ? 1./length : slope/length);
            result.resolutionM = grade.resolutionM;
            result.validity = grade.validity + " Reference gravity on the surveyed plane. "
                              "Excludes rotation and local gravity variations. Surface strength unknown.";
            return result;
        },true,true,"1",normal ? "Gravity component into the slope" : "Gravity component along the slope"});
    }
}
} // namespace regolith
