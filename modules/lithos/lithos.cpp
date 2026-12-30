#include "lithos.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

namespace lithos {
namespace {

// V1 catalog values needed to express a recipe. Keep the reference scenarios
// separate from express() so an authored site needs no preset or planet ID.
struct Material {
    std::string_view name, typicalOrigin;
    double densityKgM3, resistance, layering, voids, solubility;
    std::uint32_t base, dark, pale;
    double grain;
};
constexpr Material materials[] = {
    {"Granite", "Slow cooling", 2670, 0.84, 0.09, 0.01, 0.06, 0xae9282, 0x27272b, 0xefe0cb, 1},
    {"Basalt", "Lava contraction", 2950, 0.82, 0.04, 0.13, 0.07, 0x41454b, 0x191d20, 0x81878a, 0.28},
    {"Sandstone", "Sedimentation", 2250, 0.39, 0.97, 0.09, 0.32, 0xca7947, 0x693321, 0xf3c993, 0.54},
    {"Limestone", "Sedimentation", 2490, 0.48, 0.44, 0.1, 1, 0xbeb397, 0x635641, 0xf4ebcc, 0.25},
    {"Gneiss", "Metamorphism", 2730, 0.74, 0.92, 0.01, 0.09, 0x887c72, 0x292735, 0xe2d7c2, 0.68},
    {"Water ice", "Freezing", 917, 0.49, 0.32, 0.035, 0.13, 0x86c8d6, 0x1f5270, 0xecffff, 0.12},
    {"Organic", "Haze sintering", 1050, 0.25, 0.18, 0.12, 0.14, 0x683921, 0x190f0c, 0xcb8440, 0.65},
    {"Iron nickel", "Metal segregation", 7750, 0.98, 0.13, 0.03, 0.03, 0x948573, 0x383435, 0xf3dfba, 0.64},
    {"Carbonaceous", "Reaccumulation", 1770, 0.33, 0.13, 0.52, 0.12, 0x494747, 0x181a1b, 0x98958e, 0.6},
    {"Dust and ice", "Dust accretion", 540, 0.16, 0.18, 0.86, 0.27, 0x837a6f, 0x2a2323, 0xe1e6ea, 0.65},
    {"Salt", "Evaporation", 2150, 0.31, 0.42, 0.08, 1, 0xebbdb2, 0xad5350, 0xfff9e6, 0.31},
    {"Glass", "Quenching", 2400, 0.71, 0.12, 0.03, 0.02, 0x3f3448, 0x17131c, 0xa491b0, 0.04},
    {"Scoria", "Gas expansion", 2600, 0.32, 0.02, 1, 0.13, 0x6e332b, 0x201a19, 0xb65a3d, 0.39},
};

constexpr std::string_view origins[] = {
    "Slow cooling", "Lava contraction", "Gas expansion", "Sedimentation",
    "Metamorphism", "Impact welding", "Freezing", "Tidal refreezing",
    "Haze sintering", "Dust accretion", "Reaccumulation", "Metal segregation",
    "Evaporation", "Frost deposition", "Flow banding", "Quenching",
};

const Material& material(std::string_view name) {
    for (const auto& m : materials)
        if (m.name == name) return m;
    throw std::invalid_argument("Unknown Lithos material " + std::string(name));
}

void checkOrigin(std::string_view origin) {
    if (std::find(std::begin(origins), std::end(origins), origin) == std::end(origins))
        throw std::invalid_argument("Unknown Lithos origin " + std::string(origin));
}

void validate(const Site& site, const Controls& p) {
    for (double v : {site.liquid, site.solvent, site.wind, site.cycles, site.impact,
                     site.volatileLoss, site.coat})
        if (!(0 <= v && v <= 1)) throw std::invalid_argument("Expected Lithos site weight in [0,1]");
    for (double v : {p.fabric, p.form, p.joints, p.bedding, p.pores, p.exposure,
                     p.transport, p.wind, p.stress, p.solution, p.impact})
        if (!(0 <= v && v <= 100)) throw std::invalid_argument("Expected Lithos control in [0,100]");
    if (!(0.0625 <= p.sizeMm && p.sizeMm <= 64000))
        throw std::invalid_argument("Expected Lithos size in [0.0625,64000] mm");
    if (site.tint && *site.tint > 0xffffff) throw std::invalid_argument("Expected RGB tint");
    checkOrigin(site.origin);
    if (p.origin != "Typical") checkOrigin(p.origin);
}

const char* grade(double mm) {
    if (mm >= 256) return "Boulder";
    if (mm >= 64) return "Cobble";
    if (mm >= 4) return "Pebble";
    if (mm >= 2) return "Granule";
    return "Sand";
}

double unit(double value) { return std::clamp(value, 0., 1.); }

void applyJointing(Expression& out, double joints) {
    out.joint = .01 * joints;
    const double fresh = .055 + .32 * (1. - out.joint);
    out.rounding = unit(fresh + .93 * out.roll + .19 * out.dissolve + .075 * out.cut);
    const double rough = .038 + .125 * out.joint + .07 * out.cracks + .055 * out.scars;
    out.relief = rough * (1. - .94 * out.rounding);
}

} // namespace

// Implemented with the shared direction grid and fit in geometry.cpp.
namespace detail { Geometry sampleGeometry(const Expression&, int level, Fracture); }

Geometry freshFracture(std::uint32_t seed, double axisM, double joints, int level, Fracture fracture) {
    if (!(.0000625 <= axisM && axisM <= 64 && 0 <= joints && joints <= 100))
        throw std::invalid_argument("Invalid fresh fracture span or jointing");
    Expression shape{};
    shape.seed = seed;
    shape.axisM = axisM;
    shape.form = Controls{}.form;
    shape.fabric = Controls{}.fabric;
    applyJointing(shape, joints);
    return detail::sampleGeometry(shape, level, fracture);
}

Geometry geometry(const Site& site, const Controls& controls, int level, Fracture fracture) {
    return detail::sampleGeometry(express(site, controls), level, fracture);
}

Site referenceSite(std::string_view name) {
    struct Preset {
        std::string_view name;
        Site site;
    };
    static const Preset presets[] = {
        // Site: material, origin, liquid, solvent, wind, cycles, impact, loss, coat, mantle, tint, frost
        {"Earth river", {"Granite", "Slow cooling", 1, 1, 0.07, 0.22, 0.08, 0, 0.07, false, 0x897657}},
        {"Earth desert", {"Sandstone", "Sedimentation", 0.06, 0.06, 0.94, 0.58, 0.08, 0, 0.19, false, 0xc37b47}},
        {"Mercury", {"Basalt", "Impact welding", 0, 0, 0, 1, 0.85, 1, 0.18, true, 0xa49788, Frost::Cavities}},
        {"Venus", {"Basalt", "Lava contraction", 0, 0, 0.19, 0.04, 0.14, 0, 0.36, false, 0xb97836}},
        {"Mars", {"Basalt", "Lava contraction", 0, 0, 1, 0.65, 0.3, 0.09, 0.46, false, 0xbe5734}},
        {"Moon", {"Basalt", "Impact welding", 0, 0, 0, 0.87, 1, 0, 0.14, false, 0x919095}},
        {"Bennu", {"Carbonaceous", "Reaccumulation", 0, 0, 0, 1, 0.68, 0.04, 0.14, false, 0x38332e}},
        {"Metal asteroid", {"Iron nickel", "Metal segregation", 0, 0, 0, 0.76, 0.99, 0, 0.19, false, 0x685643}},
        {"Titan", {"Water ice", "Freezing", 0.92, 0, 0.23, 0.05, 0.04, 0.04, 0.48, false, 0xa16224}},
        {"Titan dunes", {"Organic", "Haze sintering", 0.02, 0.02, 0.9, 0.05, 0.03, 0.02, 0.13, false, 0xb66819}},
        {"Pluto", {"Water ice", "Freezing", 0, 0, 0.02, 0.18, 0.29, 1, 0.38, false, 0xe0b59d, Frost::Mantle}},
        {"Europa", {"Water ice", "Tidal refreezing", 0, 0, 0, 0.97, 0.19, 0.32, 0.13, false, 0xb2774e}},
        {"Comet", {"Dust and ice", "Dust accretion", 0, 0, 0, 0.82, 0.31, 1, 0.56, false, 0x463e37}},
        {"Brine", {"Salt", "Evaporation", 0.86, 0.86, 0.49, 0.46, 0.1, 0.37, 0.29, false, 0xefd5ce}},
        {"Glass", {"Glass", "Quenching", 0, 0, 1, 0.73, 0.47, 0, 0.18, false, 0x9382b3}},
        {"Ember", {"Scoria", "Gas expansion", 0, 0, 0.33, 1, 0.63, 0.04, 0.36, false, 0x973b16}},
    };
    for (const auto& preset : presets)
        if (preset.name == name) return preset.site;
    throw std::invalid_argument("Unknown Lithos setting " + std::string(name));
}

Expression express(const Site& site, const Controls& p) {
    validate(site, p);
    const auto& local = material(site.material);
    const auto& m = p.material == "Local" ? local : material(p.material);
    const bool ice = m.name == "Water ice";
    const bool metal = m.name == "Iron nickel";

    Expression out{};
    out.seed = p.seed;
    out.material = m.name;
    out.origin = m.typicalOrigin;
    if (m.name == local.name) out.origin = site.origin;
    if (p.origin != "Typical") out.origin = p.origin;
    out.grade = grade(p.sizeMm);
    out.palette = {m.base, m.dark, m.pale, site.tint.value_or(m.base), m.grain, site.frost};
    out.axisM = p.sizeMm / 1000.;
    out.fabric = p.fabric;
    out.form = p.form;
    out.densityKgM3 = m.densityKgM3;
    out.roughness = ice || metal || m.name == "Glass" ? .4 : .91;
    out.metalness = metal ? .64 : 0.;

    // Twenty doublings from the smallest grain. This is the study's scale
    // for weathering, distinct from the input sweep's logarithmic endpoints.
    out.size = std::log2(p.sizeMm / .0625) / 20.;
    const double exposed = .01 * p.exposure;
    const double wear = exposed * (1.22 - .41 * m.resistance);
    out.roll = unit(site.liquid * (p.transport / 78.) * wear * (1.2 - .46 * out.size));
    out.cut = unit(site.wind * (.01 * p.wind) * wear);
    out.cracks = unit(site.cycles * (p.stress / 90.) * wear);
    out.scars = unit(site.impact * (.01 * p.impact) * wear);
    out.coat = site.coat * exposed;

    // Mobile liquid can abrade without dissolving the substrate. Volatile
    // loss can occur even with no mobile liquid and no atmosphere.
    const bool volatileSurface = site.volatileMantle || ice || m.name == "Dust and ice";
    const double loss = site.solvent * m.solubility + site.volatileLoss * (volatileSurface ? 1. : .12);
    out.dissolve = unit(loss * (.01 * p.solution) * wear);

    double initialPores = .14 + .38 * m.voids;
    if (out.origin == "Gas expansion") initialPores += .81;
    if (out.origin == "Dust accretion") initialPores += .57;
    out.pores = unit(initialPores * (.01 * p.pores) * (.5 + out.size) + .71 * out.dissolve);
    const bool banded = out.origin == "Sedimentation" || out.origin == "Metamorphism";
    out.layers = (.01 * p.bedding) * (banded ? 1. : .52 * m.layering) * (.24 + .87 * out.size);
    applyJointing(out, p.joints);
    return out;
}

} // namespace lithos
