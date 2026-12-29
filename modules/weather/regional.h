#pragma once
#include "sheet.h"

namespace weather {
// Means of vertical optical depth, south to north, centred every 10 degrees.
// A refused cell has no budget. A supported zero also stays completely clear.
using RegionalDepths = std::array<std::optional<double>,19>;
inline constexpr int regionalWidth = 1024, regionalHeight = 512, regionalPrecision = 16;

inline bool distributeRegional(Sheet& out, uint64_t key, double bands, const RegionalDepths& means) {
    constexpr int w = regionalWidth, h = regionalHeight;
    constexpr double degree = pattern::pi/180, pitch = pattern::pi/h;
    struct Cell {
        double target = 0, raw = 0, interior = 0, remaining = 0;
        double scale() const { return raw > 0 ? target/raw : 0; }
    };
    std::array<Cell,19> cells{};
    double total = 0;
    for (int k=0; k<19; ++k) {
        const double mean = means[k].value_or(0);
        if (!(mean >= 0 && std::isfinite(mean))) return false;
        const int lat = 10*k-90;
        const double area = std::sin(std::min(90,lat+5)*degree)-std::sin(std::max(-90,lat-5)*degree);
        cells[k].target = mean*area;
        total += cells[k].target;
    }
    if (!(total > 0 && std::isfinite(total) && std::isfinite(bands))) return false;

    struct Row {
        int cell, neighbour;
        double area, overlap, blend, sum, peak, scale;
    };
    std::array<Row,h> rows{};
    std::vector<double> density(w*h);
    for (int j=0; j<h; ++j) {
        const double lat = 90-180*(j+.5)/h;
        const int k = int(std::round((lat+90)/10));
        const double offset = lat-(10*k-90);
        const int sign = offset > 0 ? 1 : -1;
        auto& row = rows[j];
        row.cell = k;
        row.neighbour = k+sign;
        row.area = pattern::rowArea(j,h);
        // Integrate the part of the row's interpolation triangle across
        // the nearer boundary. Reflect southward lobes about the equator.
        const double distance = (5-std::abs(offset))*degree;
        if (distance < pitch) {
            const double edge = sign*lat*degree+distance;
            row.overlap = (std::cos(edge)-std::cos(sign*lat*degree+pitch))/pitch
                        - (1-distance/pitch)*std::sin(edge);
        }
        // Use one amplitude across the two rows that straddle a boundary.
        // Ease back to the cell interior over another two degrees.
        row.blend = pattern::smooth(std::clamp((distance-pitch)/(2*degree),0.,1.));
        if (!cells[k].target) continue;
        const bool pole = j == 0 || j == h-1;
        const double angle = pole ? std::copysign(pattern::pi/2,lat) : lat*degree;
        for (int i=0; i<w; ++i) {
            const double lon = pole ? 0 : 2*pattern::pi*((i+.5)/w-.5);
            const double value = pattern::coverage(key,bands,angle,lon);
            density[j*w+i] = value;
            row.sum += value/w;
            row.peak = std::max(row.peak,value);
        }
        cells[k].raw += row.sum*(row.area-row.overlap);
        cells[row.neighbour].raw += row.sum*row.overlap;
        cells[k].interior += row.sum*row.area*row.blend;
    }

    // The smaller of the two independently normalised amplitudes fits
    // both budgets. Where either is clear, no nonzero interpolation basis
    // reaches into that cell. Only interior rows can spend the remainder.
    for (auto& cell : cells) {
        if (cell.target && !(cell.interior > 0)) return false;
        cell.remaining = cell.target;
    }
    for (auto& row : rows) {
        auto& a = cells[row.cell];
        auto& b = cells[row.neighbour];
        row.scale = (1-row.blend)*std::min(a.scale(),b.scale());
        a.remaining -= row.scale*row.sum*(row.area-row.overlap);
        b.remaining -= row.scale*row.sum*row.overlap;
    }
    double peak = 0;
    for (auto& row : rows) {
        const auto& cell = cells[row.cell];
        if (cell.target) row.scale += row.blend*cell.remaining/cell.interior;
        if (!(row.scale >= 0 && std::isfinite(row.scale))) return false;
        peak = std::max(peak,row.scale*row.peak);
    }
    if (!(peak > 0 && std::isfinite(peak))) return false;

    // A shared peak can leave a polar region just one or two 8-bit
    // steps above zero. Keep 16 bits until texture filtering in Ray.
    out.width = w;
    out.height = h;
    out.precision = regionalPrecision;
    out.pixels.resize(w*h);
    double encoded = 0;
    for (int j=0; j<h; ++j) {
        const auto& row = rows[j];
        int sum = 0;
        for (int i=0; i<w; ++i) {
            const int index = j*w+i;
            out.pixels[index] = uint16_t(std::lround(65535*(density[index]*row.scale/peak)));
            sum += out.pixels[index];
        }
        encoded += sum*row.area;
    }
    // Conserve the integrated budget after quantization.
    out.depth = total/(encoded/(65535*w));
    return std::isfinite(out.depth) && out.depth > 0;
}
} // namespace weather
