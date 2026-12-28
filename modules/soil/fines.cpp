#include "fines.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace soil {
namespace {
constexpr double flooded = -1.;

// Interpolate the same labelled lattice at every query. Distinct hashes
// for the two axes avoid symmetry around the diagonal.
double band(std::uint64_t seed, double x, double y) {
    const auto i = std::int64_t(std::floor(x)), j = std::int64_t(std::floor(y));
    const auto smooth = [](double t) { return t*t*(3-2*t); };
    const double u = smooth(x-i), v = smooth(y-j);
    const auto row = [&](std::int64_t z) {
        const auto key = graph::mixed(seed ^ std::uint64_t(z));
        const auto draw = [&](std::int64_t column) {
            return double(graph::mixed(key ^ std::uint64_t(column)) >> 11) * 0x1p-53;
        };
        return (1-u)*draw(i) + u*draw(i+1);
    };
    return (1-v)*row(j) + v*row(j+1);
}
} // namespace

double fineWeight(std::uint64_t seed, double x, double z) {
    if (!(std::abs(x)<=1e9 && std::abs(z)<=1e9))
        throw std::invalid_argument("Fine material requires local metric coordinates");
    // Illustrative clusters. Rotate the short band to break up alignment.
    const double broad = band(seed,x/4,z/4);
    const double fine = band(graph::mixed(seed),(.8*x+.6*z)/.75,(.8*z-.6*x)/.75);
    return .73*broad + .27*fine;
}

void FinePatch::observe(int x, int north, const graph::Observation& rooting) {
    if (x < -reach || x > reach || north < -reach || north > reach)
        throw std::invalid_argument("Soil centre outside the survey");
    auto& slot = centres[(north+reach)*width + x+reach];
    if (slot) throw std::invalid_argument("Duplicate soil centre");
    if (rooting.status == graph::Status::Inapplicable) {
        slot = flooded;
        return;
    }
    const auto& value = rooting.value;
    if (rooting.status != graph::Status::Available || !value.is() || value.isText || !value.list.empty()
        || !(value.number >= 0 && value.number <= 1)
        || (rooting.resolutionM && !(*rooting.resolutionM > 0 && std::isfinite(*rooting.resolutionM))))
        throw std::invalid_argument("Need a known rootable fraction for each exposed centre");
    slot = value.number;
}

double FinePatch::envelope(double eastM, double northM) const {
    // Hold the last centre over the outer half cell. Exclude flooded
    // centres from both sums. A measured zero still carries weight.
    const double x = std::clamp(eastM/pitchM+reach,0.,double(width-1));
    const double y = std::clamp(northM/pitchM+reach,0.,double(width-1));
    const int i = std::min(int(x),width-2), j = std::min(int(y),width-2);
    const double u = x-i, v = y-j;
    double sum = 0, total = 0;
    for (int dz=0; dz<2; ++dz) for (int dx=0; dx<2; ++dx) {
        const double share = *centres[(j+dz)*width+i+dx];
        if (share == flooded) continue;
        const double weight = (dx ? u : 1-u)*(dz ? v : 1-v);
        sum += weight*share;
        total += weight;
    }
    return total > 0 ? sum/total : 0.;
}

std::vector<std::uint8_t> FinePatch::resolve(std::uint64_t hostSeed) const {
    for (const auto& centre : centres)
        if (!centre) throw std::invalid_argument("Incomplete soil survey");
    const auto seed = graph::keyed(hostSeed,"bodies.soil.fines/1");
    std::vector<std::uint8_t> field(side*side);
    for (int j=0; j<side; ++j) for (int i=0; i<side; ++i) {
        const double x = i*spacingM-halfWidthM, z = j*spacingM-halfWidthM;
        const double share = envelope(x,z)*fineWeight(seed,x,z);
        field[j*side+i] = std::uint8_t(255*share);
    }
    return field;
}

double FinePatch::at(const std::vector<std::uint8_t>& field, double eastM, double northM) {
    if (field.size() != side*side || !(std::abs(eastM) <= halfWidthM && std::abs(northM) <= halfWidthM))
        throw std::invalid_argument("Invalid soil grid or position outside the survey");
    const double x = (eastM+halfWidthM)/spacingM, z = (northM+halfWidthM)/spacingM;
    const int i = std::min(int(x),side-2), j = std::min(int(z),side-2);
    const double u = x-i, v = z-j;
    const auto row = [&](int y) { return (1-u)*field[y*side+i] + u*field[y*side+i+1]; };
    return ((1-v)*row(j) + v*row(j+1))/255.;
}
} // namespace soil
