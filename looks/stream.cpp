#include "stream.h"
#include "mineral_regions.h"
#include "ground.h"
#include "../system/physics.h"
#ifdef BODIES_HAS_PLACEMENT
#include "prototypes.h"
#include "../sample/region_population.h"
#include "../system/biosphere.h"
#include "../system/stars.h"
#endif
#include <QCryptographicHash>
#include <QFile>
#include "region_records.h"
#include <QJsonDocument>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace looks {
namespace {
QString hash(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex());
}

#ifdef BODIES_HAS_PLACEMENT
// The complete prototype set belongs to the world, independent of the
// camera or which region happens to enter the worker first.
struct Shapes {
    Prototypes resources;
    std::map<std::string,std::array<Model,4>> variants;

    explicit Shapes(const life::Pool& pool) {
        for (const auto& l : pool.lineages) {
            if (l.form != life::Form::Tuft) continue;
            for (int v=0; v<4; ++v) {
                life::Entity exemplar{"",l.id,{},l.form,l.stratum,0,0,0,v>=2 ? .80 : .34,bool(v&1)};
                variants[l.id][v] = resources.select(exemplar).value();
            }
        }
    }
    Model model(const life::Entity& e) const {
        if (const auto spec = life::prototypeOf(e))
            return variants.at(spec->lineageId).at(spec->variant);
        return stock(e.form,e.heightM,e.lineageId);
    }
};

struct Habitat {
    graph::Module module = stars::withBiosphere();
    std::unique_ptr<graph::Graph> world;
    graph::Entry* host = nullptr;
    std::string reality, revision;
    double seconds;
    life::Pool pool;

    explicit Habitat(const QJsonObject& input) : seconds(input["seconds"].toDouble()) {
        if (input["version"].toInt()!=1 || !input["seconds"].isDouble())
            throw std::runtime_error("Unknown surface resource");
        QByteArray lines;
        bool companions=false;
        for (const auto value : input["catalogue"].toArray()) {
            const auto row = value.toObject();
            companions |= row.contains("companion-candidates");
            lines += QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
        }
        auto source = graph::fromLines(module,lines.toStdString());
        reality = std::to_string(source.seed);
        revision = "1"; // generation revision, independent of catalogue ordering
        world = std::make_unique<graph::Graph>(module,source.seed,std::move(source.statements),source.kept);
        world->parts.insert("climate");
        world->parts.insert("biosphere");
        if (companions) world->parts.insert("companions");
        host = world->find(input["body"].toString().toStdString());
        if (!host || !world->there(*host) || host->kind != stars::Planet ||
            world->get(*host,"biosphere").text != "established" ||
            world->get(*host,"biosphere-key").text != input["key"].toString().toStdString())
            throw std::runtime_error("Unconfirmed surface host");
        pool = life::Pool::generate(host->id,"1",host->seed);
    }
};

double scalar(const QJsonValue& value) {
    if (!value.isDouble() || !std::isfinite(value.toDouble())) throw std::runtime_error("Invalid surface sample");
    return value.toDouble();
}

QJsonObject resolve(Habitat& h, const Shapes& shapes, const QJsonObject& request) {
    const auto home = request["home"].toArray();
    if (home.size()!=3) throw std::runtime_error("Expected face and two region indices");
    land::Region region{home[0].toInt(-1), home[1].toInt(-1), home[2].toInt(-1),scalar(request["radiusM"]),{}};
    const auto cells = request["cells"].toArray();
    if (cells.size()!=64) throw std::runtime_error("Expected 64 surface samples");
    auto measurement = [](const QJsonArray& c) -> land::RegionCell {
        if (c.size()!=7) throw std::runtime_error("Expected direction, heights, grade and wet share");
        return {{scalar(c[0]),scalar(c[1]),scalar(c[2])},scalar(c[3]),scalar(c[4]),scalar(c[5]),scalar(c[6])};
    };
    for (int i=0;i<64;++i) region.cells[i] = measurement(cells[i].toArray());
    if (request.contains("halo")) {
        const auto halo = request["halo"].toArray();
        if (halo.size()!=36) throw std::runtime_error("Expected 36 neighbouring surface samples");
        auto& border = region.halo.emplace();
        for (int i=0;i<36;++i) border[i] = measurement(halo[i].toArray());
    }
    const auto page = land::resolveRegion(*h.world,*h.host,region,h.reality,h.revision,h.seconds,request["woodyOnly"].toBool());
    QByteArray grid;
    auto encode = [](double v){ return char(std::lround(255*std::clamp(v,0.,1.))); };
    for (int i=0;i<64;++i) {
        grid.append(encode(page.fines[i]));
        grid.append(encode(page.mat[i]));
    }
    RegionRecords records;
    const bool facts=request["facts"].toBool();
    std::unordered_map<std::string_view,quint8> labels;
    std::unordered_map<std::string_view,quint16> roots;
    if (facts) {
        records.beginFacts("land.population/1",{"heightM"});
        for (const auto& l : h.pool.lineages)
            labels.emplace(l.id,records.label({{"lineageId",QString::fromStdString(l.id)},
                                               {"form",life::nameOf(l.form)},{"stratum",life::nameOf(l.stratum)}}));
    }
    int limited = 0;
    for (const auto& e : page.entities) {
        const auto model = shapes.model(e);
        const double scale = std::clamp(e.heightM/model.height,.01,std::min(2.,52./model.height));
        limited += scale != e.heightM/model.height;
        const auto row=records.append(e.id,model.name,model.variant,e.eastM,-e.northM,scale,e.turnDeg,!e.parentId.empty());
        if (!facts) continue;
        const auto label=labels.at(e.lineageId);
        if (e.parentId.empty()) {
            roots.emplace(e.id,row);
            records.describe(label,{e.heightM});
        } else if (const auto it=roots.find(e.parentId); it!=roots.end()) {
            records.describe(label,{e.heightM},it->second);
        } else if (page.externalParents.contains(e.parentId)) {
            records.describe(label,{e.heightM},RegionRecords::externalParent,e.parentId);
        } else throw std::runtime_error("Missing surface parent");
    }
    return records.reply(home,grid,limited);
}
#endif

template<class Resources>
void publish(const QJsonObject& input,const Resources& resources,const QString& support,
             Scene& scene,QJsonObject& files,QJsonObject& report) {
    const auto data=QJsonDocument(input).toJson(QJsonDocument::Compact);
    const auto id="surface-1-"+hash(data+QJsonDocument(resources.files).toJson(QJsonDocument::Compact));
    QJsonObject scatter{{"id",id},{"version",1},{"instances",QJsonArray{}},{"smallPolicy","layered"},
                        {"prototypes",resources.declarations},{"stream","surface.json"}};
    const QString location = support.isEmpty() ? "(landforms plates)" : "(planet (seed 1)";
    if (scene.text.count(location)!=1) throw std::runtime_error("Unsupported stream surface");
    if (!support.isEmpty()) scatter["support"]=support;
    for (auto f=resources.files.begin(); f!=resources.files.end(); ++f) files.insert(f.key(),f.value());
    files["surface.json"]=QString::fromUtf8(data);
    files["surface.scatter.json"]=QString::fromUtf8(QJsonDocument(scatter).toJson(QJsonDocument::Compact));
    scene.text.prepend(resources.bindings);
    scene.text.replace(location,location+" (scatter \"surface.scatter.json\")");
    QJsonObject summary{{"id",id},{"host",input["body"]},{"seconds",input["seconds"]},
                        {"prototypeCount",resources.declarations.size()},{"regionWidth",128}};
    if (!support.isEmpty()) summary["support"]=support;
    else summary["pool"]=input["pool"];
    report["surfaceStream"]=summary;
}

template<class Resolve>
int serve(Resolve compute) {
    std::string line;
    while (std::getline(std::cin,line)) {
        QJsonObject result;
        try {
            if (line.size()>65536) throw std::runtime_error("Oversize surface request");
            result=compute(QJsonDocument::fromJson(QByteArray::fromStdString(line)).object());
        } catch (const std::exception& e) {
            result={{"error",QString::fromUtf8(e.what())}};
        }
        const auto bytes=QJsonDocument(result).toJson(QJsonDocument::Compact);
        std::cout.write(bytes.constData(),bytes.size()) << '\n' << std::flush;
    }
    return 0;
}
} // namespace

void attachStream(const QJsonArray& catalogue,const QJsonObject& body,double seconds,bool solid,
                  Scene& scene,QJsonObject& files,QJsonObject& report) {
    const bool frozen=scene.ground=="continuous sea" && groundOf(body)==Ground::Frozen &&
        seaFraction(body)==1. && body["sea-of"].toObject()["value"]=="water" && scene.text.contains("(ice ");
    const bool dry=scene.terrain["radiusExplicit"].toBool() && scene.terrain["model"]=="dry-v1" && seaFraction(body)==0.;
    const bool mineral=solid && (frozen || dry) && scene.text.contains("(bare ");
    if (!scene.populationSeaPercent && !mineral) return;
    QJsonArray rows;
    for (const auto value : catalogue) {
        auto row=value.toObject();
        row.remove("neighborhood");
        rows.append(row);
    }
    QJsonObject input{{"version",1},{"catalogue",rows},{"body",body["id"]},{"seconds",seconds}};
    if (mineral) {
        input["frozen"]=frozen;
        input["physicalRadiusM"]=body["radius"].toObject()["value"].toDouble()*stars::physics::earthRadius;
        input["terrainRevision"]=frozen ? "frozen-sea-1" : scene.terrain["id"].toString();
        input["albedo"]=frozen ? QJsonArray{iceReflectance[0],iceReflectance[1],iceReflectance[2]}
                              : body["ground-color"].toObject()["value"].toArray();
        publish(input,MineralRegions(input),frozen ? "frozen-sea" : "ground",scene,files,report);
        return;
    }
#ifdef BODIES_HAS_PLACEMENT
    input["key"]=body["biosphere-key"].toObject()["value"];
    Habitat h(input);
    input["pool"]=QString::fromStdString(h.pool.id);
    publish(input,Shapes(h.pool).resources,{},scene,files,report);
#endif
}

int surfaceWorker(const QString& resource) {
    QFile file(resource);
    if (!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) return 2;
    try {
        const auto input=QJsonDocument::fromJson(file.readAll()).object();
        if (input["version"].toInt()!=1) return 2;
        if (input.contains("frozen")) {
            MineralRegions minerals(input);
            return serve([&](const auto& request){return minerals.resolve(request);});
        }
#ifdef BODIES_HAS_PLACEMENT
        Habitat habitat(input);
        const Shapes shapes(habitat.pool);
        return serve([&](const auto& request){return resolve(habitat,shapes,request);});
#else
        return 2;
#endif
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 2;
    }
}
}
