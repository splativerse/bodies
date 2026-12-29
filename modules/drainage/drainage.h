#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace drainage {
struct Cell {
    double areaM2 = 0;        // Dry area passing through this cell, including itself if dry.
    double pathM = 0;         // Horizontal length to a sea or dry edge sample.
    double fillM = 0;         // Additional height needed for a dry depression to spill.
    double spillLevelM = std::numeric_limits<double>::infinity(); // Flood surface on the survey datum.
    int inflows = 0;          // Immediate neighbours draining here.
    int receiver = -1;        // Downstream index, or -1 for a terminal sample.
    bool truncated = false;   // Contributing area touches the patch boundary.
    bool sea = false;         // At or below the supplied sea level.
    bool reachesSea = false;  // Terminal sample is sea.
    bool crossesFill = false; // This route includes a positive fill depth.
};

struct Result {
    std::vector<Cell> cells;
    int side = 0;
    double spacingM = 0;
};

// Square lattice of sample centres. Index y*n+x, east +x, north +y.
// Supply -infinity for an explicitly dry patch.
inline Result analyze(int n, double spacingM, const std::vector<double>& elevationM, double seaLevelM) {
    const double infinity = std::numeric_limits<double>::infinity();
    const double area = spacingM * spacingM;
    if (n < 3 || n % 2 == 0 || n > std::numeric_limits<int>::max() / n ||
        elevationM.size() != static_cast<std::size_t>(n*n))
        throw std::invalid_argument("Drainage needs an odd square grid at least 3 by 3");
    if (!(spacingM > 0 && area > 0 && std::isfinite(area * n * n)))
        throw std::invalid_argument("Drainage needs positive spacing and representable area");
    if (!(seaLevelM < infinity) ||
        !std::all_of(elevationM.begin(),elevationM.end(),[](double z) { return std::isfinite(z); }))
        throw std::invalid_argument("Invalid drainage height or sea level");
    const auto range = std::minmax_element(elevationM.begin(),elevationM.end());
    if (!std::isfinite(*range.second - *range.first))
        throw std::invalid_argument("Drainage relief exceeds the supported range");

    const int count = n*n;
    Result result;
    result.side = n;
    result.spacingM = spacingM;
    auto& cells = result.cells;
    cells.resize(count);
    std::vector<double> flatDistance(count,infinity);
    std::vector<int> order;
    order.reserve(count);
    // Priority flood from every possible outlet. First minimise spill
    // elevation, then distance along that level, then row-major index.
    using Visit = std::tuple<double,double,int>;
    std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> pending;
    for (int i = 0; i < count; ++i) {
        auto& cell = cells[i];
        cell.sea = elevationM[i] <= seaLevelM;
        cell.truncated = i % n == 0 || i % n == n-1 || i / n == 0 || i / n == n-1;
        cell.areaM2 = cell.sea ? 0 : area;
        if (cell.sea || cell.truncated) {
            cell.spillLevelM = std::max(elevationM[i],seaLevelM);
            flatDistance[i] = 0;
            pending.emplace(cell.spillLevelM,0,i);
        }
    }

    const double diagonal = std::sqrt(2.);
    while (!pending.empty()) {
        const auto [height,distance,i] = pending.top();
        pending.pop();
        if (distance > flatDistance[i]) continue;
        order.push_back(i);
        auto& cell = cells[i];
        const int x = i % n, y = i / n;
        double bestDrop = 0;
        for (int ny = std::max(0,y-1); ny <= std::min(n-1,y+1); ++ny) {
            for (int nx = std::max(0,x-1); nx <= std::min(n-1,x+1); ++nx) {
                const int j = ny*n+nx;
                if (i == j) continue;
                const double step = (nx != x && ny != y) ? diagonal : 1.;
                auto& level = cells[j].spillLevelM;
                if (level < height) {
                    // Every strictly lower neighbour has already drained.
                    // Prefer steepest descent, including from a high edge.
                    const double drop = (height-level) / step;
                    if (drop > bestDrop) {
                        bestDrop = drop;
                        cell.receiver = j;
                    }
                } else if (level == infinity) {
                    // The first reached height is the lowest possible spill.
                    level = std::max(elevationM[j],height);
                    flatDistance[j] = level > height ? 0 : distance+step;
                    cells[j].receiver = i;
                    pending.emplace(level,flatDistance[j],j);
                } else if (level == height && distance+step < flatDistance[j]) {
                    flatDistance[j] = distance+step;
                    cells[j].receiver = i;
                    pending.emplace(height,flatDistance[j],j);
                }
            }
        }
        cell.fillM = cell.sea ? 0 : height-elevationM[i];
        cell.crossesFill = cell.fillM > 0;
        cell.reachesSea = cell.sea;
        if (cell.receiver >= 0) {
            const int j = cell.receiver;
            const double step = (j % n != x && j / n != y) ? diagonal : 1.;
            cell.pathM = cells[j].pathM + spacingM*step;
            cell.crossesFill |= cells[j].crossesFill;
            cell.reachesSea = cells[j].reachesSea;
        }
    }

    // Each link decreases either level or flat distance. Reverse flood
    // order therefore collects every tributary before forwarding its area.
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const auto& cell = cells[*it];
        if (cell.receiver < 0) continue;
        auto& next = cells[cell.receiver];
        ++next.inflows;
        next.areaM2 += cell.areaM2;
        next.truncated |= cell.truncated;
    }
    return result;
}

// Space below the selected depression's spill surface. Only the connected
// interior counts, even if the route continues into another depression.
inline double depressionVolumeM3(const Result& result, std::size_t index) {
    const auto& cells = result.cells;
    const auto& site = cells.at(index);
    if (site.sea) throw std::invalid_argument("Depression volume requires a dry sample");
    if (site.fillM == 0) return 0;
    const int n = result.side;
    if (n < 3 || n > std::numeric_limits<int>::max()/n ||
        cells.size() != static_cast<std::size_t>(n*n) || !(result.spacingM > 0))
        throw std::invalid_argument("Invalid drainage grid");
    std::vector<bool> inside(cells.size());
    inside[index] = true;
    std::vector<int> pending{static_cast<int>(index)};
    while (!pending.empty()) {
        const int i = pending.back();
        pending.pop_back();
        const int x = i%n, y = i/n;
        for (int ny = std::max(0,y-1); ny <= std::min(n-1,y+1); ++ny) {
            for (int nx = std::max(0,x-1); nx <= std::min(n-1,x+1); ++nx) {
                const int j = ny*n+nx;
                // The flood copies the spill height exactly from a sample.
                if (!inside[j] && cells[j].fillM > 0 && cells[j].spillLevelM == site.spillLevelM) {
                    inside[j] = true;
                    pending.push_back(j);
                }
            }
        }
    }
    // A fixed summation order gives the same answer at every interior site.
    double volume = 0;
    const double area = result.spacingM*result.spacingM;
    for (int i = 0; i < n*n; ++i)
        if (inside[i]) volume += area * cells[i].fillM;
    if (!std::isfinite(volume)) throw std::overflow_error("Depression volume exceeds the supported range");
    return volume;
}
} // namespace drainage
