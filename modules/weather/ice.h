#pragma once
#include <cmath>

namespace weather {
// IAPWS R14-08(2011), equation 6. The caller excludes temperatures
// outside 50–273.16 K. This is the pure ice Ih / vapour reference.
inline double pressurePa(double kelvin) {
    const double t = kelvin/273.16;
    const double exponent = -21.2144006 * std::pow(t,0.00333333333)
                           + 27.3203819 * std::pow(t,1.20666667)
                           - 6.10598130 * std::pow(t,1.70333333);
    return 611.657 * std::exp(exponent/t);
}

} // namespace weather
