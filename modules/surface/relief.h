#pragma once

// Body-fixed morphology shared by the portrait and metric terrain queries.
// No dependency on Qt, the display palette, or the viewer.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace surface::relief {
using V = std::array<double, 3>;
inline V operator+(V a, const V& b) { for (int k = 0; k < 3; ++k) a[k] += b[k]; return a; }
inline V operator*(V a, double s) { for (double& x : a) x *= s; return a; }
inline double dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// ---- Odds and noise
inline uint64_t stir(uint64_t x) { x += 0x9e3779b97f4a7c15; x = (x ^ x >> 30) * 0xbf58476d1ce4e5b9; x = (x ^ x >> 27) * 0x94d049bb133111eb; return x ^ x >> 31; }
struct Odds {
    uint64_t seed;
    double operator()(const std::string& what, int which = 0) const { // from 0 to 1
        uint64_t h = seed;
        for (const char c : what) h = stir(h ^ uint8_t(c));
        return double(stir(h ^ uint64_t(which) * 0x9e37) >> 11) / 9007199254740992.;
    }
    V way(const std::string& what, int which) const { // evenly over the ball
        const double z = 2 * (*this)(what + ".z", which) - 1, a = 2 * M_PI * (*this)(what + ".a", which), r = std::sqrt(1 - z * z);
        return {r * std::cos(a), z, r * std::sin(a)};
    }
};
inline double noise(const V& p, uint64_t seed) {
    const int64_t i[3] = {int64_t(std::floor(p[0])), int64_t(std::floor(p[1])), int64_t(std::floor(p[2]))};
    double f[3], sum = 0;
    for (int k = 0; k < 3; ++k) { const double t = p[k] - double(i[k]); f[k] = t * t * (3 - 2 * t); }
    for (int c = 0; c < 8; ++c) {
        uint64_t h = seed;
        double w = 1;
        for (int k = 0; k < 3; ++k) h = (h ^ uint64_t(i[k] + (c >> k & 1))) * 0x9e3779b97f4a7c15, h ^= h >> 29, w *= c >> k & 1 ? f[k] : 1 - f[k];
        sum += w * double(h * 0xbf58476d1ce4e5b9 >> 11) / 4503599627370496.;
    }
    return sum - 1; // from -1 to 1
}
inline double rough(V p, int octaves, uint64_t seed) {
    double sum = 0, part = .5;
    for (int k = 0; k < octaves; ++k, part *= .5, p = p * 2.03) sum += part * noise(p, seed + k);
    return sum;
}

inline uint64_t bodySeed(uint64_t starSeed, const std::string& id) {
    uint64_t seed = stir(starSeed);
    for (const char c : id) seed = stir(seed ^ uint8_t(c));
    return seed;
}

inline bool icySurface(const std::string& material, double ice, double kelvin) {
    return material != "rock" || (ice > .02 && kelvin < 170);
}

struct Crater { V at; double wide, deep, bright; };
struct Shape {
    uint64_t grain = 0;
    bool air = false, icy = false;
    std::vector<Crater> craters;

    Shape() = default;
    Shape(const Odds& odds, bool holdsAir, bool ice, double age)
        : grain(stir(odds.seed)), air(holdsAir), icy(ice) {
        // Craters: as many as the age has left. Air and a young surface wipe them away.
        const double worn = air ? .12 : 1, fresh = !icy ? 1 : .25 + .75 * odds("old ice");
        const int count = int(260 * std::clamp(age / 4.5, .1, 2.) * worn * fresh);
        for (int k = 0; k < count; ++k) {
            // The number above a size falls with its square.
            const double wide = std::min(.33, .022 / std::sqrt(std::max(1e-4, odds("crater", k))));
            craters.push_back({odds.way("crater", k), wide, wide > .12 ? .14 : .27, odds("rays", k) < .035 && wide < .1 ? .5 : 0});
        }
    }

    double land(const V& p) const {
        const V bend{noise(p * 1.7, grain + 90), noise(p * 1.7, grain + 91), noise(p * 1.7, grain + 92)};
        return rough(p * 1.6 + bend * .2, 6, grain); // more would fold the ground over itself
    }

    // How deep a place lies in craters, below 0, or how high on their edges.
    double cratered(const V& p) const {
        double h = 0;
        for (const auto& c : craters) {
            const double near = dot(p, c.at);
            if (near < 1 - 1.3 * c.wide * c.wide) continue;
            const double r = std::sqrt(std::max(0., 2 - 2 * near)) / c.wide;
            h += c.deep * c.wide * (r < 1 ? 1.6 * (r * r - 1) + .35 : .35 * std::exp(-9 * (r - 1) * (r - 1) - 3 * (r - 1)));
        }
        return h;
    }
    double height(const V& p, double level = -9.) const {
        // Keep the broad relief of ice subdued even where air can stay.
        // Impact rims and floors have their own independent scale.
        const double base = air ? (icy ? .035 : .10) * std::max(land(p), level)
                                : icy ? .035 * rough(p * 3, 6, grain + 20) : .05 * rough(p * 2.2, 6, grain + 20);
        return cratered(p) + base;
    }

    // Approximate load limit rho*g*h, with an additional bound for small
    // bodies where gravity alone permits relief comparable to the radius.
    double limitM(double radiusM, double gravity) const {
        const double strengthPa = icy ? 15e6 : 150e6;
        const double density = icy ? 920. : 3300.;
        return std::min(.02 * radiusM, strengthPa / (density * gravity));
    }

    // Signed elevation above the reference sphere. Preserve the order of
    // floors and rims while compressing the portrait's exaggerated extremes.
    double elevationM(const V& p, double limit) const {
        return limit * std::tanh(height(p) / .05);
    }
};
} // namespace surface::relief
