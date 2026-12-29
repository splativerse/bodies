#pragma once
#include "column.h"
#include "../modules/weather/lift.h"

namespace frames {
inline void registerLift(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    const std::array<std::pair<std::string,std::string>,5> inputs{{
        {"bodies.column-pressure","Pa"}, {"bodies.column-radius","m"},
        {"bodies.column-gravity","m/s2"}, {"bodies.column-temperature","K"},
        {"bodies.column-water-fraction",""}}};
    for (const auto& [key,unit] : inputs) {
        const auto* source = providers.find(key);
        if (!source || source->unit != unit || (source->kinds & hosts) != hosts)
            throw std::invalid_argument("Ice lift requires compatible " + key + " on planets and moons");
    }
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-molar-mass","g/mol"});
        needs.push_back({R::Property,kind,"level-dry-exponent",""});
    }
    module.extend("bodies.atmosphere.ice-lift",needs,[](auto&){});
    providers.add({"bodies.column-ice-lift","",hosts,[inputs](Sample& s, Entry& e) -> Observation {
        for (const auto& input : inputs) {
            const auto& field = s.inspect(e.id,input.first);
            if (!field.value.is()) return field;
        }
        const auto& mass = s.graph.get(e,"level-molar-mass");
        const auto& k = s.graph.get(e,"level-dry-exponent");
        if (mass.origin != graph::Origin::Stated || k.origin != graph::Origin::Stated ||
            !column::positive(mass) || !column::positive(k) || k.number >= 1)
            return graph::Value::nothing("Need stated level-molar-mass and level-dry-exponent");
        const auto& p = s.inspect(e.id,"bodies.column-pressure");
        const auto& r = s.inspect(e.id,"bodies.column-radius");
        const auto& g = s.inspect(e.id,"bodies.column-gravity");
        const auto& t = s.inspect(e.id,"bodies.column-temperature").value.list;
        const auto& x = s.inspect(e.id,"bodies.column-water-fraction").value.list;
        if (!column::positive(p.value) || !column::positive(r.value) || !column::positive(g.value) ||
            t.size() != 2 || x.size() != 2)
            return Observation::absent(Status::Unsupported,"Invalid reference level for dry lift");
        auto profile = std::make_shared<weather::Profile>();
        const auto error = weather::lift(p.value.number,r.value.number,g.value.number,mass.number,k.number,
                                         {t[0],t[1]},{x[0],x[1]},*profile);
        if (!error.empty()) return Observation::absent(Status::Unsupported,error);
        Observation out = profile->state;
        out.value.whole = profile;
        out.validity = p.validity + " Dry ideal gas, constant gravity and heat capacity. "
            "Independent bounds, trace water conserved to half pressure. Pure ice Ih reference. "
            "No condensation, latent heat or particle supply inferred.";
        return out;
    },false,false,"1","Ice saturation on nine dry lift levels from reference to half pressure"});
}
} // namespace frames
