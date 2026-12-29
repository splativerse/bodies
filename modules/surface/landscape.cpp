#include "landscape.h"
#include "../../system/sea_material.h"

namespace surface {
namespace {
using namespace places;
using graph::Observation, graph::Status;

// The local chart has no cube-face boundary. Preserve the survey meridian
// when standing at a pole and move along great circles in physical metres.
Observation collect(graph::Sample& s, graph::Entry& target, Project project, const QString& probe) {
    const auto& centre = s.inspect(target.id,"bodies.site-elevation");
    if (!centre.value.is()) return centre;
    const auto location = project(s,target);
    if (!location.value.is()) return location;
    auto& g = s.graph;
    const auto fraction = stars::material::coverage(g.get(target,"ground"),g.get(target,"sea"));
    if (!fraction.is() || !centre.resolutionM)
        return Observation::absent(Status::Unknown,"Terrain source or support unresolved");
    const bool dry = fraction.number == 0;
    if (!dry && probe.isEmpty())
        return Observation::absent(Status::Missing,"Partial sea survey needs terrain footprints v1");
    const double support = *centre.resolutionM;
    const double radius = s.point.radius;
    // 31² stays within the 1,024-location terrain protocol. Reduce the
    // dimensions for coarse sources rather than fabricating local detail.
    if (radius < 2*support)
        return Observation::absent(Status::Unsupported,"Landscape radius needs at least two source intervals");
    const int half = int(std::min(15.,std::floor(radius/support)));
    auto patch = std::make_shared<Landscape>();
    auto& p = *patch;
    p.side = 2*half+1;
    p.spacingM = radius/half;
    std::optional<DryField> model;
    if (dry) {
        const auto field = dryField(s,target);
        if (auto failure = std::get_if<Observation>(&field)) return *failure;
        model = std::get<DryField>(field);
    }
    p.radiusM = dry ? model->radiusM : terrainRadiusM;
    if (radius > .15*p.radiusM)
        return Observation::absent(Status::Unsupported,"Landscape chart limited to 0.15 radians from centre to side");
    constexpr double rad = pi/180;
    const double latitude = location.value.list.at(0), longitude = location.value.list.at(1);
    const double lat = latitude*rad, lon = (longitude == 180 ? -180 : longitude)*rad;
    const double around = std::abs(latitude) == 90 ? 0. : std::cos(lat);
    p.up = {around*std::sin(lon),std::sin(lat),around*std::cos(lon)};
    p.east = {std::cos(lon),0.,-std::sin(lon)};
    p.north = cross(p.up,p.east);
    std::vector<Location> locations;
    for (int y=-half; y<=half; ++y) for (int x=-half; x<=half; ++x) {
        const double distance = std::hypot(x,y), angle = distance*p.spacingM/p.radiusM;
        const auto direction = distance == 0 ? p.up :
            p.up*std::cos(angle) + (p.east*x + p.north*y)*(std::sin(angle)/distance);
        if (model) p.groundM.push_back(model->shape.elevationM(direction,model->limitM));
        else if (!distance) locations.push_back({latitude,longitude});
        else locations.push_back({std::atan2(direction[1],std::hypot(direction[0],direction[2]))/rad,
                                  std::atan2(direction[0],direction[2])/rad});
    }
    if (!dry) {
        try {
            const auto samples = footprints(probe,plateSea(fraction.number),locations,p.spacingM,support);
            const auto& wet = s.inspect(target.id,"ray.terrain.wet-share");
            if (!wet.value.is()) return wet;
            const auto origin = std::static_pointer_cast<const Footprint>(wet.value.whole);
            if (!origin) return Observation::absent(Status::Missing,"Missing centre evidence");
            p.seaLevelM = origin->seaLevelM;
            for (const auto& result : samples) {
                const auto row = std::static_pointer_cast<const Footprint>(result.value.whole);
                if (!row || row->seaLevelM != *p.seaLevelM)
                    return Observation::absent(Status::Unknown,"Landscape sea levels disagree");
                p.groundM.push_back(row->groundM);
            }
            // The batch and the original footprint share five locations.
            // A change in datum, filter or sample order must not mix surveys.
            if (!origin->cardinal)
                return Observation::absent(Status::Missing,"Missing cardinal survey heights");
            const auto& c = *origin->cardinal;
            const int mid = half*p.side + half;
            if (std::abs(p.groundM[mid+half]-c.eastM) > 1e-5 ||
                std::abs(p.groundM[mid-half]-c.westM) > 1e-5 ||
                std::abs(p.groundM[mid+half*p.side]-c.northM) > 1e-5 ||
                std::abs(p.groundM[mid-half*p.side]-c.southM) > 1e-5)
                return Observation::absent(Status::Unknown,"Landscape boundary differs from the site survey");
        } catch (const std::runtime_error& failure) {
            return Observation::absent(Status::Unknown,failure.what());
        }
    }
    if (std::abs(p.groundM.at(p.groundM.size()/2)-centre.value.number) > 1e-5)
        return Observation::absent(Status::Unknown,"Landscape centre differs from the site survey");
    Observation spacing = p.spacingM;
    spacing.resolutionM = support;
    spacing.validity = centre.validity + " Square grid, radius to each side. Source filter reported separately from grid spacing.";
    spacing.value.whole = std::move(patch);
    return spacing;
}
}

void registerLandscape(graph::Module& module, graph::Providers& providers, Project project, const QString& probe) {
    const auto* height = providers.find("bodies.site-elevation");
    if (!project || !height || height->unit != "m" || !height->footprints ||
        !module.extensions.count("bodies.surface.landform"))
        throw std::invalid_argument("Landscape sampling requires a projected landform survey in metres");
    const bool batch = module.supports("ray.terrain","footprints",{"1"});
    auto needs = module.extensions.at("bodies.surface.landform");
    if (batch) needs.push_back({graph::Requirement::Capability,"ray.terrain","footprints",{},{"1"}});
    module.extend("bodies.surface.landscape",needs,[](auto&){});
    providers.add({"bodies.landscape-spacing","m",height->kinds,
        [project,source=batch ? probe : QString{}](graph::Sample& s, graph::Entry& target) {
            return collect(s,target,project,source);
        },true,true,"1","Spacing in a centred east and north terrain grid, up to 31 by 31 samples"});
}
} // namespace surface
