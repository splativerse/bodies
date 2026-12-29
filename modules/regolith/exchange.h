#pragma once
#include <cmath>
#include <optional>
#include <vector>

namespace regolith {

// One simultaneous numerical pass on a closed tangent-plane survey. Each
// square owns its east and north interfaces. Read a two-cell halo from the
// same starting heights even when neighbouring squares have another owner.
struct Transfer {
    bool included = false;
    double stock = 0, east = 0, north = 0; // kg, signed along each axis
};

struct Survey {
    int side;
    double pitch, gravity, massArea, friction, cohesion;
    std::optional<double> sea;
    const std::vector<double>& height;

    bool inside(int x, int y) const {
        // Only full squares inside the material footprint have a budget.
        const int r = side/2;
        return std::hypot(std::abs(x-r)+.5,std::abs(y-r)+.5) <= r
            && (!sea || height[y*side+x] > *sea);
    }

    double slope(int x, int y, int dx, int dy) const {
        const bool left = inside(x-dx,y-dy), right = inside(x+dx,y+dy);
        if (!left && !right) return 0;
        const int i = y*side+x, step = dy*side+dx;
        return (height[i+right*step]-height[i-left*step])/pitch/(left+right);
    }

    double face(int x, int y, int dx, int dy) const {
        if (!inside(x+dx,y+dy) || !massArea) return 0;
        const int i = y*side+x;
        const double drop = (height[i]-height[i+dy*side+dx])/pitch;
        if (!drop) return 0;
        const double across = .5*(slope(x,y,dy,dx)+slope(x+dx,y+dy,dy,dx));
        const double grade = std::hypot(drop,across);
        const double margin = (grade-friction)/std::hypot(1.,grade) - (cohesion/massArea)/gravity;
        if (margin <= 0) return 0;
        const double donor = drop > 0 ? stock(x,y) : stock(x+dx,y+dy);
        // At most a quarter of the starting stock can leave by each edge.
        return .25*donor*margin*(drop/grade);
    }

    double stock(int x, int y) const {
        return massArea*pitch*pitch*std::hypot(1.,std::hypot(slope(x,y,1,0),slope(x,y,0,1)));
    }

    Transfer cell(int x, int y) const {
        if (!inside(x,y)) return {};
        return {true,stock(x,y),face(x,y,1,0),face(x,y,0,1)};
    }
};

struct Exchange {
    std::vector<std::optional<double>> change;
    double totalKg = 0, movedKg = 0;
};

// Reduce in grid order. Each shared transfer is applied with opposite signs
// to the two owners, without any in-pass update of the donor's load.
inline std::optional<Exchange> exchange(const Survey& s) {
    if (s.side < 5 || s.side > 31 || !(s.side%2) || int(s.height.size()) != s.side*s.side ||
        !(s.pitch > 0 && s.gravity > 0) || (s.sea && !std::isfinite(*s.sea))) return {};
    for (double x : {s.pitch,s.gravity,s.massArea,s.friction,s.cohesion})
        if (!(std::isfinite(x) && x >= 0)) return {};
    for (double h : s.height) if (!std::isfinite(h)) return {};
    std::vector<Transfer> faces;
    faces.reserve(s.height.size());
    for (int y=0; y<s.side; ++y)
        for (int x=0; x<s.side; ++x)
            faces.push_back(s.cell(x,y));
    Exchange result;
    result.change.resize(faces.size());
    for (size_t i=0; i<faces.size(); ++i) {
        const auto& cell = faces[i];
        if (!cell.included) continue; // the outermost ring is always excluded
        const double net = faces[i-1].east + faces[i-s.side].north - cell.east - cell.north;
        if (!std::isfinite(net) || cell.stock+net < 0) return {};
        result.change[i] = net;
        result.totalKg += cell.stock;
        result.movedKg += std::abs(cell.east)+std::abs(cell.north);
    }
    if (!std::isfinite(result.totalKg) || !std::isfinite(result.movedKg)) return {};
    return result;
}
} // namespace regolith
