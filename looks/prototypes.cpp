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

QString modelName(const std::string& lineage) {
    return "shape-" + QString::number(graph::keyed(0,lineage),16) + "-";
}

std::optional<Model> Prototypes::select(const life::Entity& entity) {
    // Retain stock trees on the original fixed-patch path.
    if (entity.form!=life::Form::Tuft) return std::nullopt;
    const auto spec = life::prototypeOf(entity);
    if (!spec) return std::nullopt;
    return add(*spec,spec->lineageId);
}
Model Prototypes::add(const life::Prototype& spec,const std::string& modelKey) {
    const auto key = std::pair{modelKey,spec.variant};
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size()>=64 || spec.variant>3) throw std::runtime_error("Surface prototype limit exceeded");
    const auto g = spec.generate(spec.lineageId,spec.variant);
    const auto name = modelName(modelKey);
    const auto symbol = name + QString::number(spec.variant);
    if (files.contains(symbol+".obj")) throw std::runtime_error("Ambiguous prototype name");
    const auto tag = symbol.toStdString();
    std::ostringstream mesh, palette;
    mesh.imbue(std::locale::classic());
    palette.imbue(std::locale::classic());
    mesh << std::fixed << std::setprecision(6) << "mtllib " << tag << ".mtl\n";
    for (const auto& v : g.vertices) mesh << "v " << v[0] << ' ' << v[1] << ' ' << v[2] << '\n';
    for (size_t i=0; i<g.colors.size(); ++i) {
        const auto& c = g.colors[i];
        const auto through = g.translucency.empty() ? spec.translucency : g.translucency.at(i);
        palette << "newmtl " << tag << i << "\nKd " << c[0] << ' ' << c[1] << ' ' << c[2]
                << "\ntranslucent " << through << '\n';
    }
    auto triangle=[&](size_t i) {
        const auto& face=g.triangles.at(i);
        mesh << "f " << face[0]+1 << ' ' << face[1]+1 << ' ' << face[2]+1 << '\n';
    };
    if (g.trunkRadiusM>0 && g.pieces.empty()) {
        // Group the many interleaved leaves and twigs by material. The
        // original ribbon assets retain their face order and file bytes.
        for (size_t m=0; m<g.colors.size(); ++m) {
            mesh << "usemtl " << tag << m << '\n';
            for (size_t i=0; i<g.triangles.size(); ++i)
                if (g.materials.at(i)==m) triangle(i);
        }
    } else for (size_t i=0; i<g.triangles.size(); ++i) {
        if (!i || g.materials.at(i) != g.materials.at(i-1))
            mesh << "usemtl " << tag << unsigned(g.materials.at(i)) << '\n';
        triangle(i);
    }
    // Ranges address the original face order, so never regroup hinted meshes.
    if (g.pieces.size()>65536) throw std::runtime_error("Too many surface mesh pieces");
    size_t end=0;
    for (const auto& piece : g.pieces) {
        if (!piece.count || piece.first<end || piece.first>=g.triangles.size() ||
            piece.count>g.triangles.size()-piece.first)
            throw std::runtime_error("Invalid surface mesh piece");
        end=size_t(piece.first)+piece.count;
        for (size_t i=piece.first; i<end; ++i)
            if (g.materials.at(i)!=g.materials.at(piece.first))
                throw std::runtime_error("Surface mesh piece crosses materials");
        mesh << "# ray-piece-v1 " << piece.first << ' ' << piece.count << '\n';
    }
    files[symbol+".obj"] = QString::fromStdString(mesh.str());
    files[symbol+".mtl"] = QString::fromStdString(palette.str());
    bindings += QString("(obj-mesh %1 \"%1.obj\")\n").arg(symbol);
    declarations.append(QJsonObject{{"model",name},{"variant",int(spec.variant)},{"heightM",g.heightM},
                                    {"trunkRadiusM",g.trunkRadiusM},{"flexible",spec.flexible}});
    Model model{name,int(spec.variant),g.heightM,g.radiusM};
    cache.emplace(key,model);
    return model;
}
}
