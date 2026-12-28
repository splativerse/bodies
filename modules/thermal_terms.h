#pragma once
#include <cmath>
#include <string_view>

namespace stars::thermal {
// These are derived outputs of a single model. Independent inputs such
// as surface-temperature or heat-below may themselves be stated.
inline bool validTerms(std::string_view model, double base, double direct) {
    return std::isfinite(base) && base >= 0 && std::isfinite(direct) && direct >= 0 &&
           (model == "vacuum-equilibrium" || (model == "uniform-temperature" && direct == 0));
}
} // namespace stars::thermal
