#pragma once
#include "graph.h"
#include <charconv>
#include <stdexcept>

namespace space {
// Power-of-two cells preserve local offsets across an entire circuit.
// A half-period tie always takes the negative direction.
constexpr int cellPower = 30, periodPower = 90;
constexpr int64_t period = int64_t{1} << (periodPower - cellPower);
constexpr double width = double(int64_t{1} << cellPower);

struct Axis {
    int64_t cell;
    double metres;
};

inline Axis canonical(int64_t cell, double metres) {
    cell %= period;
    if (metres >= width / 2) { ++cell; metres -= width; }
    if (metres < -width / 2) { --cell; metres += width; }
    if (cell >= period / 2) cell -= period;
    if (cell < -period / 2) cell += period;
    if (cell == -period / 2 && metres < 0) cell += period;
    return {cell, metres == 0 ? 0 : metres};
}

// Operands are canonical. Cell arithmetic stays well within signed 64 bits.
inline Axis move(Axis a, Axis d) { return canonical(a.cell + d.cell, a.metres + d.metres); }
inline Axis delta(Axis a, Axis b) { return canonical(b.cell - a.cell, b.metres - a.metres); }

// Keep cell IDs out of floating point, including in JSON and web clients.
inline Axis parse(const std::string& s) {
    int64_t cell = 0;
    double metres = 0;
    const auto split = s.find(':');
    const auto end = s.data() + s.size();
    const auto start = s.data() + (split == std::string::npos ? 0 : split + 1);
    if (split != std::string::npos) {
        const auto c = std::from_chars(s.data(), start - 1, cell);
        if (c.ec != std::errc{} || c.ptr != start - 1) throw std::invalid_argument("invalid cell " + s);
    }
    const auto m = std::from_chars(start, end, metres);
    if (m.ec != std::errc{} || m.ptr != end || !std::isfinite(metres) || std::abs(metres) > width)
        throw std::invalid_argument("use CELL:METRES with a local offset of at most one cell");
    return canonical(cell, metres);
}

inline std::string address(Axis a) {
    char text[48];
    const auto end = std::to_chars(text, text + sizeof text, a.metres).ptr;
    return std::to_string(a.cell) + ":" + std::string(text, end);
}

inline void install(graph::Module& m) {
    const auto root = m.kinds.front().bit;
    graph::Kinds objects = 0, frames = 0;
    for (const auto& k : m.kinds) {
        if (k.bit == root) continue;
        objects |= k.bit;
        if (k.name != "scene") frames |= k.bit;
    }
    const auto unknown = [](graph::Ask&) { return graph::Value::nothing("unplaced"); };
    m.rules.push_back({"span", "m", objects, "width of the local view", unknown});
    m.ranges["span"] = {0, std::ldexp(1., periodPower)};
    if (frames) for (const auto key : {"dx", "dy", "dz"}) {
        m.rules.push_back({key, "m", frames, "offset from parent", unknown});
        m.ranges[key] = {-std::ldexp(1., periodPower-1), std::ldexp(1., periodPower-1)};
    }
    m.rules.push_back({"topology", "", root, "periodic in three axes", [](graph::Ask&) { return "flat-3-torus"; }});
    m.rules.push_back({"period-power", "", root, "log2 of the period in metres", [](graph::Ask&) { return periodPower; }});
    m.rules.push_back({"cell-power", "", root, "log2 of a cell side in metres", [](graph::Ask&) { return cellPower; }});
}
} // namespace space
