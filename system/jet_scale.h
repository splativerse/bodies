#pragma once
#include <cmath>

namespace stars::jets {
// Rhines (1975) k_beta = sqrt(beta / (2 U)). We choose half a wavelength
// between neighboring light and dark bands. Both speeds are magnitudes.
inline double gradient(double rotation, double radiusM, double cosine) {
    return 2 * rotation * cosine / radiusM;
}
inline double spacing(double beta, double speed) {
    return std::acos(-1.) * std::sqrt(2 * speed / beta);
}
} // namespace stars::jets
