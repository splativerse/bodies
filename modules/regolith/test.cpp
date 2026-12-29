#include "regolith.h"
#include <limits>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

int main() {
    constexpr regolith::Scenario mobile{.5,8};
    for (const double level : {0.,-3000.}) {
        const auto sample = [level](double depth, double mobility) {
            return regolith::exchange({depth,mobility},8,level,level+4,
                {level+3,level+4,level+3.5,level+4});
        };
        CHECK(sample(.5,0).depthM == .5);
        CHECK(sample(.5,0).mobilityBoundM == 0);
        CHECK(sample(0,8).depthM == 0);
        CHECK(sample(0,8).mobilityBoundM == 0);
        CHECK(sample(.5,8).depthM == .3125);
        CHECK(sample(.5,8).mobilityBoundM == .1875);
        CHECK(sample(.5,4).depthM == .40625);
        // At 0 and 8 m² the two opposing edges cancel. The steeper
        // reaches its cap first at 8/3 m², while the other moves 1/24 m.
        for (const double direction : {-1.,1.}) {
            const double c = level+5;
            const auto opposed = regolith::exchange(mobile,8,level,c,
                {c,c-direction,c+3*direction,c});
            CHECK(opposed.depthM == .5);
            CHECK(std::abs(opposed.mobilityBoundM-1./12) < 1e-15);
        }
        // Closed patch. Outside neighbours have the same height as the edge cell.
        const double z[] = {20,6,3,2, 8,3,2,-30, 5,1,0,-1000};
        double in=0, out=0, total=0;
        for (int i=0;i<12;++i) {
            const double c = level+z[i];
            const auto r = regolith::exchange(mobile,2,level,c,{
                i%4 ? level+z[i-1] : c,i%4<3 ? level+z[i+1] : c,
                i>=4 ? level+z[i-4] : c,i<8 ? level+z[i+4] : c});
            CHECK(r.depthM >= 0 && r.outgoingM <= .5);
            if (z[i] <= 0) CHECK(!r.outgoingM);
            in+=r.incomingM;
            out+=r.outgoingM;
            total+=r.depthM;
        }
        CHECK(in>0 && in==out && total==9*.5);
    }
    const auto ridge=regolith::exchange(mobile,4,0,5,{4,4,4,4});
    const auto hollow=regolith::exchange(mobile,4,0,5,{6,6,6,6});
    const auto plane=regolith::exchange(mobile,4,0,5,{6,4,5,5});
    CHECK(ridge.depthM==0 && hollow.depthM==1 && plane.depthM==.5);
    CHECK(ridge.mobilityBoundM==.5 && hollow.mobilityBoundM==.5 && plane.mobilityBoundM==0);
    // The exchange can be smaller than one representable change in depth.
    const auto tiny=regolith::exchange(mobile,8,0,1,{1,1,1,std::nextafter(1.,2.)});
    CHECK(tiny.depthM==.5 && tiny.mobilityBoundM==std::numeric_limits<double>::epsilon()/8);
    const auto shelf=regolith::exchange(mobile,8,0,-5,{.25,-2,-5,0});
    CHECK(shelf.wetSamples==4 && shelf.depthM==.03125 && shelf.outgoingM==0);
    CHECK(shelf.mobilityBoundM==.03125);
    try {
        regolith::exchange(mobile,4,0,5,{6,4,std::numeric_limits<double>::quiet_NaN(),5});
        CHECK(false);
    } catch (const std::invalid_argument&) {}
}
