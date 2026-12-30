#include "fragment_shape.h"
#include <lithos/lithos.h>
#include <substrate/placement.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {
using namespace looks;
using Triple = std::array<double,3>;
constexpr Triple albedo{.3,.28,.17};

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F> void reject(F build) {
    try {
        build();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Accepted invalid fragment prototype");
}

double verify(const FragmentResource& resource, const std::string& tag,
            const Triple& axes, double burial, double limit) {
    std::istringstream obj(resource.obj), mtl(resource.mtl);
    std::string word, name;
    Triple kd;
    check((mtl >> word >> name) && word=="newmtl" && name==tag &&
          (mtl >> word >> kd[0] >> kd[1] >> kd[2]) && word=="Kd" && kd==albedo && !(mtl >> word),
          "Expected a single linear diffuse material");
    check((obj >> word >> name) && word=="mtllib" && name==tag+".mtl", "Missing material library");

    std::vector<Triple> vertices;
    double lo=1, hi=-1, radius=0;
    while ((obj >> word) && word=="v") {
        float x,y,z;
        check(bool(obj >> x >> y >> z), "Bad OBJ vertex");
        vertices.push_back({x,y,z});
        lo=std::min(lo,double(y));
        hi=std::max(hi,double(y));
        radius=std::max(radius,std::hypot(double(x),double(z)));
    }
    check(vertices.size()==162 && word=="usemtl" && (obj >> name) && name==tag, "Expected level 2 vertices");
    check(std::abs(lo+burial)<1e-7 && std::abs(hi-resource.heightM)<1e-7 &&
          std::abs(hi-lo-axes[2])<1e-7, "Exposed height or burial changed");
    check(radius<=limit && radius==resource.radiusM, "Exceeded placement disk");
    // The stream rounds the uniform scale to float. Check the smallest
    // and largest blocks and the 12 cm chip against their physical disk.
    for (double scale : {std::sqrt(.30),std::sqrt(1.70),.1})
        check(radius*float(scale)<=limit*scale, "Float scale exceeded placement disk");
    // Project a vertical line through the placement anchor. Global
    // extrema alone would also pass a shape balanced on a remote spur.
    bool above=false, below=false;
    std::set<std::pair<int,int>> edges;
    while (obj >> word) {
        int f[3];
        check(word=="f" && (obj >> f[0] >> f[1] >> f[2]), "Bad OBJ triangle");
        for (int i=0;i<3;++i)
            check(f[i]>0 && f[i]<=int(vertices.size()) && f[i]!=f[(i+1)%3] &&
                  edges.emplace(f[i],f[(i+1)%3]).second, "Repeated or invalid directed edge");
        const auto& a=vertices[f[0]-1];
        const auto& b=vertices[f[1]-1];
        const auto& c=vertices[f[2]-1];
        auto cross=[](const Triple& p,const Triple& q) { return p[0]*q[2]-p[2]*q[0]; };
        const double area=cross(a,b)+cross(b,c)+cross(c,a);
        if (std::abs(area)<1e-12) continue;
        const double u=cross(b,c)/area, v=cross(c,a)/area, w=cross(a,b)/area;
        if (std::min({u,v,w})<0) continue;
        const double y=u*a[1]+v*b[1]+w*c[1];
        below |= y<0;
        above |= y>0;
    }
    check(above && below, "Placement anchor lost contact with the fragment");
    check(edges.size()==320*3, "Expected level 2 triangles");
    for (const auto& [a,b] : edges) check(edges.count({b,a}), "Open seam");

    // Compare the upper quarter of the exposed shape with its full
    // footprint. A different scale or aspect alone cancels in this ratio.
    auto span=[&](int axis, double threshold) {
        double left=limit, right=-limit;
        for (const auto& p : vertices) if (p[1]>=threshold) {
            left=std::min(left,p[axis]);
            right=std::max(right,p[axis]);
        }
        return right-left;
    };
    return span(0,.75*hi)*span(2,.75*hi)/(span(0,lo)*span(2,lo));
}

void test() {
    const graph::Point point{"host"};
    substrate::SurfaceEstimate sample{point,"host",123,"mineral","solid",.1,0.};
    const auto dry = fragmentReference(sample);
    sample.material="ice";
    const auto icy = fragmentReference(sample);
    sample.material="water";
    const auto frozen = fragmentReference(sample);
    check(dry && icy && frozen && !dry->frozenWater && !icy->frozenWater && frozen->frozenWater,
          "Only a solid water interface can assume freezing shapes");
    sample.phase="liquid";
    check(!fragmentReference(sample), "Liquid surface");
    sample.phase=graph::Observation::absent(graph::Status::Unknown,"unresolved");
    check(!fragmentReference(sample), "Unresolved phase");
    sample.phase="solid";
    sample.material="methane";
    check(!fragmentReference(sample), "Unsupported constituent");
    sample.material=graph::Observation::absent(graph::Status::Inapplicable,"no ground");
    check(!fragmentReference(sample), "Missing material");

    std::set<std::uint32_t> seeds;
    double narrow=1., broad=0.;
    for (int a=0;a<3;++a) for (int d=0;d<4;++d) for (int v=0;v<2;++v) {
        const double aspect=.6+.4*(a+.5)/3, major=1.2/std::sqrt(aspect), minor=major*aspect;
        const Triple axes{major,minor,minor*(.4+.1*d)};
        const double burial=.25*axes[2], limit=.6/std::sqrt(.6+.4*(a+1)/3);
        const auto suffix=std::to_string(a)+"-"+std::to_string(d)+"-"+std::to_string(v);
        for (const auto* reference : {&*dry,&*icy,&*frozen}) {
            const auto tag=(reference==&*dry ? "mineral-" : "ice-")+suffix;
            const auto resource=fragmentResource(*reference,tag,axes,burial,limit,albedo);
            const double top=verify(resource,tag,axes,burial,limit);
            if (reference==&*dry && v==0) {
                narrow=std::min(narrow,top);
                broad=std::max(broad,top);
            }
            seeds.insert(resource.seed);
        }
    }
    check(narrow<.32 && broad-narrow>.20, "Lost distinct narrow and broad tops in the 12 mixed slots");
    // Both icy controls use the same tag and body seed, to isolate freezing.
    check(seeds.size()==48, "Repeated formation seed");
    const Triple axes{1.4,1.,.6};
    const std::string tag="ice-0-1-0";
    const auto build=[&](FragmentReference ref, Triple color=albedo) {
        return fragmentResource(ref,tag,axes,.15,.65,color);
    };
    const auto neutral=build(*icy);
    check(neutral.obj==build(*dry).obj && neutral.obj!=build(*frozen).obj,
          "Unresolved ice acquired material effects or solid water lost them");
    check(neutral.obj!=build({124,false}).obj, "No change with body seed");
    const auto black=build(*icy,{0,0,0});
    check(neutral.obj==black.obj && neutral.mtl!=black.mtl, "Albedo cannot change geometry");
    check(neutral.obj==build(*icy).obj && neutral.mtl==build(*icy).mtl, "Replay changed");
    reject([&] { build(*icy,{1.,1.,1.1}); });
    reject([&] { fragmentResource(*dry,tag,axes,.6,.65,albedo); });
    reject([&] { fragmentResource(*dry,tag,axes,.15,0.,albedo); });

    // The old neutral control suppressed every material-dependent term.
    // Confirm the geometry-only path retains exactly those positions.
    lithos::Controls p;
    p.seed=neutral.seed;
    p.exposure=p.bedding=p.pores=0;
    p.sizeMm=1400;
    const lithos::Site control{"Basalt","Gas expansion",0,0,0,0,0,0,0,false};
    for (double joints : {0.,74.,100.}) {
        p.joints=joints;
        const auto a=lithos::specimen(control,p,2);
        const auto b=lithos::freshFracture(p.seed,1.4,joints,2);
        check(a.triangles==b.triangles && a.sizeM==b.sizeM && a.vertices.size()==b.vertices.size(),
              "Changed fresh geometry");
        for (std::size_t i=0;i<a.vertices.size();++i)
            check(a.vertices[i].positionM==b.vertices[i].positionM, "Changed fracture vertex");
    }
    reject([] { lithos::freshFracture(1,0.,50.,2); });
    reject([] { lithos::freshFracture(1,1.,101.,2); });
    reject([] { lithos::freshFracture(1,1.,50.,7); });
}
} // namespace

int main() {
    try {
        test();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
