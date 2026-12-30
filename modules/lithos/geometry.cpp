// Lithos v1 formation and wear. The icosphere order, simplex gradients and
// sRGB transfer follow Three.js (see THREE-LICENSE.txt).
#include "lithos.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
#include <type_traits>

namespace lithos {
namespace {

constexpr double pi = 3.141592653589793;
struct Vec {
    double x, y, z;
    Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vec operator*(double k) const { return {x*k, y*k, z*k}; }
    double dot(Vec b) const { return x*b.x + y*b.y + z*b.z; }
    Vec cross(Vec b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
    double length() const { return std::sqrt(dot(*this)); }
    Vec unit() const { return *this * (1 / length()); }
    std::array<float, 3> pack() const { return {float(x), float(y), float(z)}; }
};
Vec unpack(std::array<float, 3> v) { return {v[0], v[1], v[2]}; }
double clamp(double x) { return std::clamp(x, 0., 1.); }
double square(double x) { return x*x; }
template<class T> T mix(T a, T b, double t) { return a + (b-a)*t; }

struct Sphere {
    std::vector<Vec> rays;
    std::vector<std::array<std::uint32_t, 3>> triangles;
};

// Subdivide each face on a triangular grid and weld edges before sampling.
// Keep first-use order and float rounding for corresponding v1 probes.
Sphere subdivide(int n) {
    const double t = (1 + std::sqrt(5.)) / 2;
    const Vec corners[] = {
        {-1,t,0}, {1,t,0}, {-1,-t,0}, {1,-t,0}, {0,-1,t}, {0,1,t},
        {0,-1,-t}, {0,1,-t}, {t,0,-1}, {t,0,1}, {-t,0,-1}, {-t,0,1}
    };
    constexpr int faces[][3] = {
        {0,11,5}, {0,5,1}, {0,1,7}, {0,7,10}, {0,10,11},
        {1,5,9}, {5,11,4}, {11,10,2}, {10,7,6}, {7,1,8},
        {3,9,4}, {3,4,2}, {3,2,6}, {3,6,8}, {3,8,9},
        {4,9,5}, {2,4,11}, {6,2,10}, {8,6,7}, {9,8,1}
    };
    Sphere sphere;
    sphere.rays.reserve(10*n*n + 2);
    sphere.triangles.reserve(20*n*n);
    std::map<std::array<long, 3>, std::uint32_t> indices;
    for (const auto& face : faces) {
        const Vec a = corners[face[0]], b = corners[face[1]], c = corners[face[2]];
        auto index = [&](int i, int j) {
            const Vec start = mix(a, c, double(i)/n), end = mix(b, c, double(i)/n);
            const Vec point = i == n ? start : mix(start, end, double(j)/(n-i));
            const Vec v = unpack(point.unit().pack());
            const std::array<long, 3> key{
                std::lround(v.x*1e6), std::lround(v.y*1e6), std::lround(v.z*1e6)};
            auto [it, inserted] = indices.emplace(key, sphere.rays.size());
            if (inserted) sphere.rays.push_back(v.unit());
            return it->second;
        };
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n-i; ++j) {
                const auto left = index(i,j+1), right = index(i+1,j);
                sphere.triangles.push_back({left, right, index(i,j)});
                if (j+1 < n-i) sphere.triangles.push_back({left, index(i+1,j+1), right});
            }
        }
    }
    return sphere;
}

const Sphere& directions(int level) {
    if (level < 1 || level > 6) throw std::invalid_argument("Expected Lithos detail in [1,6]");
    static Sphere spheres[6];
    static std::once_flag ready[6];
    std::call_once(ready[level-1], [level] { spheres[level-1] = subdivide(1 << level); });
    return spheres[level-1];
}

struct Stream {
    std::uint32_t seed;
    double operator()() {
        auto n = (seed += 0x9e3779b9u);
        n = (n ^ (n >> 16)) * 0x21f0aaadu;
        n = (n ^ (n >> 15)) * 0x735a2d97u;
        return (n ^ (n >> 15)) / 4294967296.;
    }
};

// 3D simplex noise (Stefan Gustavson). The study samples its hash table
// with replacement from an independent stream.
struct Noise {
    int table[256];
    explicit Noise(std::uint32_t seed) {
        Stream random{seed ^ 0x98c62541u};
        for (int& entry : table) entry = int(random()*256);
    }
    double operator()(Vec p) const {
        const double skew = (p.x+p.y+p.z)*(1./3.);
        const int i = int(std::floor(p.x+skew)), j = int(std::floor(p.y+skew)),
                  k = int(std::floor(p.z+skew));
        constexpr double step = 1./6.;
        const double t = (i+j+k)*step;
        const Vec d = p - Vec{i-t,j-t,k-t};
        auto corner = [&](int x, int y, int z) {
            const double h = (x+y+z)*step;
            const Vec v{d.x-x+h, d.y-y+h, d.z-z+h};
            const double falloff = .6 - v.x*v.x - v.y*v.y - v.z*v.z;
            if (falloff <= 0) return 0.;
            const int hash = table[(i+x+table[(j+y+table[(k+z)&255])&255])&255] % 12;
            const double a = hash < 8 ? v.x : v.y, b = hash < 4 ? v.y : v.z;
            return square(square(falloff)) * ((hash & 1 ? -a : a) + (hash & 2 ? -b : b));
        };
        // Rank the three offsets, breaking ties in XYZ order.
        const int x = (d.x >= d.y) + (d.x >= d.z);
        const int y = (d.y > d.x) + (d.y >= d.z);
        const int z = 3-x-y;
        return 32 * (corner(0,0,0) + corner(x==2,y==2,z==2)
                     + corner(x>=1,y>=1,z>=1) + corner(1,1,1));
    }
};

Vec linear(std::uint32_t rgb) {
    auto channel = [](std::uint32_t bits) {
        const double c = (bits & 255) / 255.;
        return c < .04045 ? c*.0773993808 : std::pow(c*.9478672986 + .0521327014, 2.4);
    };
    return {channel(rgb>>16), channel(rgb>>8), channel(rgb)};
}

struct Plane { Vec normal; double offset; };
struct Fragment { Vec center; double tone; };
struct Crater { Vec center; double width; };

// All stochastic choices are made once, in recipe order. Changing detail
// or visiting rays in a different order cannot draw a new fracture system.
struct Formation {
    const Expression& e;
    const Noise noise{e.seed};
    const bool column = e.origin == "Lava contraction", glass = e.origin == "Quenching";
    const bool fold = e.origin == "Metamorphism", salt = e.origin == "Evaporation";
    const bool weld = e.origin == "Impact welding", rubble = e.origin == "Reaccumulation";
    const bool haze = e.origin == "Haze sintering", dust = e.origin == "Dust accretion";
    const bool cooling = e.origin == "Slow cooling", tidal = e.origin == "Tidal refreezing";
    const bool flow = e.origin == "Flow banding", frost = e.origin == "Frost deposition";
    const Vec base = linear(e.palette.base), dark = linear(e.palette.dark);
    const Vec pale = linear(e.palette.pale), tint = linear(e.palette.tint);
    const double frequency = std::exp2((55-e.fabric)/55);
    double vertical, depth, skew, tilt, phase;
    std::vector<Plane> planes;
    std::vector<Fragment> fragments;
    Plane cuts[5];
    Crater craters[14];

    explicit Formation(const Expression& expression) : e(expression) {
        Stream rng{e.seed};
        vertical = std::exp2((e.form/100 - .52)*4.3)
                 * (column ? 1.49 : fold ? .66 : e.origin == "Sedimentation" ? .79 : 1.);
        depth = (.54 + .38*rng()) * (glass ? .56 : 1.);
        skew = (rng()-.5)*.38;
        const int sides = column ? 6 : 4;
        for (int i = 0; i < sides; ++i) {
            const double a = i*pi*2/sides + .15*rng();
            planes.push_back({{std::cos(a), .14*(rng()-.5), std::sin(a)}, .8 + .17*rng()});
        }
        for (double side : {-1.,1.})
            planes.push_back({{.27*(rng()-.5), side, .21*(rng()-.5)}, .81 + .18*rng()});
        for (int i = 0; i < 13; ++i) {
            const double y = rng()*2-1, a = rng()*6.2832, b = std::sqrt(1-y*y);
            planes.push_back({{b*std::cos(a), y, b*std::sin(a)},
                              .79 + .44*rng() + .23*(1-e.joint) + (column ? .32 : 0)});
        }
        if (salt) planes.resize(6);
        auto point = [&] { return Vec{rng()*2-1, rng()*2-1, rng()*2-1}; };
        fragments.resize(std::lround(27*frequency));
        for (auto& f : fragments) f = {point(), rng()};
        tilt = .54*(rng()-.5);
        phase = rng()*6.28;
        for (auto& cut : cuts) cut = {point(), (rng()-.5)*1.3};
        for (auto& rim : craters) rim = {point().unit(), .008 + .066*square(rng())};
    }

    // Replace only the bounding faces. An independent stream keeps the
    // relief and wear samples on the same rock, at every detail level.
    void breakFaces() {
        Stream draw{e.seed ^ 0xb53e715du};
        planes.clear();
        const int sides = 3 + int(5*draw());
        const double azimuth = 2*pi*draw();
        const bool slab = (e.seed & 3u) == 0;
        const double taper = slab ? .16*(draw()-.5) : -.18 + .92*draw();
        for (int i = 0; i < sides; ++i) {
            const double angle = azimuth + 2*pi*(i + .32*(draw()-.5))/sides;
            const double lean = taper + .52*(draw()-.5);
            planes.push_back({{std::cos(angle), lean, std::sin(angle)}, .56 + .54*draw()});
        }
        // A broad base and a sloping break. Opposed oblique cuts can
        // leave a ridge, a single shoulder or most of the top intact.
        // Positive offsets keep the ray origin inside every half-space.
        planes.push_back({{.18*(draw()-.5), -1, .18*(draw()-.5)}, .62 + .23*draw()});
        const double a = 2*pi*draw(), x = std::cos(a), z = std::sin(a);
        const double slope = (slab ? .15 : 1.25)*square(draw());
        planes.push_back({{slope*x, 1, slope*z}, slab ? .52 : .53 + .53*draw()});
        const int breaks = slab ? 0 : int(4*draw());
        for (int i = 0; i < breaks; ++i) {
            const double angle = a + (i+1)*pi*.5 + .4*(draw()-.5);
            planes.push_back({{std::cos(angle), .7 + .6*draw(), std::sin(angle)}, .54 + .61*draw()});
        }
    }

    Vertex sample(Vec ray, bool colors) const;
};

Vertex Formation::sample(Vec ray, bool colors) const {
    const auto [x,y,z] = ray;
    double face = 0;
    for (const auto& plane : planes)
        face = std::max(face, ray.dot(plane.normal)/plane.offset);
    const double skin = mix(1., 1/face, (.5 + .5*e.joint)*(1-e.rounding));
    const double large = noise({.93*x, 1.03*y, z}), medium = noise(ray*3.6);
    const double small = noise(ray*12), grit = noise(ray*39);
    const double texture = column || glass || salt ? .23 : 1.;
    double radius = skin * (1 + texture*(.034*large + e.relief*(.48*large + .15*medium
                                                            + .044*small + .009*grit)));

    // Wind cuts the exposed faces and erodes a flute near the foot.
    const double windward = std::max(0., .78*x + .38*y + .54*z);
    radius = mix(radius, std::min(radius, .58/std::max(.1,windward)), clamp(e.cut*1.7));
    radius += e.cut*(.011*noise({2*x,13*y,9*z}) - .13*std::exp(-square(y+.38)/.085))*windward;

    // Primary structure survives in proportion to remaining angularity.
    const double birth = 1 - .79*e.rounding;
    const double cloud = noise(ray*2.8*frequency);
    double fragment = 0, edge = 0;
    if (weld || rubble) {
        double first = 20, second = 20;
        for (const auto& f : fragments) {
            const Vec diff = ray - f.center;
            const double dist = diff.dot(diff);
            if (dist < first) {
                second = first;
                first = dist;
                fragment = f.tone;
            } else second = std::min(second, dist);
        }
        edge = clamp(1 - (second-first)*13);
        radius += ((fragment-.5)*(weld ? .095 : .27) - edge*(weld ? .045 : .16))*birth;
    }
    if (haze || dust)
        radius = mix(radius, 1., haze ? .83 : .48) + (cloud*(haze ? .078 : .16) + medium*.048)*birth;
    const double fracture = glass ? std::hypot(x-.18,y+.22) : 0;
    if (glass) radius -= .34*clamp(1.3-2.3*fracture)*std::max(z,0.)*birth;
    if (e.origin == "Metal segregation")
        radius += birth*.026*std::abs(std::sin(frequency*19*(x-y*.3+z)));
    if (e.origin == "Freezing") radius += .043*birth*cloud;
    if (frost) radius += birth*(.08*y + .036*std::floor(3.8*(y+.14*large)));
    const double band = flow ? std::sin(24*(y+.25*std::sin(2*x+z))) : 0;
    if (flow) radius += birth*.052*band;
    if (cooling) radius += .045*birth*cloud;
    const double ridge = std::abs(x + .38*z + .058*medium);
    if (tidal) radius += birth*(.19*clamp(1-10*std::abs(ridge-.13)) - .15*clamp(1-ridge*16));

    // Anchor bedding and joints in the undeformed face coordinates.
    const Vec surface = ray*skin;
    const auto [u,v,w] = surface;
    const double warp = fold ? .32*std::sin(2.8*u+2*w+phase) : .018;
    const double strata = (v+tilt*u+.087*w+warp*large+.008*medium)*(18+13*e.size)*frequency + phase;
    const double bed = std::sin(strata) + .42*std::sin(strata*.44) + .23*std::sin(strata*2.06);
    const double weak = clamp(-bed*.86);
    radius += e.layers*((.014 + (.042*e.cut + .027*e.dissolve))*bed - .026*weak)*(1-.7*e.rounding);
    double seam = 0;
    for (const auto& cut : cuts) {
        const double d = std::abs(cut.normal.dot(surface) + cut.offset + .034*medium + .009*small);
        seam = std::max(seam, clamp(1 - d/(.018+.062*e.cracks)));
    }
    seam *= e.joint*(1-e.rounding*.82);
    radius -= (.022 + .084*e.cracks)*seam;
    const double cavity = clamp((noise({x*4+4,y*4,z*4}) + small*.06 - .29)*1.7);
    const double pit = e.pores*(cavity + .33*clamp((noise({x*10,y*10+8,z*10})-.4)*2));
    radius -= pit*.125;
    double scar = 0;
    for (const auto& rim : craters) {
        const double t = (1-rim.center.dot(ray))/rim.width;
        if (t < 1.35) scar += rim.width*(std::max(0.,1-t)*2.8 - .56*clamp(1-std::abs(t-.92)*3));
    }
    radius = std::clamp(radius - e.scars*scar, .32, 1.65);
    const Vec position = Vec{x+.52*skew*y, y*vertical, depth*z}*radius;

    if (!colors) return {position.pack(), {}, {}};
    const double speck = noise(ray*92);
    // Carry the same fragments, strata and surface damage into linear RGB.
    const double grain = cooling
        ? std::floor((noise(ray*(19*frequency)) + grit*.34)*3 + .5)*.32
        : (grit*.67 + speck*.79 + small*.23)*e.palette.grain*.66;
    const double tone = bed*e.layers*.61 + large*.23 + medium*.16 + grain;
    Vec c = mix(base, tone > 0 ? pale : dark, clamp(std::abs(tone)));
    if (cooling || fold)
        c = mix(c, pale, .84*clamp(1-std::abs(v-.29*u+.18*w+large*.12+.024*medium)*18));
    if (e.material == "Water ice") c = mix(c, pale, clamp(.2 + grit*.2 + weak*.28 + .21*y));
    if (weld || rubble) {
        c = mix(c, fragment > .54 ? pale : dark, std::abs(fragment-.54)*1.44);
        c = mix(c, dark, edge*.76);
    }
    if (frost) c = mix(c, pale, clamp(.52+.32*y+.13*cloud));
    if (flow) c = mix(c, dark, clamp(.7*band));
    if (tidal) c = mix(c, linear(0x9a5231), .75*clamp(1-ridge*9));
    if (glass) c = mix(c, pale, .24*clamp(std::sin(46*fracture))*std::max(0.,z));
    const bool icyPits = e.palette.frost == Frost::Cavities;
    if (icyPits) c = mix(c, linear(0xcee2eb), clamp(e.dissolve*cavity*1.42));
    if (e.palette.frost == Frost::Mantle) c = mix(c, pale, e.coat*clamp(1+medium));
    c = mix(c, tint, clamp(e.coat*(.9 + .48*medium + .32*y)));
    const double shade = 1 - .57*seam - (icyPits ? .19 : .72)*pit - .17*e.layers*weak - .8*e.scars*scar;
    c = c * ((.84 + .18*y + .15*small + .23*speck + .095*grit)*std::clamp(shade,.12,1.));
    return {position.pack(), {}, Vec{clamp(c.x), clamp(c.y), clamp(c.z)}.pack()};
}

template<class Output> void fit(Output& mesh, double axisM) {
    auto lo = mesh.vertices.front().positionM, hi = lo;
    for (const auto& vertex : mesh.vertices) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], vertex.positionM[i]);
            hi[i] = std::max(hi[i], vertex.positionM[i]);
        }
    }
    const Vec span = unpack(hi) - unpack(lo);
    const double scale = axisM / std::max({span.x,span.y,span.z});
    Vec center = (unpack(hi) + unpack(lo))*.5;
    center.y = lo[1];
    // V1 writes a float buffer between translation and scaling.
    auto transform = [&](std::array<float, 3> point) {
        const auto translated = (unpack(point) - center).pack();
        return (unpack(translated)*scale).pack();
    };
    for (auto& vertex : mesh.vertices) vertex.positionM = transform(vertex.positionM);
    const auto [x,y,z] = unpack(transform(hi)) - unpack(transform(lo));
    mesh.sizeM = {x,y,z};
}

template<class Output> void sample(Output& mesh, const Expression& expression, int level,
                                   Fracture fracture = Fracture::Reference) {
    const auto& sphere = directions(level);
    Formation formation(expression);
    if (fracture == Fracture::BrokenFaces) formation.breakFaces();
    mesh.triangles = sphere.triangles;
    mesh.vertices.reserve(sphere.rays.size());
    for (const Vec ray : sphere.rays) {
        if constexpr (std::is_same_v<Output, Mesh>) mesh.vertices.push_back(formation.sample(ray, true));
        else mesh.vertices.push_back({formation.sample(ray, false).positionM});
    }
    fit(mesh, expression.axisM);
}

void measure(Mesh& mesh) {
    for (const auto& tri : mesh.triangles) {
        const Vec a = unpack(mesh.vertices[tri[0]].positionM);
        const Vec b = unpack(mesh.vertices[tri[1]].positionM);
        const Vec c = unpack(mesh.vertices[tri[2]].positionM);
        const Vec n = (b-a).cross(c-a);
        mesh.areaM2 += n.length()/2;
        mesh.volumeM3 += a.dot(n)/6;
        for (auto i : tri) {
            auto& normal = mesh.vertices[i].normal;
            normal = (unpack(normal)+n).pack();
        }
    }
    for (auto& vertex : mesh.vertices) vertex.normal = unpack(vertex.normal).unit().pack();
    mesh.sphericity = std::cbrt(36*pi*mesh.volumeM3*mesh.volumeM3) / mesh.areaM2;
    mesh.massKg = mesh.volumeM3 * mesh.expression.densityKgM3;
}

} // namespace

namespace detail {
Geometry sampleGeometry(const Expression& expression, int level, Fracture fracture) {
    Geometry result{};
    result.seed = expression.seed;
    sample(result, expression, level, fracture);
    return result;
}
} // namespace detail

Mesh specimen(const Site& site, const Controls& controls, int level) {
    Mesh mesh{};
    mesh.expression = express(site, controls);
    mesh.level = level;
    sample(mesh, mesh.expression, level);
    measure(mesh);
    return mesh;
}

} // namespace lithos
