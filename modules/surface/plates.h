#pragma once
#include <QString>
#include <algorithm>
#include <cmath>
#include <optional>

namespace surface {
// The built-in plates scene, its surveyed starts and its address must
// agree. Partial seas use the available integer-percent start table.
constexpr double terrainRadiusM = 6371000.;
constexpr int usualSea = 71, leastSea = 3, mostSea = 95;

struct PlateSea {
    int percent;
    QString share() const { return QString::number(percent / 100., 'g', 2); }
    QString terrain() const { return percent == usualSea ? "1-plates" : "1-plates-sea" + share(); }
};
inline PlateSea plateSea(std::optional<double> fraction, bool continuous = false) {
    if (continuous && fraction == 1.) return {100};
    return {fraction ? std::clamp(int(std::lround(100 * *fraction)), leastSea, mostSea) : usualSea};
}
} // namespace surface
