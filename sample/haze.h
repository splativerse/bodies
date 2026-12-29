#pragma once
#include "column.h"
#include <QJsonArray>
#include <QJsonObject>

namespace frames {
// A suspended inventory is independent of the water parcel. Only
// the pressure reference and the mass above it are shared.
struct Haze {
    double referenceM, bodyRadiusM, baseM, topM, fraction, massKgM2, extinctionM2Kg;
    std::array<double,3> albedo;
};

inline QJsonObject describeHaze(const Haze& h) {
    return {{"referenceM",h.referenceM},{"bodyRadiusM",h.bodyRadiusM},
            {"baseM",h.baseM},{"topM",h.topM},{"fraction",h.fraction},
            {"massKgM2",h.massKgM2},{"extinctionM2Kg",h.extinctionM2Kg},
            {"albedo",QJsonArray{h.albedo[0],h.albedo[1],h.albedo[2]}}};
}

inline std::vector<graph::Requirement> hazeRequirements() {
    using R = graph::Requirement;
    std::vector<R> needs;
    for (auto kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"radius","earth"});
        for (const auto* name : {"fraction","red","green","blue"})
            needs.push_back({R::Property,kind,std::string("level-haze-")+name,""});
        needs.push_back({R::Property,kind,"level-haze-extinction","m2/kg"});
        needs.push_back({R::Property,kind,"level-haze-base","m"});
        needs.push_back({R::Property,kind,"level-haze-top","m"});
    }
    return needs;
}

inline void registerHaze(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status, graph::Value;
    constexpr auto hosts = stars::Planet | stars::Moon;
    for (const auto& [name,unit] : std::map<std::string,std::string>{
            {"bodies.column-mass","kg/m2"},{"bodies.column-radius","m"}}) {
        const auto* rule = providers.find(name);
        if (!rule || rule->unit != unit || (rule->kinds & hosts) != hosts)
            throw std::invalid_argument("Aerosol column requires compatible "+name);
    }
    module.extend("bodies.atmosphere.haze",hazeRequirements(),[](auto&){});
    providers.add({"bodies.column-haze","",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& mass = s.inspect(e.id,"bodies.column-mass");
        if (!mass.value.is()) return mass;
        const auto& reference = s.inspect(e.id,"bodies.column-radius");
        if (!reference.value.is()) return reference;
        const auto& radius = s.graph.get(e,"radius");
        if (!column::positive(mass.value) || !column::positive(reference.value) || !column::positive(radius))
            return Observation::absent(Status::Unsupported,"Invalid aerosol reference");
        const auto read = [&](const char* key) -> std::optional<double> {
            const auto& v = s.graph.get(e,std::string("level-haze-")+key);
            if (!column::scalar(v) || v.origin != graph::Origin::Stated) return {};
            return v.number;
        };
        const auto fraction = read("fraction");
        if (!fraction) return Value::nothing("Need stated level-haze-fraction");
        Observation out = 0.;
        out.validity = mass.validity;
        if (*fraction == 0) {
            out.validity += " No suspended aerosol in this scenario.";
            return out;
        }
        const auto extinction = read("extinction");
        if (!extinction) return Value::nothing("Need stated level-haze-extinction");
        if (*extinction == 0) {
            out.validity += " Suspended aerosol has zero visible extinction.";
            return out;
        }
        const auto base = read("base"), top = read("top");
        const auto red = read("red"), green = read("green"), blue = read("blue");
        if (!base || !top) return Value::nothing("Need stated level-haze-base and level-haze-top");
        if (*top <= *base) return Observation::absent(Status::Unsupported,"Aerosol top must exceed its base");
        if (!red || !green || !blue) return Value::nothing("Need all three level-haze-red, green and blue albedos");
        const double load = mass.value.number * *fraction, depth = load * *extinction;
        if (!(depth > 0 && std::isfinite(depth) && std::isfinite(reference.value.number+*top)))
            return Observation::absent(Status::Unsupported,"Aerosol layer outside numeric range");
        out.value = depth;
        out.value.whole = std::make_shared<Haze>(Haze{
            reference.value.number,radius.number*stars::physics::earthRadius,*base,*top,
            *fraction,load,*extinction,{*red,*green,*blue}});
        out.validity += " Uniform aerosol layer at stated heights above this reference. "
                        "Grey extinction and RGB single-scattering albedo. Independent of ice.";
        return out;
    },false,false,"1","Vertical aerosol optical depth from suspended column fraction and mass extinction"});
}
} // namespace frames
