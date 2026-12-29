#include "regional.h"
#include <iostream>
#include <limits>
#include <stdexcept>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
using weather::RegionalDepths;
using weather::Sheet;
using weather::depthAt;
constexpr double degree = weather::pattern::pi/180;

// Integrate the filtered depth directly, clipping each linear interval to
// the requested latitude limits. A uniformly spaced parallel still sums
// exactly after a non-integral longitude shift.
double integral(const Sheet& field, double south, double north) {
    const auto parallel = [&](double lat) {
        double sum = 0;
        for (int i=0; i<field.width; ++i)
            sum += depthAt(field,lat,360*(i+.5)/field.width-180);
        return sum*std::cos(lat*degree)/field.width;
    };
    double result = 0;
    for (int j=0; j<=field.height && south<north; ++j) {
        const double edge = std::min(north,180*(j+.5)/field.height-90);
        if (edge <= south) continue;
        const double mid = (south+edge)/2, half = (edge-south)/2;
        const double offset = half*std::sqrt(.6);
        result += half*degree*(5*parallel(mid-offset)+8*parallel(mid)+5*parallel(mid+offset))/9;
        south = edge;
    }
    return result;
}

void verify(const Sheet& field, const RegionalDepths& means) {
    CHECK(field.width == 1024 && field.height == 512 && field.precision == 16);
    CHECK(*std::max_element(field.pixels.begin(),field.pixels.end()) == 65535);
    double total = 0, target = 0, worst = 0;
    for (int k=0; k<19; ++k) {
        const int lat = 10*k-90;
        const int south = std::max(-90,lat-5), north = std::min(90,lat+5);
        const double area = std::sin(north*degree)-std::sin(south*degree);
        const double measured = integral(field,south,north);
        const double mean = means[k].value_or(0);
        if (mean == 0) {
            CHECK(measured == 0);
            for (int edge : {south,north})
                for (int i=0; i<field.width; ++i)
                    CHECK(depthAt(field,edge,360*(i+.5)/field.width-180) == 0);
        }
        worst = std::max(worst,std::abs(measured/area-mean)/field.depth);
        total += measured;
        target += area*mean;
        CHECK(std::abs(depthAt(field,lat,-180)-depthAt(field,lat,180)) < field.depth*1e-12);
    }
    for (int lat : {-90,90})
        for (int i=0; i<field.width; ++i)
            CHECK(depthAt(field,lat,360*(i+.5)/field.width-180) == depthAt(field,lat,0));
    std::cout << "Worst cell error / peak " << worst << ", total relative error "
              << std::abs(total/target-1) << '\n';
    CHECK(worst < 1e-6);
    CHECK(std::abs(total/target-1) < 1e-11);
}
}

int main() try {
    Sheet field;
    RegionalDepths means{};
    CHECK(!weather::distributeRegional(field,859,12,means));
    means.fill(0);
    CHECK(!weather::distributeRegional(field,859,12,means));
    means[9] = 1;
    for (double invalid : {-1.,std::numeric_limits<double>::max(),std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        means[0] = invalid;
        CHECK(!weather::distributeRegional(field,859,12,means));
    }

    // All boundaries between positive neighbours carry one continuous pattern.
    for (int k=0; k<19; ++k) means[k] = .1*(k+1);
    CHECK(weather::distributeRegional(field,859,12,means));
    verify(field,means);
    for (int edge=-85; edge<=85; edge+=10) {
        double sum = 0;
        for (int lon=-180; lon<180; ++lon) sum += depthAt(field,edge,lon);
        CHECK(sum > 0);
    }
    const auto original = field;
    field.phaseRad = .37;
    CHECK(weather::distributeRegional(field,859,12,means));
    CHECK(field.depth == original.depth && field.pixels == original.pixels);
    CHECK(weather::distributeRegional(field,860,12,means));
    CHECK(field.pixels != original.pixels);
    CHECK(weather::distributeRegional(field,859,0,means));
    CHECK(field.pixels != original.pixels);
    verify(field,means);

    // Both polar caps, an isolated band, dry and refused neighbours, and
    // a steep gradient down to traces smaller than a single byte.
    means.fill({});
    means.front() = .8;
    means[1] = 0;
    means[3] = .000003;
    means[4] = .00069;
    means[5] = .022;
    means[6] = .16;
    means[9] = 1.1;
    means[10] = 0;
    means[16] = 1e-12;
    means[17] = .025;
    means.back() = .3;
    CHECK(weather::distributeRegional(field,317,19,means));
    verify(field,means);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
