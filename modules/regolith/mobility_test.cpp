#include "mobility.h"
#include <iostream>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

int main() try {
    using namespace graph;
    Module module;
    module.root = "plot";
    module.kinds.push_back({1,"plot"});
    Point point{"plot",{0,0,1},-12,4,2,"fixture","7"};
    Observation friction = .25, resistance = .5, along = 2., normal = 6., depth = 1.;
    along.resolutionM = normal.resolutionM = 8;
    depth.resolutionM = 64;
    friction.resolutionM = 16;
    resistance.resolutionM = 12;
    Providers providers;
    const auto input = [&](std::string name, std::string unit, Observation& source) {
        providers.add({name,unit,1,[&source](auto&,auto&) { return source; },true,true});
    };
    input("bodies.slope-downhill","m/s2",along);
    input("bodies.slope-normal","m/s2",normal);
    input("bodies.loose-friction","1",friction);
    input("bodies.loose-resistance","m/s2",resistance);
    auto incomplete = providers;
    for (const auto& wrong : {std::string(),std::string("kg")}) {
        if (!wrong.empty()) input("bodies.loose-depth",wrong,depth);
        bool rejected = false;
        try { regolith::registerMobility(module,providers,1); }
        catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected && module.extensions.empty() && !providers.find("bodies.slope-excess"));
    }
    providers = incomplete;
    input("bodies.loose-depth","m",depth);
    regolith::registerMobility(module,providers,1);
    Graph world(module,7);
    const auto read = [&](const char* name = "bodies.loose-active") {
        Sample s(world,providers,point);
        return Observation(s.inspect("plot",name));
    };
    CHECK(read().value.number == 0 && read().status == Status::Available);
    resistance.value = .25;
    CHECK(read("bodies.slope-excess").value.number == .25);
    CHECK(read().value.number == 1 && read().resolutionM == 8);
    depth.value = 0.;
    CHECK(read().value.number == 0 && read("bodies.slope-excess").value.number == .25);
    resistance = Observation::absent(Status::Unknown,"No strength reading");
    CHECK(read("bodies.slope-excess").status == Status::Unknown);
    CHECK(read().status == Status::Available && read().value.number == 0);
    depth.value = 1.;
    CHECK(read().status == Status::Unknown);
    resistance = 0.;
    resistance.resolutionM = 7;
    CHECK(read().status == Status::Unsupported);
    resistance.resolutionM = 10;
    normal.resolutionM = 10;
    CHECK(read().status == Status::Unsupported);
    normal.resolutionM = 8;
    friction.value = "invalid";
    CHECK(read().status == Status::Unsupported);
    friction.value = 0.;
    CHECK(read("bodies.slope-excess").value.number == 2);
    depth = Observation::absent(Status::Unknown,"No stock");
    CHECK(read().status == Status::Unknown && read("bodies.slope-excess").value.number == 2);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
