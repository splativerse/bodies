#include "lithos.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <stdexcept>

using namespace lithos;

static void require(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}

template<class F> static void reject(F call) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Accepted an invalid Lithos input");
}

static void controls() {
    Controls p;
    Site site{"Salt", "Evaporation", 1, 0, 0, .3, .1, 0, .2, false};
    const auto dry = express(site, p);
    require(dry.roll > 0 && dry.dissolve == 0 && dry.cut == 0, "Independent weathering inputs");
    site.solvent = 1;
    const auto wet = express(site, p);
    require(wet.roll == dry.roll && wet.dissolve > 0 && wet.pores > dry.pores, "Solvent response");
    site.liquid = site.solvent = 0;
    site.volatileLoss = .5;
    const auto bare = express(site, p);
    site.volatileMantle = true;
    const auto covered = express(site, p);
    require(covered.roll == 0 && covered.dissolve > bare.dissolve, "Volatile veneer");
    p.exposure = 0;
    const auto fresh = express(site, p);
    require(fresh.roll == 0 && fresh.cracks == 0 && fresh.dissolve == 0 && fresh.scars == 0
            && fresh.coat == 0 && fresh.pores > 0, "Fresh formation");

    const auto moon = referenceSite("Moon");
    require(express(moon, {}).origin == "Impact welding", "Regional origin");
    p.material = "Water ice";
    require(express(moon, p).origin == "Freezing", "Explicit material");
    p.origin = "Frost deposition";
    require(express(moon, p).origin == p.origin, "Explicit origin");
    p.material = "Sandstone";
    p.origin = "Sedimentation";
    p.sizeMm = 64000;
    p.bedding = 100;
    require(express(moon, p).layers > 1, "Large-scale layer amplitude");
    reject([] { referenceSite("unknown"); });
    site.wind = std::numeric_limits<double>::quiet_NaN();
    reject([&] { express(site, p); });
    for (auto key : {&Controls::sizeMm, &Controls::form, &Controls::fabric, &Controls::joints,
                     &Controls::bedding, &Controls::pores, &Controls::exposure, &Controls::transport,
                     &Controls::wind, &Controls::stress, &Controls::solution, &Controls::impact}) {
        Controls bad;
        bad.*key = -1;
        reject([&] { express(moon, bad); });
        bad.*key = key == &Controls::sizeMm ? 64001 : 101;
        reject([&] { express(moon, bad); });
    }
    p.origin = "unknown";
    reject([&] { express(moon, p); });
    p.origin = "Typical";
    p.material = "unknown";
    reject([&] { express(moon, p); });
}

static void geometry() {
    auto site = referenceSite("Titan");
    Controls p;
    p.sizeMm = 450;
    p.exposure = 100;
    reject([&] { specimen(site, p, 0); });
    reject([&] { specimen(site, p, 7); });
    const auto mesh = specimen(site, p, 3);
    require(mesh.vertices.size() == 642 && mesh.triangles.size() == 1280, "Level 3 topology");
    require(std::abs(*std::max_element(mesh.sizeM.begin(), mesh.sizeM.end()) - .45) < 1e-7,
            "Longest span in metres");
    require(mesh.volumeM3 > 0 && mesh.areaM2 > 0 && mesh.massKg == 917*mesh.volumeM3,
            "Positive volume and nominal mass");
    std::set<std::pair<unsigned, unsigned>> edges;
    for (auto face : mesh.triangles) {
        for (int i = 0; i < 3; ++i) {
            auto a = face[i], b = face[(i+1)%3];
            require(a < mesh.vertices.size() && a != b && edges.emplace(a,b).second,
                    "Invalid or repeated edge");
        }
    }
    for (auto [a,b] : edges) require(edges.count({b,a}), "Open seam");
    const auto fine = specimen(site, p, 4);
    require(fine.expression.seed == mesh.expression.seed && fine.level == 4, "Detail keeps seed");
    const auto replay = specimen(site, p, 3);
    require(replay.triangles == mesh.triangles, "Topology changed after detail switch");
    float bottom = 1;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto& v = mesh.vertices[i];
        const auto& r = replay.vertices[i];
        require(v.positionM == r.positionM && v.normal == r.normal && v.color == r.color,
                "Vertex changed after detail switch");
        for (auto c : v.color) require(c >= 0 && c <= 1, "Invalid linear color");
        for (auto x : v.positionM) require(std::isfinite(x), "Invalid position");
        const auto [x,y,z] = v.normal;
        require(std::abs(x*x+y*y+z*z-1) < 1e-6, "Non-unit normal");
        bottom = std::min(bottom, v.positionM[1]);
    }
    require(bottom == 0, "Bottom above or below zero");
    const auto pits = specimen(referenceSite("Pluto"), p, 3);
    require(mesh.sphericity > pits.sphericity, "Channel versus sublimation");
    site.tint = 0;
    const auto tinted = specimen(site, p, 3);
    require(mesh.vertices[0].color != tinted.vertices[0].color && mesh.volumeM3 == tinted.volumeM3,
            "Tint affected geometry or had no effect");
    site.tint = 0x1000000;
    reject([&] { specimen(site, p, 3); });
}

// Signed turn between adjacent face normals. A convex ridge is positive,
// a groove negative. Count each shared edge once at a fixed sampling level.
static double edgeTurn95(const Geometry& mesh) {
    using Vector = std::array<double, 3>;
    auto offset = [&](unsigned a, unsigned b) {
        const auto& p = mesh.vertices[a].positionM;
        const auto& q = mesh.vertices[b].positionM;
        return Vector{p[0]-q[0], p[1]-q[1], p[2]-q[2]};
    };
    auto dot = [](const Vector& a, const Vector& b) {
        return std::inner_product(a.begin(), a.end(), b.begin(), 0.);
    };
    std::map<std::pair<unsigned,unsigned>, Vector> normals;
    std::vector<double> turns;
    for (const auto& face : mesh.triangles) {
        const auto [x,y,z] = offset(face[1],face[0]);
        const auto [u,v,w] = offset(face[2],face[0]);
        Vector n{y*w-z*v, z*u-x*w, x*v-y*u};
        const double length = std::sqrt(dot(n,n));
        require(length > 0, "Degenerate face");
        for (auto& c : n) c /= length;
        for (int i = 0; i < 3; ++i) {
            const auto a = face[i], b = face[(i+1)%3];
            auto [it, first] = normals.emplace(std::minmax(a,b), n);
            if (first) continue;
            const auto& other = it->second;
            const double angle = std::acos(std::clamp(dot(n,other), -1., 1.));
            // The opposite vertex lies behind the adjacent plane at a ridge.
            turns.push_back(dot(other,offset(face[(i+2)%3],a)) > 0 ? -angle : angle);
            normals.erase(it);
        }
    }
    require(normals.empty() && !turns.empty(), "Unpaired edge");
    std::sort(turns.begin(), turns.end());
    return turns[(95*turns.size()-1)/100] * 180 / std::acos(-1.);
}

static void abrasion() {
    // As in Looks' fresh fracture control, suppress layers and initial pores.
    // Only this authored comparison assumes a material and mobile liquid.
    const Site site{"Basalt", "Gas expansion", 1, 0, 0, 0, 0, 0, 0, false};
    auto dry = site;
    dry.liquid = 0;
    Controls p;
    p.sizeMm = 1400;
    p.bedding = p.pores = 0;
    p.exposure = 100;
    constexpr unsigned samples = 16;
    for (int level : {2,4}) {
        std::array<double,3> sum{};
        for (p.seed = 0; p.seed < samples; ++p.seed) {
            const auto fresh = freshFracture(p.seed, p.sizeMm/1000, p.joints, level);
            auto checkFresh = [&](const Geometry& mesh) {
                require(mesh.triangles == fresh.triangles && mesh.vertices.size() == fresh.vertices.size(),
                        "Control changed topology");
                for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
                    require(mesh.vertices[i].positionM == fresh.vertices[i].positionM,
                            "Wear without mechanical transport");
            };
            std::array<double,3> turns{};
            for (unsigned i = 0; i < turns.size(); ++i) {
                p.transport = 50*i;
                const auto mesh = lithos::geometry(site, p, level);
                if (!i) checkFresh(mesh);
                turns[i] = edgeTurn95(mesh);
                sum[i] += turns[i];
            }
            p.transport = 100;
            checkFresh(lithos::geometry(dry, p, level));
            auto unexposed = p;
            unexposed.exposure = 0;
            checkFresh(lithos::geometry(site, unexposed, level));
            require(turns[0] > turns[1] && turns[1] > turns[2], "Expected softer ridges with rolling");
        }
        std::cout << "Level " << level << ", " << samples
                  << " seeds, mean p95 edge turn (degrees) at transport 0/50/100";
        for (double value : sum) std::cout << ' ' << value/samples;
        std::cout << '\n';
    }
}

static void writeMesh(const Mesh& mesh) {
    std::cout << mesh.vertices.size() << ' ' << mesh.triangles.size();
    for (double v : mesh.sizeM) std::cout << ' ' << v;
    for (double v : {mesh.areaM2, mesh.volumeM3, mesh.sphericity, mesh.massKg})
        std::cout << ' ' << v;
    const auto count = mesh.vertices.size();
    for (auto i : {std::size_t(0), count/2, count-1}) {
        const auto& v = mesh.vertices[i];
        for (auto xyz : {v.positionM, v.normal, v.color})
            for (float x : xyz) std::cout << ' ' << x;
    }
    std::cout << '\n';
}

// A test-only stream lets Python read the JSON fixtures without linking a
// parser into the library. The first row can exercise the native defaults.
static void replay(bool geometry) {
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    std::string name;
    while (std::cin >> std::quoted(name)) {
        Controls p;
        if (name.empty()) name = "Earth river";
        else if (!(std::cin >> p.seed >> std::quoted(p.material) >> std::quoted(p.origin)
                   >> p.fabric >> p.sizeMm >> p.form >> p.joints >> p.bedding >> p.pores
                   >> p.exposure >> p.transport >> p.wind >> p.stress >> p.solution >> p.impact))
            throw std::runtime_error("Bad fixture input");
        if (geometry) {
            int level;
            if (!(std::cin >> level)) throw std::runtime_error("Missing detail");
            writeMesh(specimen(referenceSite(name), p, level));
            continue;
        }
        const auto r = express(referenceSite(name), p);
        std::cout << r.material << '\t' << r.origin << '\t' << r.grade << '\t' << r.seed;
        for (double v : {r.axisM, r.fabric, r.form, r.densityKgM3, r.roughness, r.metalness,
                         r.size, r.roll, r.cut, r.cracks, r.dissolve, r.scars, r.pores,
                         r.layers, r.joint, r.rounding, r.relief, r.coat})
            std::cout << '\t' << v;
        std::cout << '\n';
    }
}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--replay") replay(false);
        else if (argc == 2 && std::string_view(argv[1]) == "--meshes") replay(true);
        else if (argc == 2 && std::string_view(argv[1]) == "--geometry") geometry();
        else if (argc == 2 && std::string_view(argv[1]) == "--abrasion") abrasion();
        else controls();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
