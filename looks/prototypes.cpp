#include "prototypes.h"
#include <sstream>
#include <iomanip>

namespace looks {
// Existing meshes stand in for the selected growth stage. Scale is relative
// to each mesh's measured top above its root in metres. The simulator keeps
// the actual plant properties separately from this approximation.
Model stock(life::Form form,double h,const std::string& lineage) {
    switch (form) {
    case life::Form::Tuft: {
        static const Model grass[] = {{"grass",0,.6656,.728},{"grass",1,.6680,.632},{"grass",2,.6517,.649}};
        return grass[graph::keyed(0,lineage)%3];
    }
    case life::Form::Compact: return h < 18 ? Model{"maple",0,14.1296,3.426} : Model{"maple",2,25.6006,6.619};
    case life::Form::Pole: return h < 16 ? Model{"subalpine-fir",0,10.2385,1.265} : Model{"subalpine-fir",2,23.0965,2.633};
    case life::Form::Branching: return h < 16 ? Model{"aspen",0,11.1530,1.260} : Model{"aspen",2,21.2829,3.290};
    }
    throw std::runtime_error("Unknown growth form");
}


std::optional<Model> Prototypes::select(const life::Entity& entity) {
    const auto spec = life::prototypeOf(entity);
    if (!spec) return std::nullopt;
    const auto key = std::pair{spec->lineageId,spec->variant};
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    const auto g = spec->generate(spec->lineageId,spec->variant);
    const auto name = "shape-" + QString::number(graph::keyed(0,spec->lineageId),16) + "-";
    const auto symbol = name + QString::number(spec->variant);
    if (files.contains(symbol+".obj")) throw std::runtime_error("Ambiguous prototype name");
    const auto tag = symbol.toStdString();
    std::ostringstream mesh, palette;
    mesh.imbue(std::locale::classic());
    palette.imbue(std::locale::classic());
    mesh << std::fixed << std::setprecision(6) << "mtllib " << tag << ".mtl\n";
    for (const auto& v : g.vertices) mesh << "v " << v[0] << ' ' << v[1] << ' ' << v[2] << '\n';
    for (size_t i=0; i<g.colors.size(); ++i) {
        const auto& c = g.colors[i];
        palette << "newmtl " << tag << i << "\nKd " << c[0] << ' ' << c[1] << ' ' << c[2]
                << "\ntranslucent " << spec->translucency << '\n';
    }
    for (size_t i=0; i<g.triangles.size(); ++i) {
        const auto& face = g.triangles[i];
        if (!i || g.materials.at(i) != g.materials.at(i-1))
            mesh << "usemtl " << tag << unsigned(g.materials.at(i)) << '\n';
        mesh << "f " << face[0]+1 << ' ' << face[1]+1 << ' ' << face[2]+1 << '\n';
    }
    files[symbol+".obj"] = QString::fromStdString(mesh.str());
    files[symbol+".mtl"] = QString::fromStdString(palette.str());
    bindings += QString("(obj-mesh %1 \"%1.obj\")\n").arg(symbol);
    declarations.append(QJsonObject{{"model",name},{"variant",int(spec->variant)},{"heightM",g.heightM},
                                    {"trunkRadiusM",g.trunkRadiusM},{"flexible",spec->flexible}});
    Model model{name,int(spec->variant),g.heightM,g.radiusM};
    cache.emplace(key,model);
    return model;
}
}
