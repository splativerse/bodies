#pragma once
#include "graph.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

namespace galaxy {
// Illustrative density tracers, in the galaxy's local disc frame. They have
// no stellar mass, brightness or independent entity identity.
using Point = std::array<double,3>;
struct Anchor { std::string id; Point at; };
struct Tracer { Point at; int component; };
struct Sample {
    std::vector<std::string> components; // empty name for the smooth distribution
    std::vector<Tracer> points;
    double medianRadius = 0;
};

// Each draw depends only on the galaxy and the draw index. A larger budget
// appends samples. Rejection in one draw cannot shift subsequent positions.
inline Sample sample(uint64_t seed, const std::string& id, const std::string& morphology,
                     double radius, std::vector<Anchor> arms, const std::string& core, size_t count) {
    const bool barred = morphology == "barred spiral";
    if (!(radius > 0) || !count || (!barred && morphology != "diffuse")) return {};
    if (barred && arms.empty()) return {}; // no measured arm directions
    std::sort(arms.begin(), arms.end(), [](const Anchor& a,const Anchor& b){ return a.id < b.id; });
    Sample result;
    result.components = {""};
    if (barred) {
        result.components.push_back(core);
        for (const auto& arm : arms) result.components.push_back(arm.id);
    }
    const auto key = graph::keyed(seed,"galaxy/v1/" + id);
    constexpr double tau = 6.283185307179586, pitch = tau/18, join = .22;
    const auto phase = [](const Anchor& a, double r) {
        const auto& p = a.at;
        return std::atan2(p[1],p[0]) + std::log(r/std::hypot(p[0],p[1]))/std::tan(pitch);
    };
    const double bar = barred ? phase(arms.front(),radius*join) : 0;
    std::vector<double> distances;
    result.points.reserve(count);
    for (size_t i=0; i<count; ++i) {
        std::minstd_rand rng(graph::keyed(key,std::to_string(i)));
        const auto uniform = [&] { return double(rng())/(1. + rng.max()); };
        const auto normal = [&] {
            const double r = std::sqrt(-2*std::log(uniform()));
            return r*std::cos(tau*uniform());
        };
        Point p;
        int component;
        do {
            component = 0;
            const double kind = uniform();
            if (!barred || kind < .12) {
                const double width = barred ? .067 : .38;
                p = {width*normal(),width*normal(),width*(barred ? .8 : .52)*normal()};
                if (barred) component = 1;
            } else if (kind < .25) {
                const double x = (2*uniform()-1)*join, y = normal()*.033;
                p = {x*std::cos(bar)-y*std::sin(bar),x*std::sin(bar)+y*std::cos(bar),normal()*.025};
            } else {
                // A planar exponential disc has radial PDF proportional to r exp(-r/h).
                const double first = uniform();
                const double r = -.24*std::log(first*uniform());
                double angle = tau*uniform(), z = 0;
                if (kind > .52 && r >= join) {
                    const size_t k = size_t(uniform()*arms.size());
                    const auto& arm = arms[k];
                    component = int(k)+2;
                    angle = phase(arm,r*radius) + normal()*.037/r;
                    z = arm.at[2]/radius;
                }
                const double sign = uniform() < .5 ? -1 : 1;
                p = {r*std::cos(angle),r*std::sin(angle),z - sign*.021*std::log(uniform())};
            }
        } while (std::hypot(p[0],p[1],p[2]) > 1);
        for (double& v : p) v *= radius;
        distances.push_back(std::hypot(p[0],p[1],p[2]));
        result.points.push_back({p,component});
    }
    const auto middle = distances.begin()+distances.size()/2;
    std::nth_element(distances.begin(),middle,distances.end());
    result.medianRadius = *middle;
    return result;
}
} // namespace galaxy
