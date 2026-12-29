#pragma once
#include "supply.h"
#include "../modules/weather/particles.h"
#include <QJsonObject>

namespace frames {
inline QJsonObject describeIceOptics(const graph::Value& value) {
    const auto ice = std::static_pointer_cast<const weather::IceOptics>(value.whole);
    QJsonObject result{{"method",ice->radiusM > 0 ? "spheres" : "stated"},
                       {"retainedKgM2",ice->retainedKgM2},{"lostKgM2",ice->lostKgM2},
                       {"extinctionM2Kg",ice->extinctionM2Kg}};
    if (ice->radiusM > 0) {
        result["radiusM"] = ice->radiusM;
        result["particlesPerM2"] = ice->particlesPerM2;
    }
    return result;
}

inline void registerIceOptics(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    const auto* rule = providers.find("bodies.column-ice-supply");
    if (!rule || rule->unit != "kg/m2" || (rule->kinds & hosts) != hosts)
        throw std::invalid_argument("Ice optics requires compatible bodies.column-ice-supply");
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-ice-extinction","m2/kg"});
        needs.push_back({R::Property,kind,"level-ice-retained",""});
        needs.push_back({R::Property,kind,"level-ice-particles","1/m2"});
    }
    module.extend("bodies.atmosphere.ice-optics",needs,[](auto&){});
    providers.add({"bodies.column-ice-optics","",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& source = s.inspect(e.id,"bodies.column-ice-supply");
        if (!source.value.is()) return source;
        const double supply = source.value.number;
        const auto stated = [&](const char* key) { return e.stated.contains(key) || e.given.contains(key); };
        const bool direct = stated("level-ice-extinction");
        if (direct && (stated("level-ice-retained") || stated("level-ice-particles")))
            return Observation::absent(Status::Unsupported,"Choose either stated extinction or particle inputs");
        const auto inventory = std::static_pointer_cast<const IceSupply>(source.value.whole);
        if (inventory && inventory->regional && (stated("level-ice-retained") || stated("level-ice-particles")))
            return Observation::absent(Status::Unsupported,"Regional ice needs a common stated extinction coefficient");
        Observation out = 0.;
        out.resolutionM = source.resolutionM;
        const auto clear = [&](const char* reason) -> Observation {
            if (stated("level-ice-particles")) {
                const auto& count = s.graph.get(e,"level-ice-particles");
                if (!column::scalar(count) || count.number != 0)
                    return Observation::absent(Status::Unsupported,"No ice remains to supply the stated particles");
            }
            out.validity = reason;
            return out;
        };
        if (supply == 0)
            return clear("The source produced no suspended ice. Other absorbers are independent.");
        weather::IceOptics ice{};
        if (direct) {
            const auto& coefficient = s.graph.get(e,"level-ice-extinction");
            if (!column::scalar(coefficient) || coefficient.origin != graph::Origin::Stated || coefficient.number < 0)
                return graph::Value::nothing("Need stated level-ice-extinction");
            ice = {supply,0,coefficient.number};
            out.validity = "Full supply with stated mass extinction.";
        } else {
            const auto& fraction = s.graph.get(e,"level-ice-retained");
            if (!column::scalar(fraction) || fraction.origin != graph::Origin::Stated ||
                fraction.number < 0 || fraction.number > 1)
                return graph::Value::nothing("Need level-ice-retained for particles or level-ice-extinction alone");
            if (fraction.number == 0) return clear("All supplied ice removed.");
            const auto& particles = s.graph.get(e,"level-ice-particles");
            if (!column::scalar(particles) || particles.origin != graph::Origin::Stated)
                return graph::Value::nothing("Need level-ice-particles per square metre after loss");
            if (particles.number <= 0)
                return Observation::absent(Status::Unsupported,"Positive retained ice needs a positive particle count");
            ice = weather::iceSpheres(supply,fraction.number,particles.number);
            if (!(ice.radiusM >= 20e-6 && std::isfinite(ice.radiusM)))
                return Observation::absent(Status::Unsupported,"Visible sphere study requires radius at least 20 micrometres");
            out.validity = "Stated retention and count. Equal solid water ice spheres, 916.7 kg/m³, geometric extinction efficiency 2.";
        }
        if (!std::isfinite(ice.depth()) || (ice.extinctionM2Kg > 0 && !(ice.depth() > 0)))
            return Observation::absent(Status::Unsupported,"Unrepresentable optical depth");
        out.value.number = ice.depth();
        out.value.whole = std::make_shared<weather::IceOptics>(ice);
        return out;
    },false,false,"1","Reference mean visible vertical optical depth of suspended ice before redistribution"});
}
} // namespace frames
