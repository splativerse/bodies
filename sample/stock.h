#pragma once
#include "column.h"
#include "../modules/weather/stock.h"

namespace frames {
inline void registerStock(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-molar-mass","g/mol"});
        needs.push_back({R::Property,kind,"level-dry-exponent",""});
    }
    for (const auto& [name,unit] : std::map<std::string,std::string>{
        {"ice-lift",""}, {"gravity","m/s2"}, {"radius","m"}, {"water-fraction",""}}) {
        const auto* source = providers.find("bodies.column-"+name);
        if (!source || source->unit != unit || (source->kinds & hosts) != hosts)
            throw std::invalid_argument("Ice inventory requires compatible bodies.column-"+name);
    }
    module.extend("bodies.atmosphere.ice-stock",needs,[](auto&){});
    providers.add({"bodies.column-ice-stock","kg/m2",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& lift = s.inspect(e.id,"bodies.column-ice-lift");
        if (!lift.value.is()) return lift;
        const auto& mass = s.graph.get(e,"level-molar-mass");
        const auto& k = s.graph.get(e,"level-dry-exponent");
        const auto& g = s.inspect(e.id,"bodies.column-gravity").value;
        const auto& radius = s.inspect(e.id,"bodies.column-radius").value;
        const auto& x = s.inspect(e.id,"bodies.column-water-fraction").value.list;
        if (!lift.value.whole || !column::positive(mass) || !column::positive(k) || k.number >= 1 ||
            !column::positive(g) || !column::positive(radius) || x.size() != 2)
            return Observation::absent(Status::Unsupported,"Incomplete lift inputs for ice inventory");
        const auto profile = std::static_pointer_cast<const weather::Profile>(lift.value.whole);
        const auto& t = profile->levels.front().temperatureK;
        auto stock = std::make_shared<weather::Stock>();
        for (int i : {0,1}) {
            auto& parcel = (*stock)[i];
            parcel = {t[1-i], x[i]};
            if (!weather::inventory(*profile,g.number,radius.number,mass.number,k.number,parcel))
                return Observation::absent(Status::Unsupported,"Adjusted ice ascent outside model limits");
        }
        auto& [low,high] = *stock;
        if (low.iceKgM2 > high.iceKgM2) std::swap(low,high);
        Observation out = std::vector<double>{low.iceKgM2,high.iceKgM2};
        out.value.whole = stock;
        out.validity = "Two parcel trials from reference to half pressure. Ice equilibrium at each level, "
                       "latent heating, full retention, no rainout or nucleation barrier. Level masses weight "
                       "the adjusted samples by trapezoidal integration in pressure. Scenario spread only.";
        return out;
    },false,false,"2","Suspended ice under closed parcel saturation adjustment"});
}
} // namespace frames
