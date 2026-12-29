#include "drainage.h"
#include "descent.h"
#include <iostream>
#include <random>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

using drainage::analyze;
using drainage::depressionVolumeM3;
constexpr double dry = -std::numeric_limits<double>::infinity();

void checkDescent() {
    // Count calls independently and reject any repeated or out-of-grid read.
    const auto trace = [](int n, const std::vector<double>& z, int start, double sea, int budget) {
        std::vector<bool> read(n*n);
        int calls = 0;
        auto route = drainage::descent(n,start,sea,budget,[&](int i) {
            CHECK(calls < budget && !read.at(i));
            read[i] = true;
            ++calls;
            return z.at(i);
        });
        CHECK(route.samples == calls && route.certified == !route.path.empty());
        return route;
    };
    // A high edge drains through the interior. Overlapping neighbourhoods
    // require exactly three rows, including at the dry outlet.
    std::vector<double> z(25);
    for (int i = 0; i < 25; ++i) z[i] = 4-i%5;
    const auto slope = trace(5,z,10,dry,15);
    CHECK(slope.samples == 15 && slope.path == std::vector<int>({10,11,12,13,14}));
    for (int budget = 0; budget < 15; ++budget) {
        const auto shortfall = trace(5,z,10,dry,budget);
        CHECK(!shortfall.certified && shortfall.samples == budget);
    }
    CHECK(trace(5,z,12,2,1).path == std::vector<int>({12}));
    // Equal cardinal drops pick the lower index. Clipping to sea level
    // prevents the deeper diagonal from winning on a submerged bed.
    z.assign(25,5);
    z[6] = -20;
    z[7] = 0;
    z[11] = -1;
    CHECK(trace(5,z,12,0,9).path == std::vector<int>({12,7}));
    CHECK(!trace(5,z,12,dry,25).certified); // diagonal leads to an interior pit
    CHECK(!trace(5,z,6,dry,25).certified);
    z[0] = -21;
    CHECK(trace(5,z,12,dry,25).path == std::vector<int>({12,6,0}));
    z.assign(25,0);
    CHECK(!trace(5,z,12,dry,25).certified);
    CHECK(trace(5,z,0,dry,4).path == std::vector<int>({0}));

    // Quantized heights exercise ties, pits and competing flooded paths.
    std::mt19937 rng(5319);
    for (int trial = 0; trial < 100; ++trial) {
        const int n = 3+2*(trial%5);
        const double sea = trial%2 ? dry : -2.;
        z.resize(n*n);
        for (double& h : z) h = int(rng()%11)-5;
        const auto full = analyze(n,3,z,sea);
        for (int start = 0; start < n*n; ++start) {
            const auto route = trace(n,z,start,sea,n*n);
            if (!route.certified) continue;
            int i = start;
            for (int step : route.path) {
                CHECK(step == i && full.cells[i].fillM == 0);
                i = full.cells[i].receiver;
            }
            CHECK(i == -1);
        }
    }
    const auto rejects = [](int n, int start, double sea, int budget, double z = 0) {
        try { drainage::descent(n,start,sea,budget,[=](int) { return z; }); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    CHECK(rejects(4,0,dry,1) && rejects(std::numeric_limits<int>::max(),0,dry,1));
    CHECK(rejects(3,-1,dry,1) && rejects(3,9,dry,1) && rejects(3,0,dry,-1));
    CHECK(rejects(3,0,-dry,1) && rejects(3,0,dry,1,std::numeric_limits<double>::quiet_NaN()));
}

// Independently walk each dry origin all the way to its terminal sample.
void checkRoutes(const drainage::Result& result, int n, double spacing) {
    const auto& cells = result.cells;
    std::vector<int> sources(n*n);
    int dryCount = 0;
    double outletArea = 0;
    for (int i = 0; i < n*n; ++i) {
        if (cells[i].receiver < 0) outletArea += cells[i].areaM2;
        if (cells[i].sea) {
            CHECK(cells[i].receiver < 0 && cells[i].pathM == 0 && cells[i].fillM == 0);
            continue;
        }
        ++dryCount;
        double length = 0;
        bool overflow = false;
        int j = i;
        for (int hops = 0; ; ++hops) {
            CHECK(hops < n*n);
            ++sources[j];
            overflow |= cells[j].fillM > 0;
            const int k = cells[j].receiver;
            if (k < 0) break;
            CHECK(k < n*n && k != j);
            const double step = std::hypot(k%n-j%n,k/n-j/n);
            CHECK(step < 1.5);
            length += spacing*step;
            j = k;
        }
        CHECK(cells[j].sea || j%n == 0 || j%n == n-1 || j/n == 0 || j/n == n-1);
        CHECK(cells[i].reachesSea == cells[j].sea);
        CHECK(cells[i].crossesFill == overflow);
        CHECK(std::abs(cells[i].pathM-length) < 1e-10);
    }
    CHECK(outletArea == dryCount*spacing*spacing);
    for (int i = 0; i < n*n; ++i)
        CHECK(cells[i].areaM2 == sources[i]*spacing*spacing);
}

int main() try {
    checkDescent();
    // Parallel eastward slopes. The west edge can supply unknown inflow.
    std::vector<double> z(49);
    for (int i = 0; i < 49; ++i) z[i] = 6-i%7;
    const auto slope = analyze(7,2,z,dry);
    for (int i = 0; i < 49; ++i) {
        const auto& c = slope.cells[i];
        CHECK(c.truncated && c.fillM == 0 && !c.reachesSea);
        CHECK(c.inflows == (i%7 == 0 ? 0 : 1));
        CHECK(c.pathM == 2*z[i] && c.areaM2 == 4*(1+i%7));
    }
    checkRoutes(slope,7,2);

    // A sea sample at the centre terminates all eight tributaries. A sea
    // below the surrounding land adds no contributing area of its own.
    for (int i = 0; i < 49; ++i) z[i] = std::hypot(i%7-3,i/7-3);
    const auto coast = analyze(7,3,z,0);
    const auto& sink = coast.cells[24];
    CHECK(sink.sea && sink.reachesSea && sink.inflows == 8 && sink.truncated);
    CHECK(sink.areaM2 == 48*9);
    try {
        depressionVolumeM3(coast,24);
        CHECK(false);
    } catch (const std::invalid_argument&) {}
    checkRoutes(coast,7,3);
    const auto submerged = analyze(7,3,z,5);
    checkRoutes(submerged,7,3);
    for (const auto& c : submerged.cells) CHECK(c.sea && c.areaM2 == 0);

    // A single notch sets the spill elevation, independently of sea level.
    z.assign(49,9);
    z[23] = 6;
    z[24] = 1;
    z[25] = 2;
    z[26] = 4;
    z[27] = 0;
    const auto bowl = analyze(7,5,z,dry);
    CHECK(bowl.cells[24].fillM == 3 && bowl.cells[25].fillM == 2);
    CHECK(bowl.cells[23].fillM == 0 && bowl.cells[23].crossesFill);
    CHECK(bowl.cells[24].pathM == 15 && !bowl.cells[24].reachesSea);
    CHECK(!bowl.cells[26].crossesFill);
    CHECK(depressionVolumeM3(bowl,24) == (3+2)*25);
    CHECK(depressionVolumeM3(bowl,25) == depressionVolumeM3(bowl,24));
    CHECK(depressionVolumeM3(bowl,23) == 0); // Only downstream cells require fill.
    CHECK(depressionVolumeM3(bowl,26) == 0); // The sill itself is dry.
    checkRoutes(bowl,7,5);
    z[26] = 7;
    const auto raised = analyze(7,5,z,0);
    CHECK(raised.cells[24].fillM == 6 && raised.cells[24].reachesSea);
    CHECK(depressionVolumeM3(raised,24) == (1+6+5)*25);
    checkRoutes(raised,7,5);

    // Two pits in one row. The eastern pit spills into the western one
    // over the central sill. They have distinct outlet elevations.
    z.assign(49,9);
    z[21] = 0;
    z[22] = 4;
    z[23] = 1;
    z[24] = 7;
    z[25] = 2;
    const auto separate = analyze(7,2,z,dry);
    CHECK(separate.cells[23].spillLevelM == 4 && separate.cells[25].spillLevelM == 7);
    CHECK(depressionVolumeM3(separate,23) == 3*4);
    CHECK(depressionVolumeM3(separate,25) == 5*4);
    // Equal spill levels alone do not connect interiors. Lowering the
    // sill further joins both pits and adds the saddle's fill depth.
    z[24] = 4;
    const auto touching = analyze(7,2,z,dry);
    CHECK(depressionVolumeM3(touching,23) == 3*4);
    CHECK(depressionVolumeM3(touching,25) == 2*4);
    z[24] = 3;
    CHECK(depressionVolumeM3(analyze(7,2,z,dry),23) == (3+1+2)*4);
    // Only diagonal contact through the lower saddle.
    z[24] = 9;
    z[31] = 3;
    CHECK(depressionVolumeM3(analyze(7,2,z,dry),25) == (3+1+2)*4);
    z[22] = 0;
    CHECK(depressionVolumeM3(analyze(7,2,z,dry),23) == 0);

    // Flat routes resolve deterministically toward the nearest open edge.
    z.assign(49,1);
    const auto flat = analyze(7,2,z,dry);
    const auto repeat = analyze(7,2,z,dry);
    for (int i = 0; i < 49; ++i) {
        const auto& c = flat.cells[i];
        CHECK(c.receiver == repeat.cells[i].receiver);
        CHECK(c.fillM == 0 && !c.reachesSea);
        CHECK(c.pathM == 2*std::min({i%7,6-i%7,i/7,6-i/7}));
    }
    CHECK(!flat.cells[24].truncated && flat.cells[24].areaM2 == 4);
    CHECK(depressionVolumeM3(flat,24) == 0);
    checkRoutes(flat,7,2);

    // Tilted rough plane with unique descents. Turn it a quarter turn.
    const auto turn = [](int i) { return (i%7)*7 + 6-i/7; };
    std::vector<double> rotated(49);
    for (int i = 0; i < 49; ++i) {
        z[i] = 1000 - 60*(i%7) - 30*(i/7) + (i*i*2017)%11;
        rotated[turn(i)] = z[i];
    }
    const auto before = analyze(7,.5,z,dry);
    const auto after = analyze(7,.5,rotated,dry);
    checkRoutes(before,7,.5);
    checkRoutes(after,7,.5);
    for (int i = 0; i < 49; ++i) {
        const auto& a = before.cells[i];
        const auto& b = after.cells[turn(i)];
        CHECK(b.receiver == (a.receiver < 0 ? -1 : turn(a.receiver)));
        CHECK(a.areaM2 == b.areaM2 && a.pathM == b.pathM && a.inflows == b.inflows);
        CHECK(a.truncated == b.truncated && a.fillM == b.fillM);
    }

    const auto rejects = [&](int n, double spacing, double sea) {
        try { analyze(n,spacing,z,sea); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    CHECK(rejects(7,0,dry) && rejects(7,-1,dry) && rejects(7,1,-dry));
    CHECK(rejects(3,1,dry) && rejects(std::numeric_limits<int>::max(),1,dry));
    z[24] = std::numeric_limits<double>::quiet_NaN();
    CHECK(rejects(7,1,dry));
    z.assign(16,0);
    CHECK(rejects(4,1,dry));
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
