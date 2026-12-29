#pragma once
#include "exchange.h"
#include "../../system/places.h"

namespace regolith {

// A fixed initial condition. The cap is described on the reference sphere,
// independently of the height grid, its wet mask and the transport rule.
struct Deposit {
    double massKg, radiusM, pitchM;
    std::vector<double> loading; // kg per slope m² in the receiving survey
};

namespace detail {
struct Cap {
    places::Vec centre, up, east, north;
    double sphere, radius, chord;

    places::Vec at(double x, double y, double angle) const {
        using namespace places;
        if (!angle) return up;
        return up*std::cos(angle) + (east*x+north*y)*(std::sin(angle)/(angle*sphere));
    }

    // Fraction of the total mass per projected square metre. Squared
    // chord length divided by the rim's squared chord is the fraction t
    // of spherical cap area enclosed. Integral of 6(1-t)^5 is one.
    double density(double x, double y) const {
        using namespace places;
        const double angle = std::hypot(x,y)/sphere;
        const Vec delta = at(x,y,angle)-centre;
        const double w = 1-dot(delta,delta)*(sphere/chord)*(sphere/chord);
        if (w <= 0) return 0;
        const double jacobian = angle ? std::sin(angle)/angle : 1;
        return 6*w*w*w*w*w*jacobian/(pi*chord*chord);
    }

    // Integrate the square rather than sampling its centre. Resolve the
    // clipped rim more finely. A minimum two-pitch radius bounds recursion.
    double fraction(double x, double y, double half) const {
        using namespace places;
        const auto u = at(x,y,std::hypot(x,y)/sphere);
        const double arc = sphere*std::atan2(length(cross(u,centre)),dot(u,centre));
        const double reach = std::sqrt(2.)*half;
        if (arc >= radius+reach) return 0;
        if (half > radius/32 || (arc+reach > radius && half > radius/256)) {
            const double h = half*.5;
            return fraction(x-h,y-h,h)+fraction(x+h,y-h,h)+fraction(x-h,y+h,h)+fraction(x+h,y+h,h);
        }
        // Six-point Gauss-Legendre rule in each axis.
        constexpr double x1=.2386191860831969, x2=.6612093864662645, x3=.9324695142031521;
        constexpr double w1=.4679139345726910, w2=.3607615730481386, w3=.1713244923791704;
        constexpr double nodes[]{-x3,-x2,-x1,x1,x2,x3}, weights[]{w3,w2,w1,w1,w2,w3};
        double sum = 0;
        for (int i=0; i<6; ++i) for (int j=0; j<6; ++j)
            sum += weights[i]*weights[j]*density(x+half*nodes[i],y+half*nodes[j]);
        return half*half*sum;
    }
};
} // namespace detail

inline std::optional<Deposit> deposit(const Survey& grid, const places::Vec& centre,
        const places::Vec& up, const places::Vec& east, const places::Vec& north,
        double sphere, double radius, double kg) {
    if (!(sphere > 0 && grid.pitch > 0 && radius >= 2*grid.pitch && radius <= places::pi*sphere &&
          kg >= 0 && std::isfinite(kg))) return {};
    const detail::Cap cap{centre,up,east,north,sphere,radius,2*sphere*std::sin(.5*radius/sphere)};
    Deposit result{kg,radius,grid.pitch,std::vector<double>(grid.height.size())};
    if (kg == 0) return result;
    double total = 0;
    const int n = grid.side;
    for (int y=0; y<n; ++y) for (int x=0; x<n; ++x) {
        if (!grid.inside(x,y)) continue;
        const double part = cap.fraction((x-n/2)*grid.pitch,(y-n/2)*grid.pitch,.5*grid.pitch);
        total += part;
        const double sigma = kg*part/grid.area(x,y);
        if (!std::isfinite(sigma) || (part > 0 && sigma == 0)) return {};
        result.loading[y*n+x] = sigma;
    }
    // Never scale a clipped survey back up to the declared total.
    if (!(total <= 1+1e-8)) return {};
    return result;
}
} // namespace regolith
