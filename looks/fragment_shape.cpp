#include "fragment_shape.h"
#include <lithos/lithos.h>
#include <substrate/placement.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace looks {

std::optional<FragmentReference> fragmentReference(const substrate::SurfaceEstimate& site) {
    if (site.material.status != graph::Status::Available || site.phase.status != graph::Status::Available ||
        !site.material.value.is() || !site.phase.value.is() || site.phase.value.text != "solid") return {};
    const auto& material = site.material.value.text;
    if (material != "mineral" && material != "ice" && material != "water") return {};
    return FragmentReference{site.bodySeed, material == "water"};
}

const char* FragmentReference::assumptions() const {
    return frozenWater
        ? "Fresh, intact freezing shapes on solid water. Jointing is illustrative. Wear and local coatings are unresolved."
        : "Fresh, intact jointed shapes. Chemistry, formation history, wear and local coatings are unresolved.";
}

namespace {
lithos::Geometry freshShape(const FragmentReference& reference, const std::string& tag, double majorM) {
    const auto key = graph::keyed(graph::keyed(reference.bodySeed, "fragment-shape/2"), tag);
    lithos::Controls p;
    p.seed = std::uint32_t(key);
    p.sizeMm = majorM*1000;
    p.joints = 12. + 88.*double(graph::mixed(key)>>11)*0x1p-53;
    constexpr auto fracture = lithos::Fracture::BrokenFaces;
    if (!reference.frozenWater)
        return lithos::freshFracture(p.seed,majorM,p.joints,reference.level,fracture);
    // Only the complete frozen-water interface supports freezing relief.
    p.exposure = p.bedding = p.pores = 0;
    const lithos::Site site{"Water ice","Freezing",0,0,0,0,0,0,0,false};
    return lithos::geometry(site,p,reference.level,fracture);
}
} // namespace

FragmentResource fragmentResource(const FragmentReference& reference, const std::string& tag,
                                  const std::array<double,3>& axesM, double burialM,
                                  double radiusLimitM, const std::array<double,3>& albedo) {
    const auto [major,minor,thickness] = axesM;
    if (tag.empty() || tag.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")
                          != std::string::npos ||
        !(major >= minor && minor >= thickness && thickness > burialM && burialM >= 0 &&
          radiusLimitM > 0 && std::isfinite(radiusLimitM)) ||
        !std::all_of(albedo.begin(),albedo.end(),[](double c) { return c >= 0 && c <= 1; }))
        throw std::invalid_argument("Invalid fragment prototype");
    const auto mesh = freshShape(reference,tag,major);
    const auto [width,height,depth] = mesh.sizeM;
    const double sx = major/width, sy = thickness/height, sz = minor/depth;
    double radius = 0;
    for (const auto& v : mesh.vertices)
        radius = std::max(radius,std::hypot(sx*v.positionM[0],sz*v.positionM[2]));
    // Fitting X and Z alone can push a fractured corner beyond the reserved
    // circle. Shrink both together, allowing for float positions and scale.
    // This changes the visible silhouette only. Placement owns area shares.
    const double inset = std::min(1.,radiusLimitM*(1.-4*std::numeric_limits<float>::epsilon())/radius);

    std::ostringstream obj, mtl;
    obj.imbue(std::locale::classic());
    mtl.imbue(std::locale::classic());
    obj << std::setprecision(std::numeric_limits<float>::max_digits10) << "mtllib " << tag << ".mtl\n";
    double exportedRadius = 0;
    for (const auto& v : mesh.vertices) {
        const auto [x,y,z] = v.positionM;
        const float east = float(sx*x*inset), south = float(sz*z*inset);
        exportedRadius = std::max(exportedRadius,std::hypot(double(east),double(south)));
        obj << "v " << east << ' ' << float(sy*y-burialM) << ' ' << south << '\n';
    }
    // Ray computes crease normals after the nonuniform fit. V1 vertex
    // colors include baked shading, so keep the supplied linear albedo.
    obj << "usemtl " << tag << '\n';
    for (const auto& [a,b,c] : mesh.triangles)
        obj << "f " << a+1 << ' ' << b+1 << ' ' << c+1 << '\n';
    mtl << std::setprecision(std::numeric_limits<float>::max_digits10)
        << "newmtl " << tag << "\nKd " << albedo[0] << ' ' << albedo[1] << ' ' << albedo[2] << '\n';
    return {obj.str(),mtl.str(),exportedRadius,thickness-burialM,mesh.seed};
}
} // namespace looks
