#include "exposure.h"
#include <iostream>
#include <limits>
#include <string_view>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
bool near(double a, double b) { return std::abs(a-b) < 1e-10; }

template<class F>
void invalid(F run) {
    try { run(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected invalid geometry to be rejected");
}
}

int main() try {
    using exposure::analyze;
    using exposure::direct;
    // A change at the edge of the disk shades the same level receiver.
    std::vector<double> z(81,0);
    const auto flat = analyze(9,1,z,std::nullopt,1000);
    CHECK(flat.radiusM == 4 && flat.skyView == 1);
    CHECK(direct(flat,0,2,0) == 1);
    CHECK(direct(flat,0,-1,0) == 0 && direct(flat,1,0,0) == 0);
    CHECK(near(direct(flat,4,3,0),.6));
    z[4*9+8] = 4;
    const auto ridge = analyze(9,1,z,std::nullopt,1000);
    CHECK(ridge.gradeEast == 0 && ridge.gradeNorth == 0);
    CHECK(ridge.skyView > .9 && ridge.skyView < 1);
    CHECK(ridge.horizonDeg[0] == 0 && ridge.horizonDeg[54] == 0);
    const double angle = std::atan2(1004*std::cos(.004)-1000,1004*std::sin(.004));
    CHECK(near(ridge.horizonDeg[18],angle/exposure::degree));
    CHECK(direct(ridge,4,3,0) == 0 && near(direct(ridge,-4,3,0),.6));
    const auto blocked = exposure::project(ridge,4,3,0);
    CHECK(std::string_view(blocked.visibility) == "terrain");
    CHECK(blocked.azimuthDeg == 90 && blocked.horizonDeg == ridge.horizonDeg[18]);
    CHECK(blocked.elevationDeg > 0 && blocked.elevationDeg < *blocked.horizonDeg);
    CHECK(std::string_view(exposure::project(ridge,-4,3,0).visibility) == "lit");
    CHECK(std::string_view(exposure::project(ridge,4,-3,0).visibility) == "below-horizontal");
    const auto overhead = exposure::project(ridge,0,1,0);
    CHECK(!overhead.azimuthDeg && !overhead.horizonDeg && near(overhead.elevationDeg,90));
    CHECK(near(direct(ridge,3,4,0),.8));
    // The same ridge on a smaller sphere is below that source.
    const auto curved = analyze(9,1,z,std::nullopt,10);
    CHECK(curved.horizonDeg[18] < ridge.horizonDeg[18]);
    CHECK(near(direct(curved,4,3,0),.6));

    // Curvature lowers the uphill node's apparent angle below the local tilt.
    // Light above the horizon can still strike the back of the slope.
    const auto tilted = analyze(3,1,{-1,0,1,-1,0,1,-1,0,1},std::nullopt,1.1);
    CHECK(tilted.horizonDeg[18] > 0 && tilted.horizonDeg[18] < 20);
    CHECK(direct(tilted,2,1,0) == 0 && direct(tilted,-2,1,0) > .9);

    // Face the same source from opposite slopes at the same elevation.
    for (const double sign : {-1.,1.}) {
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 9; ++x) z[y*9+x] = sign*(x-4) + .5*(y-4);
        const auto slope = analyze(9,2,z,std::nullopt,5000);
        CHECK(slope.gradeEast == sign*.5 && slope.gradeNorth == .25);
        CHECK(near(direct(slope,1,1,0),(1-sign*.5)/std::sqrt(2*1.3125)));
        CHECK(near(direct(slope,-sign*.5,1,-.25),1));
        CHECK(near(direct(slope,0,1,0),1/std::sqrt(1.3125)));
        CHECK(direct(slope,0,.1,1) == 0);
    }

    // A north ridge shields both sides of the 0/360 degree seam.
    z.assign(81,0);
    z[7*9+4] = 3;
    const auto north = analyze(9,1,z,std::nullopt,1000);
    CHECK(north.horizonDeg[0] > north.horizonDeg[1]);
    CHECK(near(north.horizonDeg[71],north.horizonDeg[1]));
    for (const double sign : {-1.,1.}) {
        const double az = sign*2.5*exposure::degree;
        const double el = .5*(north.horizonDeg[0]+north.horizonDeg[1])*exposure::degree;
        CHECK(direct(north,std::sin(az),std::tan(el-.001),std::cos(az)) == 0);
        CHECK(direct(north,std::sin(az),std::tan(el+.001),std::cos(az)) > 0);
    }
    // Raising the sea hides the submerged part of the ridge's flank.
    z[7*9+5] = -100;
    const auto coast = analyze(9,1,z,-1,1000);
    const auto dry = analyze(9,1,z,std::nullopt,1000);
    CHECK(coast.horizonDeg[1] > dry.horizonDeg[1]);
    CHECK(coast.skyView < dry.skyView);
    CHECK(coast.horizonDeg[0] == dry.horizonDeg[0]);
    CHECK(analyze(9,1,z,-1,1000).horizonDeg == coast.horizonDeg);

    const double nan = std::numeric_limits<double>::quiet_NaN();
    invalid([&]{ direct(flat,0,0,0); });
    invalid([&]{ direct(flat,nan,-1,0); });
    invalid([&]{ analyze(1,1,{0},std::nullopt,1000); });
    invalid([&]{ analyze(4,1,std::vector<double>(16),std::nullopt,1000); });
    invalid([&]{ analyze(7,1,z,std::nullopt,1000); });
    invalid([&]{ analyze(9,0,z,std::nullopt,1000); });
    invalid([&]{ analyze(9,1,z,0,1000); });
    invalid([&]{ analyze(9,1,z,1,1000); });
    invalid([&]{ analyze(9,1,z,nan,1000); });
    invalid([&]{ analyze(9,1,z,std::nullopt,-1); });
    invalid([&]{ analyze(9,1,z,std::nullopt,100); });
    invalid([&]{ analyze(9,500,z,std::nullopt,1000); });
    z.front() = nan;
    invalid([&]{ analyze(9,1,z,std::nullopt,1000); });
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
