#pragma once
#include "../modules/surface/shoreline.h"
#include <substrate/placement.h>
#include <substrate/providers.h>

namespace surface {

// Reuse the contact and placement partition, before local occupation or
// mesh selection. This is an upper estimate for the same grade and filter.
inline void registerShoreFragments(graph::Module& m, graph::Providers& p) {
    using namespace graph;
    constexpr auto source = "bodies.surface.footprint";
    const auto* wet = p.find("ray.terrain.wet-share");
    if (!m.extensions.count(source) || !wet || !wet->unit.empty() || !wet->footprints ||
        !wet->acceptsResolution || !wet->kinds)
        throw std::invalid_argument("Shore fragment area requires a calibrated terrain footprint");
    auto needs = m.extensions.at(source);
    for (auto kind : {"planet","moon"})
        for (auto name : {"class","rock","sea-of"})
            needs.push_back({Requirement::Property,kind,name});
    m.extend("bodies.surface.shore-fragments",needs,[](auto&){});
    p.add({"bodies.shore-fragment-area","m2",wet->kinds,[](Sample& s, Entry& e) -> Observation {
        const auto& survey = s.inspect(e.id,"ray.terrain.wet-share");
        if (!survey.value.is()) return survey;
        const auto host = substrate::shoreHost(s.graph,e);
        if (host.status != Status::Available) return Observation::absent(host.status,host.reason);
        const auto site = std::static_pointer_cast<const Footprint>(survey.value.whole);
        if (!site || !survey.resolutionM)
            return Observation::absent(Status::Missing,"Need a calibrated shore footprint");
        if (site->inundated)
            return Observation::absent(Status::Inapplicable,"Centre below the shoreline");
        if (survey.value.number > 0)
            return Observation::absent(Status::Unknown,"A wet neighbour leaves dry exposure unresolved");
        if (s.point.radius > 128 || *survey.resolutionM > 128)
            return Observation::absent(Status::Unsupported,"Outside the local fragment model domain");
        const auto here = substrate::site(site->latitudeDeg,site->longitudeDeg,site->referenceRadiusM,
                                           relief::bodySeed(s.graph.seed,e.id));
        auto point = s.point;
        point.frame = e.id;
        point.resolutionM = survey.resolutionM;
        const auto estimate = substrate::exposedMineral(host,point,here,
            {site->groundM,site->seaLevelM,site->grade,survey.value.number,0.,0.});
        if (!estimate) return Observation::absent(Status::Unknown,"Mineral exposure unresolved");
        auto out = substrate::fragmentArea(estimate->cover,point.radius);
        out.validity += " Five dry samples. Upper estimate before soil fines and organic cover screen fragments.";
        return out;
    },true,true,"1","Potential projected areas [blocks, chips, fines] on a surveyed dry rocky shore"});
}
} // namespace surface
