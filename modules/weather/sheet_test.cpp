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
    // The original whole-sphere control keeps its pixel-centre weighting.
    CHECK(weather::distribute(field,859,12,mean));
    const int w = field.width, h = field.height;
    double pixels = 0, area = 0;
    for (int j=0; j<h; ++j) {
        const double weight = std::cos((90-180*(j+.5)/h)*degree);
        for (int i=0; i<w; ++i) pixels += field.pixels[j*w+i]*weight;
        area += w*weight;
    }
    CHECK(std::abs(field.depth*pixels/(255*area)-mean) < 1e-11);
    for (int lat : {-100,-37,1,95,100})
        CHECK(!weather::distribute(field,859,12,mean,lat));

    field.thicknessRatio = .001;
    weather::addDetail(field,317);
    CHECK(field.detail.repeats > 0);
    for (int lat=-90; lat<=90; lat+=10) {
        field.phaseRad = .37;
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
    field.phaseRad = 0;
    CHECK(weather::distribute(field,859,12,mean,0));
    const auto stationary = field;
    field.phaseRad = 45*degree;
    CHECK(weather::distribute(field,859,12,mean,0));
    CHECK(field.pixels == stationary.pixels && field.depth == stationary.depth);
    CHECK(depthAt(field,0,45,true) == depthAt(stationary,0,0,true));
    CHECK(depthAt(field,0,45,true) != depthAt(stationary,0,45,true));
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
