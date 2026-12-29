#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace lithos {

// V1 recipe. Size is the longest bounding-box span in mm. All other numeric
// controls besides the seed use the atlas scale of 0..100.
struct Controls {
    std::uint32_t seed = 1729;
    std::string material = "Local", origin = "Typical";
    double fabric = 55, sizeMm = 350, form = 44, joints = 74, bedding = 74, pores = 46;
    double exposure = 48, transport = 98, wind = 85, stress = 54, solution = 77, impact = 55;
};

// A resolved site, independent of any world name. Weights are dimensionless
// in [0,1]. Supply all weights from observations or an explicit scenario.
struct Site {
    std::string material, origin;
    double liquid, solvent, wind, cycles, impact, volatileLoss, coat;
    bool volatileMantle;

    Site(std::string_view material, std::string_view origin, double liquid,
         double solvent, double wind, double cycles, double impact,
         double volatileLoss, double coat, bool volatileMantle)
        : material(material), origin(origin), liquid(liquid), solvent(solvent),
          wind(wind), cycles(cycles), impact(impact), volatileLoss(volatileLoss),
          coat(coat), volatileMantle(volatileMantle) {}
};

// The seed, fabric and form travel with the specimen for later geometry.
// Layer amplitude may exceed one at the largest sizes.
struct Expression {
    std::uint32_t seed;
    std::string material, origin, grade;
    double axisM, fabric, form, densityKgM3, roughness, metalness;
    double size, roll, cut, cracks, dissolve, scars, pores, layers, joint, rounding, relief, coat;
};

// Invalid categories, nonfinite values and out-of-range inputs throw
// std::invalid_argument. Only reference replay needs the preset lookup.
Site referenceSite(std::string_view name);
Expression express(const Site&, const Controls&);

} // namespace lithos
