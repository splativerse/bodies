#include "sheet.h"
#include <iostream>
#include <stdexcept>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
using weather::Sheet;
using weather::depthAt;
constexpr double degree = weather::pattern::pi/180;


// Check the actual interpolated field independently of the row weights.
// Three-point Gauss quadrature between consecutive row centres (and poles).
double integral(const Sheet& field) {
    const int w = field.width, h = field.height;
    const auto parallel = [&](double lat) {
        double sum = 0;
        for (int i=0; i<w; ++i)
            sum += depthAt(field,lat,360*(i+.5)/w-180);
        return sum*std::cos(lat*degree)/w;
    };
    double total = 0, south = -90;
    for (int j=0; j<=h; ++j) {
        const double north = std::min(90.,180*(j+.5)/h-90);
        const double mid = (north+south)/2, half = (north-south)/2;
        const double offset = half*std::sqrt(.6);
        total += half*degree*(5*parallel(mid-offset)+8*parallel(mid)+5*parallel(mid+offset))/9;
        south = north;
    }
    return total;
}
}

int main() try {
    weather::IceMoment season;
    season.include(0,9000);
    season.include(1,2000);
    season.include(3,4000);
    CHECK(season.profiles == 2 && season.moment/season.mass == 3500);
    CHECK(weather::torqueFreeChange(.01,1e7,1e7) == 0);
    CHECK(std::abs(weather::torqueFreeChange(1.,1e8,1e8+1) + 2e-8) < 4e-16);

    // Choose humidity so that the dry ascent first saturates exactly
    // halfway through the first log-pressure step. The first pressure
    // trapezoid still contributes its original ice inventory.
    constexpr double radius = 6e6, k = .28, initial = 240, p = 80000, g = 10;
    const double ratio = std::exp2(-1./16);
    const double x = weather::pressurePa(initial*std::pow(ratio,k))/(p*ratio);
    weather::Profile dry;
    CHECK(weather::lift(p,radius,g,28,k,{initial,initial},{x,x},dry).empty());
    weather::Parcel parcel{initial,x};
    CHECK(weather::inventory(dry,g,radius,28,k,parcel));
    const auto profile = weather::opticalProfile(parcel,radius,radius);
    CHECK(profile);
    const double rise = 8.31446261815324*initial*(1-std::pow(ratio,k))/(.028*g*k);
    CHECK(std::abs(radius*(profile->radiusRatio-1-profile->thicknessRatio/2)-rise) < 1e-7);
    const double edge = rise+profile->thicknessRatio*radius/4;
    double below = 0;
    for (size_t i=1; i<parcel.levels.size(); ++i) {
        const auto& a = parcel.levels[i-1];
        const auto& b = parcel.levels[i];
        const double start = i == 1 ? rise : a.riseM;
        const double t = std::clamp((edge-start)/(b.riseM-start),0.,1.);
        below += (a.pressurePa-b.pressurePa)/g*t*
                 (a.iceMassFraction + t*(b.iceMassFraction-a.iceMassFraction)/2);
    }
    CHECK(std::abs(below-parcel.iceKgM2*profile->fractions[0]) < 1e-12);

    constexpr double mean = 1.125;
    Sheet field;
    for (int lat : {-100,-37,1,95,100})
        CHECK(!weather::distribute(field,859,12,mean,lat));

    field.thicknessRatio = .001;
    weather::addDetail(field,317);
    CHECK(field.detail.repeats > 0);
    // The supplied parcel covers the whole sphere. At either pole the
    // clamped row represents one point, even when the pattern has moved.
    field.phaseRad = .37;
    CHECK(weather::distribute(field,859,12,mean));
    CHECK(field.width == 512 && field.height == 256);
    CHECK(*std::max_element(field.pixels.begin(),field.pixels.end()) == 255);
    for (int pole : {-90,90}) {
        const double depth = depthAt(field,pole,0);
        for (int i=0; i<field.width; ++i) {
            const double lon = 360*(i+.5)/field.width-180;
            CHECK(depthAt(field,pole,lon) == depth);
            CHECK(depthAt(field,pole,lon,true) == depth);
        }
    }
    CHECK(std::abs(integral(field)/2-mean) < 1e-11);
    for (int lat=-90; lat<=90; lat+=10)
        CHECK(std::abs(depthAt(field,lat,-180,true)-depthAt(field,lat,180,true)) < 1e-10);

    field.profile = weather::OpticalProfile{1.002,.001,{.04,.22,.35,.39}};
    // Include partial pole fade and the date line. The same detail
    // sample must drive both the optical depth and the local faces.
    const auto original = field;
    field.taper = .75;
    for (int lat : {-90,-87,0,87,90}) {
        const auto left = weather::depthsAt(field,lat,-180,true);
        const auto right = weather::depthsAt(field,lat,180,true);
        CHECK(std::abs(left.insetFraction-right.insetFraction) < 1e-10);
        if (std::abs(lat) == 90) CHECK(left.insetFraction == 0 && right.insetFraction == 0);
        const double u = -field.phaseRad/(2*weather::pattern::pi), v = .5-lat/180.;
        const double d = weather::bilinear(field.detail,u*field.detail.repeats,v*field.detail.repeats/2,true);
        const double t = std::min(1.,10*std::cos(lat*degree));
        CHECK(std::abs(left.insetFraction-.75*t*t*(3-2*t)*(1-d)) < 1e-12);
        CHECK(left.total == depthAt(original,lat,-180,true));
        const auto& profile = *field.profile;
        const auto [base,top] = profile.bounds(left.insetFraction);
        const double width = profile.thicknessRatio;
        CHECK(base >= profile.radiusRatio-width/2 && top <= profile.radiusRatio+width/2);
        CHECK(std::abs((top-base)/width-(1-left.insetFraction)) < 1e-12);
        // Integrate the contracted bins in bulk radii. Neither depth
        // nor its first moment around the centre of the body may move.
        double depth = 0, moment = 0, expected = 0;
        for (int i = 0; i < 4; ++i) {
            const double share = left.total*profile.fractions[i];
            const double extinction = share*4/width/(1-left.insetFraction);
            const double binDepth = extinction*(top-base)/4;
            depth += binDepth;
            moment += binDepth*(base+(i+.5)*(top-base)/4);
            expected += share*(profile.radiusRatio-width/2+(i+.5)*width/4);
        }
        CHECK(std::abs(depth-left.total) < 1e-11 && std::abs(moment-expected) < 1e-11);
    }
    field.taper.reset();

    // Longitude shifts of either half preserve each row's area. Use
    // unequal optical weights and a non-integral shift in both masks.
    field.upper = Sheet::Drift{-1e-5,-.185};
    CHECK(std::abs(integral(field)/2-mean) < 1e-11);
    for (int lat=-90; lat<=90; lat+=10) {
        const auto column = weather::depthsAt(field,lat,-180,true);
        CHECK(std::abs(column.total-(.26*column.lower+.74*column.upper)) < 1e-12);
        CHECK(std::abs(column.total-depthAt(field,lat,180,true)) < 1e-10);
        if (std::abs(lat) == 90) CHECK(column.lower == column.upper);
    }
    // Flow translates each row as a whole. The fine tiles keep their
    // individual phases, even when the winds coincide at the epoch.
    for (double seconds : {0., 37000., -37000.}) {
        field.phaseRad = seconds*1e-5;
        field.upper->phaseRad = seconds*field.upper->radPerSec;
        field.flow = weather::flowAt(1e-5,field.upper->radPerSec,.75,seconds);
        CHECK(field.flow);
        CHECK(std::abs(integral(field)/2-mean) < 1e-11);
        bool different = false;
        for (int lat=-90; lat<=90; lat+=10) {
            const auto coarse = weather::depthsAt(field,lat,-180);
            CHECK(coarse.lower == coarse.upper && coarse.lower == coarse.total);
            const auto column = weather::depthsAt(field,lat,-180,true);
            CHECK(std::abs(column.total-depthAt(field,lat,180,true)) < 1e-10);
            if (std::abs(lat) == 90) CHECK(column.lower == column.upper);
            different |= column.lower != column.upper;
        }
        CHECK(different);
    }
    field.flow.reset();
    field.upper.reset();
    field.profile.reset();

    for (int lat=-90; lat<=90; lat+=10) {
        CHECK(weather::distribute(field,859,12,mean,lat));
        const int w = field.width, h = field.height;
        CHECK(*std::max_element(field.pixels.begin(),field.pixels.end()) == 255);
        const double south = std::max(-90,lat-5)*degree, north = std::min(90,lat+5)*degree;
        CHECK(std::abs(integral(field)/(std::sin(north)-std::sin(south))-mean) < 1e-11);
        for (int j=0; j<h; ++j) {
            const double centre = 90-180*(j+.5)/h;
            if (std::abs(centre-lat) <= 5) continue;
            for (int i=0; i<w; ++i) CHECK(field.pixels[j*w+i] == 0);
        }
        for (int i=0; i<w; ++i) {
            const double lon = 360*(i+.5)/w-180;
            for (int edge : {lat-5,lat+5}) if (std::abs(edge) < 90) {
                CHECK(depthAt(field,edge,lon) == 0);
                CHECK(depthAt(field,edge,lon,true) == 0);
            }
            if (std::abs(lat) == 90)
                CHECK(depthAt(field,lat,lon,true) == depthAt(field,lat,0,true));
        }
        CHECK(std::abs(depthAt(field,lat,-180,true)-depthAt(field,lat,180,true)) < 1e-10);
    }
    for (auto latitude : {std::optional<int>{},std::optional<int>{0}}) {
        field.phaseRad = 0;
        CHECK(weather::distribute(field,859,12,mean,latitude));
        const auto stationary = field;
        for (int shift : {45,-45,0}) {
            field.phaseRad = shift*degree;
            CHECK(weather::distribute(field,859,12,mean,latitude));
            CHECK(field.pixels == stationary.pixels && field.depth == stationary.depth);
            CHECK(depthAt(field,0,shift,true) == depthAt(stationary,0,0,true));
            if (shift) CHECK(depthAt(field,0,shift,true) != depthAt(stationary,0,shift,true));
        }
    }
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
