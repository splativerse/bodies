#pragma once
#include <sample.h>
#include <algorithm>
#include <cmath>

namespace landform {
// Heights on the same datum and filter as the centre, one footprint
// radius away on the two local axes. A survey can lack these samples.
struct CardinalHeights {
    double eastM, westM, northM, southM;

    double grade(double radiusM) const {
        return std::hypot(eastM-westM,northM-southM) / (2*radiusM);
    }
};
struct Survey {
    graph::Observation elevation;
    std::optional<CardinalHeights> cardinal = {};
    // A source can resolve centre height but lack support for a local
    // derivative, independently of the requested observation filter.
    double minimumRadiusM = 0;
};
using SurveyAt = std::function<Survey(graph::Sample&,graph::Entry&)>;

inline void registerProviders(graph::Providers& providers, graph::Kinds kinds, SurveyAt survey) {
    using graph::Observation, graph::Status;
    if (!survey) throw std::invalid_argument("Landform needs a terrain survey");
    // Resolve the survey once per target and request, including when the
    // first question is about a derivative rather than centre elevation.
    providers.add({"bodies.site-elevation","m",kinds,
        [survey=std::move(survey)](graph::Sample& s, graph::Entry& e) {
            if (!s.point.radius)
                return Observation::absent(Status::Inapplicable,"Site survey requires a positive footprint radius");
            auto result = survey(s,e);
            auto height = result.elevation;
            if (!height.value.is()) return height;
            if (height.value.isText || !height.value.list.empty() || !std::isfinite(height.value.number))
                return Observation::absent(Status::Unknown,"Expected finite ground elevation in metres");
            height.value.whole = std::make_shared<const Survey>(std::move(result));
            return height;
        },true,true,"1","Ground elevation at the centre relative to the survey reference sphere"});

    const auto field = [&](const char* name, const char* unit, const char* method, auto compute) {
        providers.add({name,unit,kinds,[compute](graph::Sample& s, graph::Entry& e) -> Observation {
            const auto& centre = s.inspect(e.id,"bodies.site-elevation");
            if (!centre.value.is()) return centre;
            const auto source = std::static_pointer_cast<const Survey>(centre.value.whole);
            const double radius = s.point.radius;
            if (radius < source->minimumRadiusM) {
                auto out = Observation::absent(Status::Unsupported,"Survey radius is below the terrain support");
                out.resolutionM = source->minimumRadiusM;
                out.validity = centre.validity;
                return out;
            }
            const auto& h = source->cardinal;
            if (!h || !centre.resolutionM)
                return Observation::absent(Status::Missing,"Need cardinal heights and a survey filter width");
            if (!(std::isfinite(h->eastM) && std::isfinite(h->westM) &&
                  std::isfinite(h->northM) && std::isfinite(h->southM)))
                return Observation::absent(Status::Unknown,"Nonfinite cardinal height");
            auto out = compute(*h,centre.value.number,radius);
            if (!std::isfinite(2*radius) || (out.value.is() && !std::isfinite(out.value.number)))
                return Observation::absent(Status::Unknown,"Survey outside numeric range");
            out.resolutionM = std::max(2*radius,*centre.resolutionM);
            out.validity = centre.validity;
            return out;
        },true,true,"1",method});
    };
    field("bodies.site-grade-east","1","Eastward rise/run across the survey diameter",
          [](const CardinalHeights& h, double, double r) -> Observation {return (h.eastM-h.westM)/(2*r);});
    field("bodies.site-grade-north","1","Northward rise/run across the survey diameter",
          [](const CardinalHeights& h, double, double r) -> Observation {return (h.northM-h.southM)/(2*r);});
    field("bodies.site-grade","1","Magnitude of the central-difference gradient",
          [](const CardinalHeights& h, double, double r) -> Observation {return h.grade(r);});
    field("bodies.site-aspect","degree","Downhill bearing clockwise from survey north",
          [](const CardinalHeights& h, double, double) -> Observation {
              const double east = h.westM-h.eastM, north = h.southM-h.northM;
              if (!std::isfinite(east) || !std::isfinite(north))
                  return Observation::absent(Status::Unknown,"Survey outside numeric range");
              if (east == 0 && north == 0)
                  return Observation::absent(Status::Inapplicable,"Zero gradient has no downhill bearing");
              double bearing = std::atan2(east,north) * (180/std::acos(-1.));
              if (bearing < 0) bearing += 360;
              return bearing == 360 ? 0. : bearing;
          });
    field("bodies.site-curvature","1/m","Five-point elevation Laplacian, positive for a hollow",
          [](const CardinalHeights& h, double z, double r) -> Observation {
              return (((h.eastM-z)+(h.westM-z)) + ((h.northM-z)+(h.southM-z))) / r / r;
          });
    field("bodies.site-relief","m","Highest minus lowest of the five surveyed ground elevations",
          [](const CardinalHeights& h, double z, double) -> Observation {
              const auto [low,high] = std::minmax({z,h.eastM,h.westM,h.northM,h.southM});
              return high-low;
          });
}
} // namespace landform
