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

    // Longitude shifts of either half preserve each row's area. Use
    // unequal optical weights and a non-integral shift in both masks.
    field.profile = weather::OpticalProfile{1.002,.001,{.04,.22,.35,.39}};
    field.upper = Sheet::Drift{-1e-5,-.185};
    CHECK(std::abs(integral(field)/2-mean) < 1e-11);
    for (int lat=-90; lat<=90; lat+=10) {
        const auto column = weather::depthsAt(field,lat,-180,true);
        CHECK(std::abs(column.total-(.26*column.lower+.74*column.upper)) < 1e-12);
        CHECK(std::abs(column.total-depthAt(field,lat,180,true)) < 1e-10);
        if (std::abs(lat) == 90) CHECK(column.lower == column.upper);
    }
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
