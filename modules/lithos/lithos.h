#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lithos {

// V1 recipe. Size is the longest bounding-box span in mm. All other numeric
// controls besides the seed use the atlas scale of 0..100.
struct Controls {
    std::uint32_t seed = 1729;
    std::string material = "Local", origin = "Typical";
    double fabric = 55, sizeMm = 350, form = 44, joints = 74, bedding = 74, pores = 46;
    double exposure = 48, transport = 98, wind = 85, stress = 54, solution = 77, impact = 55;
};

// Optional site coloration. Tint is packed sRGB (0xRRGGBB).
enum class Frost { Absent, Cavities, Mantle };

// A resolved site, independent of any world name. Weights are dimensionless
// in [0,1]. Supply all weights from observations or an explicit scenario.
struct Site {
    std::string material, origin;
    double liquid, solvent, wind, cycles, impact, volatileLoss, coat;
    bool volatileMantle;
    std::optional<std::uint32_t> tint;
    Frost frost;

    Site(std::string_view material, std::string_view origin, double liquid,
         double solvent, double wind, double cycles, double impact,
         double volatileLoss, double coat, bool volatileMantle,
         std::optional<std::uint32_t> tint = {}, Frost frost = Frost::Absent)
        : material(material), origin(origin), liquid(liquid), solvent(solvent),
          wind(wind), cycles(cycles), impact(impact), volatileLoss(volatileLoss),
          coat(coat), volatileMantle(volatileMantle), tint(tint), frost(frost) {}
};

struct Palette {
    std::uint32_t base, dark, pale, tint;
    double grain;
    Frost frost;
};

// Layer amplitude may exceed one at the largest sizes.
struct Expression {
    std::uint32_t seed;
    std::string material, origin, grade;
    double axisM, fabric, form, densityKgM3, roughness, metalness;
    double size, roll, cut, cracks, dissolve, scars, pores, layers, joint, rounding, relief, coat;
    Palette palette;
};

// Invalid categories, nonfinite values and out-of-range inputs throw
// std::invalid_argument. Only reference replay needs the preset lookup.
Site referenceSite(std::string_view name);
Expression express(const Site&, const Controls&);

// Local frame, Y up. Colors are linear RGB. Indices wind outwards.
struct Vertex {
    std::array<float, 3> positionM, normal, color;
};

struct Mesh {
    Expression expression;
    int level;
    std::vector<Vertex> vertices;
    std::vector<std::array<std::uint32_t, 3>> triangles;
    std::array<double, 3> sizeM;
    double areaM2, volumeM3, sphericity, massKg;
};

// Detail levels 1..6 sample the same seeded surface. As in v1, each
// level is centered in XZ, grounded and scaled to the requested span.
Mesh specimen(const Site&, const Controls&, int level);

// Position-only output for consumers that supply their own material.
// Fresh fractures need no assumed constituent, density or optical response.
// axisM is the longest span in metres and joints uses the v1 scale 0..100.
struct Geometry {
    struct Point { std::array<float, 3> positionM; };
    std::uint32_t seed;
    std::vector<Point> vertices;
    std::vector<std::array<std::uint32_t, 3>> triangles;
    std::array<double, 3> sizeM;
};
// Keep the reference study reproducible. Broken faces vary the joint
// envelope before fitting, independently of erosion or material evidence.
enum class Fracture { Reference, BrokenFaces };
Geometry freshFracture(std::uint32_t seed, double axisM, double joints, int level,
                       Fracture = Fracture::Reference);
Geometry geometry(const Site&, const Controls&, int level, Fracture = Fracture::Reference);

} // namespace lithos
