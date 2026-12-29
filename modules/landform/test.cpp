#include "landform.h"
#include <iostream>
#include <limits>

using graph::Observation, graph::Status;
using landform::CardinalHeights;
#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

int main() try {
    graph::Module module;
    module.root = "plot";
    module.kinds.push_back({1,"plot"});
    graph::Graph world(module,7);
    graph::Providers providers;
    int calls = 0;
    graph::Point point{"plot",{3,4,5},-12,4,2,"fixture","7"};
    landform::Survey survey{10.,CardinalHeights{12,8,8,12}};
    survey.elevation.validity = "Synthetic height field";
    survey.elevation.resolutionM = 2;
    landform::registerProviders(providers,1,[&](graph::Sample& s, graph::Entry& e) {
        ++calls;
        CHECK(s.point.frame == e.id && s.point.metres == point.metres);
        CHECK(s.point.seconds == -12 && s.point.reality == "fixture" && s.point.revision == "7");
        return survey;
    });
    CHECK(providers.find("bodies.site-curvature")->unit == "1/m");
    CHECK(providers.find("bodies.site-aspect")->unit == "degree");
    CHECK(providers.find("bodies.site-grade")->revision == "1");
    graph::Sample plane(world,providers,point);
    const auto& bearing = plane.inspect("plot","bodies.site-aspect");
    CHECK(bearing.value.number == 315 && bearing.resolutionM == 8);
    CHECK(bearing.validity == survey.elevation.validity);
    CHECK(plane.get("plot","bodies.site-grade-east").number == .5);
    CHECK(plane.get("plot","bodies.site-grade-north").number == -.5);
    CHECK(plane.get("plot","bodies.site-grade").number == std::sqrt(.5));
    CHECK(plane.get("plot","bodies.site-curvature").number == 0);
    CHECK(plane.get("plot","bodies.site-relief").number == 4);
    CHECK(plane.inspect("plot","bodies.site-elevation").resolutionM == 2);
    CHECK(calls == 1);

    // Same seed, footprint and cardinal heights. Move only the centre.
    survey.cardinal = CardinalHeights{10,10,10,10};
    survey.elevation.resolutionM = 20;
    for (const double offset : {-1.,0.,1.}) {
        survey.elevation.value.number = 10+offset;
        graph::Sample site(world,providers,point);
        CHECK(site.inspect("plot","bodies.site-aspect").status == Status::Inapplicable);
        CHECK(site.get("plot","bodies.site-grade").is() && site.get("plot","bodies.site-grade").number == 0);
        const auto& curve = site.inspect("plot","bodies.site-curvature");
        CHECK(curve.value.is() && curve.value.number == -offset/4 && curve.resolutionM == 20);
        CHECK(site.get("plot","bodies.site-relief").number == std::abs(offset));
    }
    point.radius = 8;
    const auto read = [&](const char* name) {return graph::Sample(world,providers,point).inspect("plot",name);};
    CHECK(read("bodies.site-curvature").value.number == -1./16);
    survey.cardinal->eastM = std::numeric_limits<double>::quiet_NaN();
    CHECK(read("bodies.site-relief").status == Status::Unknown);
    survey.cardinal.reset();
    CHECK(read("bodies.site-grade").status == Status::Missing);
    CHECK(read("bodies.site-elevation").value.number == 11);
    survey.elevation = Observation::absent(Status::Unknown,"No terrain measurement");
    CHECK(read("bodies.site-grade-east").status == Status::Unknown);
    CHECK(read("bodies.site-curvature").value.none == "No terrain measurement");
    point.radius = 0;
    const int before = calls;
    CHECK(read("bodies.site-grade").status == Status::Inapplicable);
    CHECK(calls == before);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
