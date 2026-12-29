#pragma once
#include "../../system/jet_scale.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace weather {
struct Sheet {
    double radiusRatio = 1, depth = 0, driftRadPerSec = 0, phaseRad = 0;
    static constexpr int width = 512, height = 256;
    std::vector<unsigned char> pixels;
};

namespace pattern {
constexpr double pi = 3.14159265358979323846;
inline double smooth(double u) { return u*u*(3-2*u); }
inline double blend(double a, double b, double f) { return a+(b-a)*f; }

// Interpolate a repeatable three-dimensional field on the unit sphere.
// Longitude is never used as a lattice coordinate, including at the seam.
inline double noise(uint64_t seed, double x, double y, double z) {
    int i = int(std::floor(x)), j = int(std::floor(y)), k = int(std::floor(z));
    const auto sample = [seed](int a, int b, int c) {
        uint64_t n = seed + uint64_t(a)*0x9e3779b97f4a7c15ULL + uint64_t(b)*0x632be59bd9b4e019ULL
                          + uint64_t(c)*0x94d049bb133111ebULL;
        n = (n^(n>>30))*0xbf58476d1ce4e5b9ULL;
        n = (n^(n>>27))*0x94d049bb133111ebULL;
        return double((n^(n>>31))>>40)/8388608. - 1.;
    };
    const double u = smooth(x-i), v = smooth(y-j), w = smooth(z-k);
    const auto row = [&](int b, int c) { return blend(sample(i,b,c),sample(i+1,b,c),u); };
    return blend(blend(row(j,k),row(j+1,k),v),blend(row(j,k+1),row(j+1,k+1),v),w);
}

// Use the same midlatitude length convention as the envelope provider.
// Available spin and equatorial flow set a band scale. The unresolved
// eddies are illustrative, frozen in a frame that drifts relative to land.
inline double bandCount(double radius, double spin, double speed) {
    if (!(spin > 0 && speed > 0)) return 0;
    const double beta = stars::jets::gradient(spin,radius,std::sqrt(0.5));
    return std::clamp(pi*radius/stars::jets::spacing(beta,speed),1.,48.);
}

inline double coverage(uint64_t key, double bands, double lat, double lon) {
    const double c = std::cos(lat), y = std::sin(lat), x = c*std::sin(lon), z = c*std::cos(lon);
    const double large = noise(key,4*x,4*y,4*z);
    const double fine = noise(key+1,11*x,11*y,11*z);
    const double bend = .078*large + .034*fine;
    // Vary the thickness within a jet. Higher harmonics follow its bend
    // so the fine streaks remain parallel through the broad eddies.
    const double wave = std::sin(bands*(lat+bend) + 2*pi*(key%65536)/65536.);
    const double phase = bands*(lat+bend);
    const double ribbon = std::sin(3*phase+fine) + .6*std::sin(5*phase+large);
    const double stripe = bands > 0 ? (.70*wave+.30*ribbon)*c : 0;
    const double shear = y + c*bend;
    const double clumps = noise(key+2,9*x,24*shear,9*z);
    const double detail = noise(key+3,23*x,53*shear,23*z);
    const double thread = noise(key+4,46*x,90*shear,46*z);
    const double density = .40 + .43*stripe + .22*large + .26*clumps + .19*detail + .10*thread;
    return smooth(std::clamp(density,0.,1.));
}
} // namespace pattern

// Conserve the area mean vertical optical depth after 8-bit quantisation.
// A quantised maximum is always 255 so depth is also the field peak.
inline bool distribute(Sheet& out, uint64_t key, double bands, double mean) {
    constexpr int w = Sheet::width, h = Sheet::height;
    std::vector<double> density(w*h);
    double peak = 0;
    for (int j=0; j<h; ++j) for (int i=0; i<w; ++i) {
        const double value = pattern::coverage(key,bands,pattern::pi*(.5-(j+.5)/h),
                                                2*pattern::pi*((i+.5)/w-.5));
        density[j*w+i] = value;
        peak = std::max(peak,value);
    }
    if (!(peak > 0)) return false;
    double sum = 0, area = 0;
    out.pixels.resize(w*h);
    for (int j=0; j<h; ++j) {
        const double weight = std::sin(pattern::pi*(j+.5)/h);
        for (int i=0; i<w; ++i) {
            const int index = j*w+i;
            out.pixels[index] = static_cast<unsigned char>(std::lround(255*density[index]/peak));
            sum += out.pixels[index]*weight;
        }
        area += w*weight;
    }
    out.depth = mean/(sum/(255*area));
    return std::isfinite(out.depth) && out.depth > 0;
}

// Bilinear centre of the equator at zero longitude, in the rotating host frame.
inline double originDepth(const Sheet& field) {
    constexpr int w = Sheet::width, h = Sheet::height;
    const double u = w*(.5-field.phaseRad/(2*pattern::pi))-.5;
    const int left = int(std::floor(u));
    const auto row = [&](int j) {
        return pattern::blend(field.pixels[j*w+(left+w)%w],field.pixels[j*w+(left+1+w)%w],u-left);
    };
    return (row(h/2-1)+row(h/2))/510*field.depth;
}
} // namespace weather
