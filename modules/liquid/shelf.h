#pragma once
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace liquid {

// Bed and level share a vertical datum. Directions start at geographic
// north and run clockwise in the tangent chart. Each ray ends at the
// first interpolated shore or the edge of the square, whichever comes first.
struct Shelf {
    double depthM, grade;
    std::array<double,8> reachM{};
    std::array<bool,8> edge{};
};

inline Shelf survey(int side, double spacingM, const std::vector<double>& bedM, double levelM) {
    if (side < 3 || side > 31 || side%2 == 0 || bedM.size() != std::size_t(side*side) ||
        !(spacingM > 0 && std::isfinite(spacingM)))
        throw std::invalid_argument("Invalid shelf grid");
    for (const double z : bedM)
        if (!std::isfinite(levelM-z)) throw std::invalid_argument("Invalid shelf heights");
    const int mid = side*side/2;
    const double depth = levelM-bedM[mid];
    if (depth < 0) throw std::invalid_argument("Shelf centre above liquid");
    const double grade = std::hypot(bedM[mid+1]-bedM[mid-1],bedM[mid+side]-bedM[mid-side])/(2*spacingM);
    Shelf out{depth,grade};
    if (depth == 0) return out;

    constexpr int east[] = {0,1,1,1,0,-1,-1,-1};
    constexpr int north[] = {1,1,0,-1,-1,-1,0,1};
    for (int i = 0; i < 8; ++i) {
        const int stride = east[i]+side*north[i];
        const double step = spacingM*std::hypot(east[i],north[i]);
        double previous = depth;
        for (int k = 1; k <= side/2; ++k) {
            const double next = levelM-bedM[mid+k*stride];
            if (next <= 0) {
                out.reachM[i] = (k-1 + previous/(previous-next))*step;
                break;
            }
            if (k == side/2) {
                out.reachM[i] = k*step;
                out.edge[i] = true;
            }
            previous = next;
        }
    }
    return out;
}
} // namespace liquid
