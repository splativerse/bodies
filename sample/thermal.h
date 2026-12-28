#pragma once
#include "frames.h"
#include "../system/thermal.h"
#include <algorithm>

namespace frames::thermal {
using graph::Entry, graph::Observation, graph::Sample, graph::Status;
using namespace places;
constexpr auto hosts = stars::Planet | stars::Moon;

// Resolve a local direction from this query's actual frame provider. No
// inertial transform or stellar ephemeris is needed for the host offset.
inline Observation offset(Sample& s, Entry& e, Vec& v) {
    const auto& result = s.inspect(e.id,"bodies.offset");
    if (!result.value.is()) return result;
    const auto& a = result.value.list;
    if (a.size() != 3 || !std::all_of(a.begin(),a.end(),[](double n){ return std::isfinite(n); }))
        return Observation::absent(Status::Unsupported, "requires a finite offset triple in metres");
    v = {a[0],a[1],a[2]};
    return result;
}

inline Observation localModel(Sample& s, Entry& e, Vec& down) {
    auto* host = &s.frame;
    while (host && host->kind == Scene) host = host->parent;
    if (host != &e)
        return Observation::absent(Status::Inapplicable, "requires this body or an attached scene as the frame");
    const auto& model = s.graph.get(e,"thermal-model");
    if (!model.is()) {
        const auto& sea = s.graph.get(e,"sea");
        const auto& air = s.graph.get(e,"air");
        const bool other = s.graph.get(e,"ground").text == "no" ||
            (stars::thermal::scalar(sea) && sea.number > 0) ||
            (air.is() && air.text != "lost" && air.text != "unknown");
        return Observation::absent(other ? Status::Inapplicable : Status::Unknown,model.none);
    }
    if (model.origin != graph::Origin::Follows ||
        (model.text != "uniform-temperature" && model.text != "vacuum-equilibrium"))
        return Observation::absent(Status::Unsupported, "requires a resolved dry vacuum thermal model");
    const auto position = offset(s,e,down);
    if (!position.value.is()) return position;
    if (!std::isfinite(length(down)) || length(down) <= 1e-6)
        return Observation::absent(Status::Unsupported, "no stable radial direction near the body centre");
    return model;
}

inline Observation incidence(Sample& s, Entry& e) {
    Vec down{}, star{};
    const auto model = localModel(s,e,down);
    if (!model.value.is()) return model;
    const auto source = offset(s,s.graph.root(),star);
    if (!source.value.is()) return source;
    // Both offsets start at the query point. Subtract them before normalizing
    // to obtain the same parallel primary rays at every point on the sphere.
    const auto toward = star - down;
    if (!(length(toward) > 0) || !std::isfinite(length(toward)))
        return Observation::absent(Status::Unsupported, "no primary direction at the body centre");
    Observation out = std::clamp(-dot(unit(down),unit(toward)),0.,1.);
    out.validity = "Radial surface normal and primary centre at this epoch. No relief, shadows or companions.";
    return out;
}

inline Observation flux(Sample& s, Entry& e) {
    Vec down{};
    const auto model = localModel(s,e,down);
    if (!model.value.is()) return model;
    const auto& base = s.graph.get(e,"thermal-base");
    const auto& direct = s.graph.get(e,"thermal-solar");
    if (!base.is() || !direct.is()) return Observation::absent(Status::Unknown,base.is() ? direct.none : base.none);
    const bool uniform = model.value.text == "uniform-temperature";
    if (!stars::thermal::scalar(base) || !stars::thermal::scalar(direct) || (uniform && direct.number != 0))
        return Observation::absent(Status::Unsupported, "inconsistent thermal flux inputs");
    double power = base.number;
    if (direct.number > 0) {
        const auto& cosine = s.inspect(e.id,"bodies.thermal-incidence");
        if (!cosine.value.is()) return cosine;
        power += direct.number * cosine.value.number;
    }
    if (!std::isfinite(power)) return Observation::absent(Status::Unsupported, "thermal power outside numeric range");
    Observation out = power;
    out.validity = uniform ? "Radial surface, uniform temperature and unit emissivity. Independent of illumination."
        : "Radial surface, annual mean primary only, unit emissivity. No shadows, storage or heat transport.";
    return out;
}

inline Observation temperature(Sample& s, Entry& e) {
    const auto& power = s.inspect(e.id,"bodies.thermal-flux");
    if (!power.value.is()) return power;
    const auto kelvin = stars::thermal::temperature(power.value.number);
    if (!std::isfinite(kelvin)) return Observation::absent(Status::Unsupported, "temperature outside numeric range");
    Observation out = kelvin;
    out.validity = power.validity;
    return out;
}
} // namespace frames::thermal

namespace frames {
inline void registerThermal(graph::Module& m, graph::Providers& p) {
    if (!m.rule(stars::Planet,"thermal-model") && !m.rule(stars::Moon,"thermal-model")) return;
    constexpr auto frames = thermal::hosts | stars::Star;
    const auto* offset = p.find("bodies.offset");
    if (!offset || offset->unit != "m" || (offset->kinds & frames) != frames)
        throw std::invalid_argument("thermal sampling requires bodies.offset in m on the primary, planets and moons");
    using R = graph::Requirement;
    std::vector<R> needs{{R::Edge,"star","planet"}, {R::Edge,"planet","moon"}, {R::Edge,"scene","scene"}};
    for (auto kind : {"planet","moon"}) {
        needs.push_back({R::Edge,kind,"scene"});
        for (auto key : {"ground","air","sea","thermal-model"}) needs.push_back({R::Property,kind,key});
        for (auto key : {"thermal-base","thermal-solar"}) needs.push_back({R::Property,kind,key,"W/m2"});
    }
    m.extend("bodies.sample.thermal",needs,[](auto&){});
    p.add({"bodies.thermal-incidence","",thermal::hosts,thermal::incidence,false,false,"1",
           "Positive cosine from the radial normal and primary direction using bodies.offset in m"});
    p.add({"bodies.thermal-flux","W/m2",thermal::hosts,thermal::flux,false,false,"1",
           "Emitted surface flux from thermal-base and thermal-solar times thermal incidence"});
    p.add({"bodies.thermal-temperature","K",thermal::hosts,thermal::temperature,false,false,"1",
           "Blackbody temperature from emitted surface flux by the Stefan-Boltzmann law"});
}
} // namespace frames
