#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace drainage {
struct Descent {
    bool certified = false;
    std::vector<int> path; // Start through outlet, empty when uncertified.
    int samples = 0;
};

// Same uniform grid and sea convention as analyze(). Uniform spacing
// cancels when comparing slopes. Read ground metres only as needed.
template<class Read>
Descent descent(int n, int start, double seaLevelM, int budget, Read read) {
    if (n < 3 || n % 2 == 0 || n > std::numeric_limits<int>::max()/n ||
        start < 0 || start >= n*n || budget < 0 ||
        !(seaLevelM < std::numeric_limits<double>::infinity()))
        throw std::invalid_argument("Invalid drainage descent request");
    Descent result;
    if (!budget) return result;
    std::unordered_map<int,double> seen;
    double low = std::numeric_limits<double>::infinity(), high = -low;
    const auto sample = [&](int i) -> std::optional<double> {
        const auto it = seen.find(i);
        if (it != seen.end()) return it->second;
        if (result.samples == budget) return {};
        const double z = read(i);
        low = std::min(low,z);
        high = std::max(high,z);
        if (!std::isfinite(z) || !std::isfinite(high-low))
            throw std::invalid_argument("Invalid drainage height or relief");
        ++result.samples;
        return seen.emplace(i,std::max(z,seaLevelM)).first->second;
    };

    const double diagonal = std::sqrt(2.);
    int i = start;
    double height = *sample(i);
    while (true) {
        result.path.push_back(i);
        if (height == seaLevelM) break;
        const int x = i%n, y = i/n;
        int next = -1;
        double bestDrop = 0;
        // Match analyze's row-major order and strict slope comparison.
        for (int ny = std::max(0,y-1); ny <= std::min(n-1,y+1); ++ny) {
            for (int nx = std::max(0,x-1); nx <= std::min(n-1,x+1); ++nx) {
                const int j = ny*n+nx;
                if (j == i) continue;
                const auto level = sample(j);
                if (!level) return {false,{},result.samples};
                const double step = (nx != x && ny != y) ? diagonal : 1.;
                const double drop = (height - *level)/step;
                if (drop > bestDrop) {
                    bestDrop = drop;
                    next = j;
                }
            }
        }
        if (next < 0) {
            if (x == 0 || x == n-1 || y == 0 || y == n-1) break;
            return {false,{},result.samples};
        }
        i = next;
        height = seen.at(i);
    }
    // Every strict descent to this outlet stays at its clipped height
    // through flooding. Competitors can only rise, preserving each choice.
    result.certified = true;
    return result;
}
} // namespace drainage
