#pragma once
#include <sample.h>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace soil {

// Multiplier in [0,1] for the locally rootable fraction. Use one seed
// and continuous metre coordinates across neighbouring surveys.
double fineWeight(std::uint64_t seed, double eastM, double northM);

// Revision 1. One fixed coastal survey on the host. Coordinates are
// local tangent metres, with north increasing from the first row.
class FinePatch {
public:
    static constexpr int reach = 5, pitchM = 16;
    static constexpr int halfWidthM = reach*pitchM + pitchM/2;
    static constexpr double spacingM = .5;
    static constexpr int side = 1 + int(2*halfWidthM / spacingM);

    // One bodies.soil-rooting observation per cell, at indices -5..5.
    void observe(int x, int north, const graph::Observation& rooting);
    // Row-major fraction of ground with penetrable fines. Each step is 1/255.
    std::vector<std::uint8_t> resolve(std::uint64_t hostSeed) const;
    static double at(const std::vector<std::uint8_t>& field, double eastM, double northM);

private:
    static constexpr int width = 2*reach + 1;
    std::array<std::optional<double>, width*width> centres{};
    double envelope(double eastM, double northM) const;
};

} // namespace soil
