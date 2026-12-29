#pragma once
#include <sample.h>
#include <algorithm>
#include <cmath>

namespace regolith {

// A static threshold test. The resistance term is already a force per
// unit mass. Do not turn available acceleration into a travel distance.
inline void registerMobility(graph::Module& m, graph::Providers& p, graph::Kinds hosts,
                             const std::vector<graph::Requirement>& needs = {}) {
    using namespace graph;
    for (auto [name,unit] : {std::pair{"bodies.slope-downhill","m/s2"}, {"bodies.slope-normal","m/s2"},
                            {"bodies.loose-depth","m"}, {"bodies.loose-friction","1"},
                            {"bodies.loose-resistance","m/s2"}}) {
        const auto* rule = p.find(name);
        if (!rule || rule->unit != unit || !rule->footprints || !rule->acceptsResolution ||
            (rule->kinds & hosts) != hosts)
            throw std::invalid_argument(std::string("Slope mobility requires compatible ") + name);
    }
    // The solver consumes observations only. Carry through the registration
    // requirements of the selected providers when the caller supplies them.
    m.extend("bodies.surface.mobility",needs,[](auto&){});
    const auto valid = [](const Observation& o, double width) {
        return width > 0 && !o.value.isText && o.value.list.empty() && std::isfinite(o.value.number) &&
               o.value.number >= 0 && o.resolutionM && *o.resolutionM >= width;
    };
    p.add({"bodies.slope-excess","m/s2",hosts,[valid](Sample& s,Entry& e) -> Observation {
        const auto& along = s.inspect(e.id,"bodies.slope-downhill");
        const auto& normal = s.inspect(e.id,"bodies.slope-normal");
        const auto& friction = s.inspect(e.id,"bodies.loose-friction");
        const auto& resistance = s.inspect(e.id,"bodies.loose-resistance");
        const double width = 2*s.point.radius;
        for (auto o : {&along,&normal,&friction,&resistance}) {
            if (!o->value.is()) return *o;
            if (!valid(*o,width))
                return Observation::absent(Status::Unsupported,"Invalid load or incomplete material support");
        }
        if (along.resolutionM != width || normal.resolutionM != width)
            return Observation::absent(Status::Unsupported,"Slope loads must match the survey diameter");
        Observation out = std::max(0., along.value.number - normal.value.number*friction.value.number
                                         - resistance.value.number);
        out.resolutionM = width;
        out.validity = "Static plane under reference gravity. Assumes uniform resistance over the footprint. "
                       "Excludes fluid forces and does not establish loose stock.";
        return out;
    },true,true,"1","Downhill acceleration remaining after friction and additional resistance"});
    p.add({"bodies.loose-active","1",hosts,[valid](Sample& s, Entry& e) -> Observation {
        const auto& depth = s.inspect(e.id,"bodies.loose-depth");
        if (!depth.value.is()) return depth;
        const double width = 2*s.point.radius;
        if (!valid(depth,width))
            return Observation::absent(Status::Unsupported,"Invalid loose layer or incomplete material support");
        Observation out = 0.;
        out.resolutionM = width;
        if (depth.value.number == 0) {
            out.validity = "No loose material in this survey. Slope resistance may be unknown.";
            return out;
        }
        const auto& excess = s.inspect(e.id,"bodies.slope-excess");
        if (!excess.value.is()) return excess;
        if (excess.value.number > 0) out = 1.;
        out.resolutionM = excess.resolutionM;
        out.validity = "Potential onset only. No transport duration, net change or placement inferred.";
        return out;
    },true,true,"1","Positive loose depth and excess downslope acceleration at a solid site"});
}
} // namespace regolith
