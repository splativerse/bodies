#pragma once
#include "stock.h"
#include "../../system/jet_scale.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>
#include <vector>

namespace weather {
struct OpticalProfile {
    double radiusRatio, thicknessRatio;
    std::array<double,4> fractions{}; // Shares of vertical optical depth, bottom first.

    struct Bounds { double baseRadiusRatio, topRadiusRatio; };
    Bounds bounds(double insetFraction) const {
        // Contract every bin about the same optical centroid. Its share
        // stays fixed, so extinction per unit length grows by 1/(1-inset).
        double centroid = 0;
        for (size_t i = 0; i < fractions.size(); ++i)
            centroid += fractions[i]*(i+.5)/fractions.size();
        return {radiusRatio-thicknessRatio/2 + thicknessRatio*insetFraction*centroid,
                radiusRatio+thicknessRatio/2 - thicknessRatio*insetFraction*(1-centroid)};
    }
};

// A clear base and an icy first step bracket the onset of saturation.
// Follow the same dry expansion as inventory() up to the first deposition.
// Return zero when we cannot distinguish the base from the reference.
inline double firstIceRise(const Parcel& parcel) {
    const auto& a = parcel.levels[0];
    const auto& b = parcel.levels[1];
    const double k = parcel.dryExponent;
    if (!(k > 0 && a.pressurePa > b.pressurePa && b.pressurePa > 0 &&
          a.iceMassFraction == 0 && b.iceMassFraction > 0)) return 0;
    const double logStep = std::log(b.pressurePa/a.pressurePa);
    const auto saturated = [&](double t) {
        return parcel.startMoleFraction*a.pressurePa*std::exp(t*logStep)
            >= pressurePa(a.temperatureK*std::exp(t*k*logStep));
    };
    if (saturated(0) || !saturated(1)) return 0;
    double lo = 0, hi = 1;
    for (int i = 0; i < 48; ++i) {
        const double mid = (lo+hi)/2;
        if (saturated(mid)) hi = mid;
        else lo = mid;
    }
    return b.riseM*std::expm1(hi*k*logStep)/std::expm1(k*logStep);
}

// Split the inventory's pressure trapezoids at equal height increments.
// With constant gravity and mass extinction both factors cancel in the shares.
inline std::optional<OpticalProfile> opticalProfile(const Parcel& parcel, double referenceM, double bodyRadiusM) {
    const auto& levels = parcel.levels;
    const auto icy = [](const auto& level) { return level.iceMassFraction > 0; };
    if (std::count_if(levels.begin(),levels.end(),icy) < 2) return {};
    auto base = std::find_if(levels.begin(),levels.end(),icy);
    if (base != levels.begin()) --base; // Include the ramp from the last clear sample.
    const double bottom = base == levels.begin() ? firstIceRise(parcel) : base->riseM;
    const double top = levels.back().riseM;
    if (!(top > bottom && referenceM+bottom > bodyRadiusM && referenceM+top <= 2*bodyRadiusM)) return {};
    OpticalProfile result{(referenceM+(bottom+top)/2)/bodyRadiusM,(top-bottom)/bodyRadiusM};
    if (!(result.radiusRatio-result.thicknessRatio/2 > 1 && result.radiusRatio+result.thicknessRatio/2 <= 2))
        return {};
    auto& bins = result.fractions;
    for (auto it = base; it+1 != levels.end(); ++it) {
        const auto& a = *it;
        const auto& b = *(it+1);
        // Keep the inventory's full pressure weight. Distribute the first
        // ramp only above saturation, without creating or losing ice.
        const double start = it == base ? bottom : a.riseM;
        const double dz = b.riseM-start, dp = a.pressurePa-b.pressurePa;
        if (!(dz > 0 && dp > 0)) return {};
        double lo = 0;
        for (std::size_t i = 0; i < bins.size(); ++i) {
            const double edge = std::lerp(bottom,top,double(i+1)/bins.size());
            const double hi = std::clamp((edge-start)/dz,0.,1.);
            // Height and ice fraction both vary linearly with pressure.
            // The value at the midpoint integrates each clipped piece exactly.
            bins[i] += dp*(hi-lo)*std::lerp(a.iceMassFraction,b.iceMassFraction,(hi+lo)/2);
            lo = hi;
        }
    }
    const double sum = std::accumulate(bins.begin(),bins.end(),0.);
    if (!(sum > 0 && std::isfinite(sum))) return {};
    for (auto& bin : bins) bin /= sum;
    return result;
}

// At fixed latitude the distance to the spin axis scales with radius.
// No external torque at fixed latitude gives (spin + rate) r² constant.
// Factor the difference of squares to retain small rises on large worlds.
inline double torqueFreeChange(double inertialRate, double fromM, double toM) {
    const double change = (fromM-toM)/toM;
    return inertialRate*change*(2+change);
}

struct AscentWind {
    double spinRadPerSec, referenceRadiusM, centroidRadiusM, driftRadiusM, speedRadiusM;
    int profiles;
    double speedMps() const {
        return speedRadiusM*torqueFreeChange(spinRadPerSec,referenceRadiusM,driftRadiusM);
    }
};

// A single angular rate across a seasonal cycle keeps phase independent
// of the epoch first requested. Include only mass actually supported.
struct IceMoment {
    double mass = 0, moment = 0;
    int profiles = 0;
    void include(double kgM2, double heightM) {
        if (kgM2 > 0) {
            mass += kgM2;
            moment += kgM2*heightM;
            ++profiles;
        }
    }
};

// Use the centres of the two halves that the optical consumer can move.
struct Momentum {
    double slip, spinRadPerSec, lowerRadiusM = 0, upperRadiusM = 0;
    int profiles = 0;

    void include(const OpticalProfile& p, double radiusM) {
        const double quarter = p.thicknessRatio/4;
        ++profiles;
        lowerRadiusM += ((p.radiusRatio-quarter)*radiusM-lowerRadiusM)/profiles;
        upperRadiusM += ((p.radiusRatio+quarter)*radiusM-upperRadiusM)/profiles;
    }

    double upperRate(double lowerRate) const {
        return lowerRate + slip*torqueFreeChange(spinRadPerSec+lowerRate,lowerRadiusM,upperRadiusM);
    }
};

struct Detail {
    static constexpr int width = 512, height = width, precision = 8;
    int repeats = 0;
    std::vector<unsigned char> pixels;
};

// Keep the scene parameters and the evaluated displacement together.
// Each latitude translates rigidly, so its integrated depth is unchanged.
struct Flow {
    double drift, amplitudeA, rateA, amplitudeB, rateB;
    double phaseRad, sineRad, cosineRad;
    double phaseAt(double y) const {
        return phaseRad + sineRad*std::sin(11*y) + cosineRad*std::cos(23*y);
    }
};

struct Sheet {
    double radiusRatio = 1, depth = 0, driftRadPerSec = 0, phaseRad = 0;
    double thicknessRatio = 0, probeLatitudeDeg = 0, probeLongitudeDeg = 0;
    int width = 512, height = 256, precision = 8;
    std::vector<uint16_t> pixels;
    Detail detail;
    struct Band { int latitudeDeg, step; double iceKgM2; };
    std::optional<Band> band;
    std::optional<OpticalProfile> profile;
    struct Drift { double radPerSec, phaseRad; };
    std::optional<Drift> upper;
    std::optional<Momentum> momentum;
    std::optional<AscentWind> ascentWind;
    std::optional<Flow> flow;
    std::optional<double> taper;
};

namespace pattern {
constexpr double pi = 3.14159265358979323846;
inline double smooth(double u) { return u*u*(3-2*u); }
inline double blend(double a, double b, double f) { return a+(b-a)*f; }

inline double lattice(uint64_t seed, int a, int b, int c) {
    uint64_t n = seed + uint64_t(a)*0x9e3779b97f4a7c15ULL + uint64_t(b)*0x632be59bd9b4e019ULL
                      + uint64_t(c)*0x94d049bb133111ebULL;
    n = (n^(n>>30))*0xbf58476d1ce4e5b9ULL;
    n = (n^(n>>27))*0x94d049bb133111ebULL;
    return double((n^(n>>31))>>40)/8388608. - 1.;
}

// Interpolate a repeatable three-dimensional field on the unit sphere.
// Longitude is never used as a lattice coordinate, including at the seam.
inline double noise(uint64_t seed, double x, double y, double z) {
    int i = int(std::floor(x)), j = int(std::floor(y)), k = int(std::floor(z));
    const double u = smooth(x-i), v = smooth(y-j), w = smooth(z-k);
    const auto row = [&](int b, int c) { return blend(lattice(seed,i,b,c),lattice(seed,i+1,b,c),u); };
    return blend(blend(row(j,k),row(j+1,k),v),blend(row(j,k+1),row(j+1,k+1),v),w);
}

// Both the displacement and the stretched wisps must join across the tile.
inline double periodic(uint64_t key, int nx, int ny, double u, double v) {
    const double x = (u-std::floor(u))*nx, y = (v-std::floor(v))*ny;
    const int i = int(x), j = int(y);
    const auto row = [&](int b) {
        return blend(lattice(key,i,b,0),lattice(key,(i+1)%nx,b,0),smooth(x-i));
    };
    return blend(row(j),row((j+1)%ny),smooth(y-j));
}

inline double wisps(uint64_t key, double u, double v) {
    const double x = u + .08*periodic(key,4,5,u,v) + .016*periodic(key+1,12,17,u,v);
    const double y = v + .05*periodic(key+2,3,4,u,v) + .009*periodic(key+3,9,14,u,v);
    // Leave contrast at scales below one band width (1/32 of a tile).
    // Bend the small filaments around the same larger structures.
    const double a = x + .008*periodic(key+10,24,38,x,y);
    const double b = y + .006*periodic(key+11,16,26,x,y);
    return .30*periodic(key+4,5,8,x,y) + .25*periodic(key+5,9,22,x,y)
         + .23*periodic(key+6,15,50,x,y) + .21*periodic(key+7,33,106,a,b)
         + .17*periodic(key+8,74,177,a,b) + .12*periodic(key+9,151,241,u,v);
}

// Use the same midlatitude length convention as the envelope provider.
// Available spin and equatorial flow set a band scale. The unresolved
// eddies are illustrative, frozen in a frame that drifts relative to land.
inline double bandCount(double radius, double spin, double speed) {
    if (!(spin > 0 && speed > 0)) return 0;
    const double beta = stars::jets::gradient(spin,radius,std::sqrt(0.5));
    return std::clamp(pi*radius/stars::jets::spacing(beta,speed),1.,48.);
}

inline double coverage(uint64_t key, double bands, double lat, double lon) {
    const double c = std::cos(lat), y = std::sin(lat), x = c*std::sin(lon), z = c*std::cos(lon);
    const double large = noise(key,4*x,4*y,4*z);
    const double fine = noise(key+1,11*x,11*y,11*z);
    const double bend = .078*large + .034*fine;
    // Vary the thickness within a jet. Higher harmonics follow its bend
    // so the fine streaks remain parallel through the broad eddies.
    const double wave = std::sin(bands*(lat+bend) + 2*pi*(key%65536)/65536.);
    const double phase = bands*(lat+bend);
    const double ribbon = std::sin(3*phase+fine) + .6*std::sin(5*phase+large);
    const double stripe = bands > 0 ? (.70*wave+.30*ribbon)*c : 0;
    const double shear = y + c*bend;
    const double clumps = noise(key+2,9*x,24*shear,9*z);
    const double detail = noise(key+3,23*x,53*shear,23*z);
    const double thread = noise(key+4,46*x,90*shear,46*z);
    const double density = .40 + .43*stripe + .22*large + .26*clumps + .19*detail + .10*thread;
    return smooth(std::clamp(density,0.,1.));
}

// A climate cell bounds the available stock. Within it, break the
// centreline into fronts with a meandering axis and feathered margins.
// Use spherical coordinates for the noise so it closes at the date line.
inline double front(uint64_t key, double lat, double lon, int centre) {
    const double c = std::cos(lat), y = std::sin(lat);
    const double x = c*std::sin(lon), z = c*std::cos(lon);
    const double eddy = noise(key+5,13*x,13*y,13*z);
    const double shear = noise(key+6,31*x,31*y,31*z);
    const double fine = noise(key+7,58*x,58*y,58*z);
    const double offset = (lat*180/pi-centre)/5;
    const double curl = noise(key+8,96*x,96*y,96*z);
    const double angle = offset - .44*eddy - .23*shear - .12*fine - .055*curl;
    const auto ramp = [](double v) { return smooth(std::clamp(v,0.,1.)); };
    const double edge = ramp((.90-std::abs(offset))/.52);
    const double ridge = ramp((.76-std::abs(angle))/.63);
    const double breaks = ramp(.52 + .95*shear + .53*fine + .29*curl);
    return edge*ridge*breaks;
}

// Integrate the linear interpolation basis of one row against cos(latitude).
// At either pole the last half pixel is constant instead of a linear ramp.
inline double rowArea(int j, int height) {
    const double d = pi/height;
    if (j == 0 || j == height-1)
        return 1 - 2*std::sin(d/2)*std::cos(d)/d;
    return std::sin((j+.5)*d)*2*(1-std::cos(d))/d;
}
} // namespace pattern

inline std::optional<Flow> flowAt(double lower, double upper, double deformation, double seconds) {
    const double delta = lower-upper;
    const double drift = (lower+upper)/2;
    const double a = .028*deformation, b = .009*deformation;
    const double rateA = 11*delta, rateB = 19*delta;
    const auto phase = [seconds](double rate) { return std::remainder(rate*seconds,2*pattern::pi); };
    if (!std::isfinite(rateA*seconds) || !std::isfinite(rateB*seconds) || !std::isfinite(drift*seconds))
        return {};
    return Flow{drift,a,rateA,b,rateB,phase(drift),a*std::sin(phase(rateA)),b*std::sin(phase(rateB))};
}

// Conserve the area mean vertical optical depth of the bilinearly sampled
// 8-bit mask, over either the full sphere or the supplied climate cell.
// A quantised maximum is always 255 so depth is also the field peak.
inline bool distribute(Sheet& out, uint64_t key, double bands, double mean,
                       std::optional<int> latitudeDeg = {}) {
    if (latitudeDeg && (*latitudeDeg < -90 || *latitudeDeg > 90 || *latitudeDeg % 10)) return false;
    // Give a 10 degree cell about 57 rows. Meridians converge near a
    // pole, so fewer columns there still resolve a similar arc length.
    out.precision = 8;
    out.height = latitudeDeg ? 1024 : 256;
    out.width = !latitudeDeg || std::abs(*latitudeDeg) >= 80 ? 512 :
                std::abs(*latitudeDeg) >= 60 ? 1024 : 2048;
    const int w = out.width, h = out.height;
    std::vector<double> density(w*h);
    double peak = 0;
    for (int j=0; j<h; ++j) {
        const double y = .5-(j+.5)/h;
        // Each texel contributes up to one row pitch either side of its centre.
        if (latitudeDeg && std::abs(180*y-*latitudeDeg) + 180./h > 5) continue;
        // Every longitude samples the same point where the map clamps to a pole.
        const bool pole = j == 0 || j == h-1;
        const double lat = pattern::pi*(pole ? std::copysign(.5,y) : y);
        for (int i=0; i<w; ++i) {
            const double lon = pole ? 0 : 2*pattern::pi*((i+.5)/w-.5);
            double value = pattern::coverage(key,bands,lat,lon);
            if (latitudeDeg) value *= pattern::front(key,lat,lon,*latitudeDeg);
            density[j*w+i] = value;
            peak = std::max(peak,value);
        }
    }
    if (!(peak > 0)) return false;
    double sum = 0, area = 2*w;
    out.pixels.resize(w*h);
    for (int j=0; j<h; ++j) {
        const double weight = pattern::rowArea(j,h);
        for (int i=0; i<w; ++i) {
            const int index = j*w+i;
            out.pixels[index] = static_cast<unsigned char>(std::lround(255*density[index]/peak));
            sum += out.pixels[index]*weight;
        }
    }
    if (latitudeDeg) {
        // The supplied column is a mean over the full climate cell, including
        // its clear margins. Longitude interpolation preserves the row sum.
        const double south = std::max(-90,*latitudeDeg-5)*pattern::pi/180;
        const double north = std::min(90,*latitudeDeg+5)*pattern::pi/180;
        area = w*(std::sin(north)-std::sin(south));
    }
    out.depth = mean/(sum/(255*area));
    return std::isfinite(out.depth) && out.depth > 0;
}

inline int detailRepeats(const Sheet& field, std::optional<double> angularWidth) {
    if (!(field.thicknessRatio > 0)) return 0;
    // Target a period of 32 slab widths at the equator. The same angular
    // pitch in both directions requires an even number of repeats.
    const double half = angularWidth ? pattern::pi/(32 * *angularWidth) :
                                      pattern::pi*field.radiusRatio/(32*field.thicknessRatio);
    return 2*int(std::round(std::clamp(half,1.,8192.)));
}

inline void detailPixels(Detail& tile, uint64_t key) {
    constexpr int n = Detail::width, count = n*n;
    std::vector<double> values(count);
    for (int j=0; j<n; ++j) for (int i=0; i<n; ++i)
        values[j*n+i] = pattern::wisps(key,(i+.5)/n,(j+.5)/n);
    // Give the clear and opaque tails equal weight. Complementary ranks
    // sum to 255 even after rounding, preserving a mean multiplier of one.
    std::vector<int> order(count);
    std::iota(order.begin(),order.end(),0);
    std::sort(order.begin(),order.end(),[&](int a, int b) {
        return values[a] == values[b] ? a < b : values[a] < values[b];
    });
    tile.pixels.resize(count);
    for (int i=0; i<count/2; ++i) {
        const double t = std::clamp(((i+.5)/count-.08)/.84,0.,1.);
        const int byte = int(std::lround(255*pattern::smooth(t)));
        tile.pixels[order[i]] = byte;
        tile.pixels[order[count-1-i]] = 255-byte;
    }
}

inline void addDetail(Sheet& field, uint64_t key, std::optional<double> angularWidth = {}) {
    field.detail.repeats = detailRepeats(field,angularWidth);
    if (field.detail.repeats) detailPixels(field.detail,key);
}

// Longitude wraps. The globe extends its edge rows to the poles, while
// the detail repeats vertically as well.
inline double bilinear(const auto& map, double x, double y, bool repeatY) {
    const int w = map.width, h = map.height;
    const double u = w*(x-std::floor(x))-.5;
    const double v = repeatY ? h*(y-std::floor(y))-.5 : std::clamp(h*y-.5,0.,double(h-1));
    const int left = int(std::floor(u));
    const int top = int(std::floor(v));
    const auto row = [&](int j) {
        return pattern::blend(map.pixels[j*w+(left+w)%w],map.pixels[j*w+(left+1+w)%w],u-left);
    };
    return pattern::blend(row((top+h)%h),row((top+1)%h),v-top)/(map.precision == 16 ? 65535 : 255);
}

struct Depths { double lower, upper, total, insetFraction = 0; };

inline Depths depthsAt(const Sheet& field, double latitudeDeg, double longitudeDeg, bool resolved = false) {
    const double lat = latitudeDeg*pattern::pi/180, v = .5-latitudeDeg/180;
    const auto u = [longitudeDeg](double phase) { return .5 + longitudeDeg/360-phase/(2*pattern::pi); };
    const auto coarse = [&](double phase) { return bilinear(field,u(phase),v,false)*field.depth; };
    const double envelope = coarse(field.flow ? field.flow->phaseAt(std::sin(lat)) : field.phaseRad);
    const double n = resolved ? field.detail.repeats : 0;
    // cos(pi/2) can leave a tiny longitude-dependent inset at the pole.
    const double fade = n && std::abs(latitudeDeg) < 90 ?
        pattern::smooth(std::clamp(std::cos(lat)/.10,0.,1.)) : 0;
    const auto tile = [&](double phase, double repeats) {
        return repeats ? bilinear(field.detail,u(phase)*repeats,v*repeats/2,true) : .5;
    };
    const auto multiplier = [fade](double detail) { return 1+(2*detail-1)*fade; };
    const double detail = tile(field.phaseRad,n);
    const double lower = envelope*multiplier(detail);
    if (field.taper)
        return {lower,lower,lower,*field.taper*fade*(1-detail)};
    // A half turn of the upper tile keeps the two views distinct even at
    // epoch zero. Without flow, preserve the original two independent maps.
    if (!field.upper || !field.profile || (field.flow ? !n : field.upper->phaseRad == field.phaseRad))
        return {lower,lower,lower};
    const double upper = (field.flow ? envelope : coarse(field.upper->phaseRad)) *
                         multiplier(tile(field.upper->phaseRad,field.flow ? -n : n));
    const auto& f = field.profile->fractions;
    // Weight whole columns, with the detail sampled at each column's phase.
    // Bound the result even when the four shares round to just over one.
    const double total = (f[0]+f[1])*lower + (f[2]+f[3])*upper;
    return {lower,upper,std::clamp(total,std::min(lower,upper),std::max(lower,upper))};
}

inline double depthAt(const Sheet& field, double latitudeDeg, double longitudeDeg, bool resolved = false) {
    return depthsAt(field,latitudeDeg,longitudeDeg,resolved).total;
}
} // namespace weather
