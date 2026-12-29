#include "lithos.h"

#include <iomanip>
#include <iostream>
#include <limits>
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

// A test-only stream lets Python read the JSON fixtures without linking a
// parser into the library. The first row can exercise the native defaults.
static void replay() {
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    std::string name;
    while (std::cin >> std::quoted(name)) {
        Controls p;
        if (name.empty()) name = "Earth river";
        else if (!(std::cin >> p.seed >> std::quoted(p.material) >> std::quoted(p.origin)
                   >> p.fabric >> p.sizeMm >> p.form >> p.joints >> p.bedding >> p.pores
                   >> p.exposure >> p.transport >> p.wind >> p.stress >> p.solution >> p.impact))
            throw std::runtime_error("Bad fixture input");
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
        if (argc == 2 && std::string_view(argv[1]) == "--replay") replay();
        else controls();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
