#pragma once
#include <sample.h>
#include <cmath>
#include <functional>
#include <optional>

namespace regolith {

// A host can keep an alternative direct survey. Return nullopt to use
// the inventory, or an observation (including absence) for a direct reading.
using DirectSurvey = std::function<std::optional<graph::Observation>(
    graph::Sample&, graph::Entry&, const char*)>;

inline void registerInventory(graph::Module& m, graph::Providers& p, graph::Kinds hosts,
                              const std::vector<graph::Requirement>& needs = {},
                              DirectSurvey direct = {}) {
    using namespace graph;
    for (auto [name,unit] : {std::pair{"bodies.loose-mass-area","kg/m2"},
                            {"bodies.loose-bulk-density","kg/m3"}, {"bodies.loose-cohesion","Pa"}}) {
        const auto* rule = p.find(name);
        if (!rule || rule->unit != unit || !rule->footprints || !rule->acceptsResolution ||
            (rule->kinds & hosts) != hosts)
            throw std::invalid_argument(std::string("Loose inventory requires compatible ") + name);
    }
    m.extend("bodies.surface.loose-inventory",needs,[](auto&){});
    for (bool depth : {true,false}) {
        const auto field = depth ? "loose-depth" : "loose-resistance";
        p.add({std::string("bodies.")+field,depth ? "m" : "m/s2",hosts,
               [depth,field,direct](Sample& s,Entry& e) -> Observation {
            if (direct) {
                if (auto reading = direct(s,e,field)) return *reading;
            }
            const auto valid = [&](const Observation& o) {
                return !o.value.isText && o.value.list.empty() && std::isfinite(o.value.number) &&
                       o.value.number >= 0 && s.point.radius > 0 && o.resolutionM &&
                       *o.resolutionM >= 2*s.point.radius;
            };
            const auto& mass = s.inspect(e.id,"bodies.loose-mass-area");
            if (!mass.value.is()) return mass;
            if (!valid(mass)) return Observation::absent(Status::Unsupported,"Invalid loose mass or support");
            const double sigma = mass.value.number;
            Observation out = 0.;
            out.resolutionM = mass.resolutionM;
            out.value.whole = mass.value.whole; // retain the source survey geometry
            out.validity = mass.validity;
            if (sigma == 0) {
                if (!depth) return Observation::absent(Status::Inapplicable,"No mass to resist motion");
                out.validity += " Zero loose mass gives zero depth without a density estimate.";
                return out;
            }
            const auto& input = s.inspect(e.id,depth ? "bodies.loose-bulk-density" : "bodies.loose-cohesion");
            if (!input.value.is()) return input;
            if (!valid(input) || input.resolutionM != mass.resolutionM || (depth && input.value.number == 0))
                return Observation::absent(Status::Unsupported,"Invalid material input or mismatched inventory support");
            const double x = input.value.number;
            out.value.number = depth ? sigma/x : x/sigma;
            if (!std::isfinite(out.value.number) || (out.value.number == 0 && (depth || x > 0)))
                return Observation::absent(Status::Unsupported,"Loose column ratio outside numeric range");
            if (!input.validity.empty() && input.validity != mass.validity)
                out.validity += " " + input.validity;
            out.validity += depth ? " Depth normal to the slope from mass per slope area divided by bulk density."
                                  : " Basal cohesion divided by mass per slope area. Friction is separate.";
            return out;
        },true,true,"2",depth ? "Loose thickness from a direct survey or mass per slope area and bulk density"
                              : "Resisting acceleration from a direct survey or cohesive stress per unit areal mass"});
    }
}
} // namespace regolith
