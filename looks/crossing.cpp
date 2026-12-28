#include "crossing.h"
#include "../neighborhood/neighborhood.h"
#include "../system/glow.h"
#include <QJsonArray>
#include <QTextStream>
#include <algorithm>

QJsonObject looks::crossing(quint64 seed, const QString& destination) {
    using namespace places;
    const auto sky = neighborhood::of(seed);
    const auto target = std::find_if(sky.stars.begin(), sky.stars.end(),
        [&](const auto& s) { return s.id == destination.toStdString(); });
    if (target == sky.stars.end()) return {};

    // Scale to a local render frame and keep the entire route away from
    // the spherical frame's singularity. Positions in the catalogue are pc.
    constexpr double scale = 1e9;
    const Vec ahead = target->toward;
    const Vec side = unit(cross(ahead, std::abs(ahead[1]) < .95 ? Vec{0,1,0} : Vec{0,0,1}));
    const Vec up = unit(cross(side, ahead)), origin = up * 1e10;
    const double distance = target->distance;
    const Vec end = ahead * distance;
    const auto xyz = [](Vec v) { return QJsonArray{v[0], v[1], v[2]}; };
    const auto pose = [&](double fraction, Vec forward) {
        return QJsonObject{{"position",xyz(origin + end * (scale * fraction))},
                           {"forward",xyz(forward)}, {"up",xyz(up)}, {"focalLengthMm",22.}};
    };

    QString scene, lights;
    QTextStream out(&scene), stars(&lights);
    out.setRealNumberPrecision(16);
    stars.setRealNumberPrecision(9);
    out << "(physics off)\n(planet (seed 1) (ground off))\n"
           "(render (caustics off) (focal-length 22))\n(walk (height 1.8))\n"
           // The distant-disc pass shades relative to a reference illuminant.
           "(sun (toward 0 1 0) (color 1 1 1) (intensity 2) (ambient 0))\n"
           "(camera (at 0 90000000 0) (target 0 90000000 -1000))\n"
           "(far-lights \"passage.lights\")\n";

    // Resolve the nearest sources along the whole segment, including the
    // destination. Distant directions stay fixed for the duration of the trip.
    const auto closest = [&](Vec p) { return length(p - ahead * std::clamp(dot(p,ahead),0.,distance)); };
    std::vector<std::pair<double,size_t>> order;
    for (size_t i=0; i<sky.stars.size(); ++i) {
        const auto& s = sky.stars[i];
        order.emplace_back(closest(s.toward * s.distance), i);
    }
    std::sort(order.begin(),order.end());
    int moving = 0;
    for (auto [miss,i] : order) {
        const auto& s = sky.stars[i];
        const auto color = glow(s.temperature);
        const auto dir = s.toward;
        const bool arrival = &s == &*target;
        if (!arrival && (moving >= 96 || miss < 1e-6)) {
            // Fixed night gain for a visibility chart. Preserve the catalogue
            // magnitude ordering, without changing exposure on the next body.
            constexpr double nightGain = 150000.;
            stars << dir[0] << ' ' << dir[1] << ' ' << dir[2] << ' ' << std::min(1e6, nightGain*neighborhood::lux(s.magnitude))
                  << ' ' << color[0] << ' ' << color[1] << ' ' << color[2] << '\n';
            continue;
        }
        // Star discs are visibility proxies, never collision radii. Give
        // nearby lights a small angular footprint and bound work per pixel.
        const auto p = origin + dir * (scale*s.distance);
        const double radius = arrival ? .0025*distance : std::min(.002*s.distance, .004*miss);
        if (length(p) <= radius*scale + 7e6) continue;
        const auto lit = dir * -1;
        out << "(distant " << QString::fromStdString(s.id) << " (at " << p[0] << ' ' << p[1] << ' ' << p[2]
            << ") (r " << std::max(1.,radius*scale) << ") (color " << color[0] << ' ' << color[1] << ' ' << color[2]
            << ") (light (toward " << lit[0] << ' ' << lit[1] << ' ' << lit[2] << ") (strength 2.5)))\n";
        ++moving;
    }
    return {{"revision",1},{"catalogue",QString::number(seed)},{"host",destination},
            {"systemSeed",QString::number(target->systemSeed)},{"scene",scene},{"lights",lights},
            {"origin",xyz(origin)},{"unitsPerPc",scale},{"distancePc",distance},{"moving",moving},
            {"start",pose(0,unit(ahead + side*.42))},{"end",pose(.988,ahead)}};
}
