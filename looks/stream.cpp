#include "stream.h"
#include "fragments.h"
#include "mineral_regions.h"
#include "ground.h"
#include <substrate/shore.h>
#include <substrate/placement.h>
#include "../system/physics.h"
#ifdef BODIES_HAS_PLACEMENT
#include "prototypes.h"
#include <life/surface.h>
#include "delivery.h"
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
// Serialize the mesh library once when publishing the scene. Workers
// verify the pool-bound table against Life before accepting requests.
Prototypes shapesFor(const life::Pool& pool,QJsonObject& input,bool pieces) {
    Prototypes resources;
    QJsonArray palette;
    const bool habitat = qgetenv("SPLATIVERSE_SURFACE_PROFILE")=="habitat-v1";
    const int revision = habitat ? life::surface::habitatMorphologyRevision : life::surface::morphologyRevision;
    const auto mode = pieces ? life::surface::Pieces::Include : life::surface::Pieces::Omit;
    for (const auto& l : pool.lineages)
        for (const auto& spec : life::surface::palette(l,revision,mode)) {
            const auto model=resources.add(spec,spec.modelKey());
            palette.append(QJsonArray{QString::fromStdString(l.id),model.variant,model.name,model.height});
        }
    input["pool"]=QString::fromStdString(pool.id);
    input["morphologyRevision"]=revision;
    input["placementRevision"]=habitat
        ? life::habitatPlacementRevision : life::placementRevision;
    input["palette"]=palette;
    return resources;
}

struct Shapes {
    std::map<std::string,std::array<Model,4>> variants;
    std::map<std::string,double> legacyBaseRatio;
    bool legacy;
    int placementRevision, morphologyRevision;
    Shapes(const life::Pool& pool,const QJsonObject& input)
        : legacy(!input.contains("palette") && !input.contains("morphologyRevision")),
          placementRevision(input.contains("placementRevision") ? input["placementRevision"].toInt() : 2),
          morphologyRevision(legacy ? life::morphologyRevision : input["morphologyRevision"].toInt()) {
        if (placementRevision!=2 && placementRevision!=life::placementRevision &&
            placementRevision!=life::habitatPlacementRevision)
            throw std::runtime_error("Unrecognized surface placement revision");
        if (input["pool"].toString()!=QString::fromStdString(pool.id))
            throw std::runtime_error("Surface resource belongs to a different species pool");
        if (morphologyRevision!=life::morphologyRevision && morphologyRevision!=life::surface::morphologyRevision &&
            morphologyRevision!=life::surface::habitatMorphologyRevision)
            throw std::runtime_error("Unrecognized surface morphology");
        const auto palette=input["palette"].toArray();
        int i=0;
        for (const auto& l : pool.lineages) {
            if (legacy && l.form!=life::Form::Tuft) continue;
            for (const auto& spec : life::surface::palette(l,morphologyRevision)) {
                const auto key=spec.modelKey();
                const auto name=modelName(key);
                const auto v=spec.variant;
                // First-generation streams used these measured tuft tops
                // and stock woody models. No geometry is needed to replay.
                double height=(v&2) ? .80f : .34f;
                if (!legacy) {
                    const auto row=palette.at(i++).toArray();
                    height=row.at(3).toDouble();
                    if (row.size()!=4 || row.at(0).toString()!=QString::fromStdString(l.id) ||
                        row.at(1).toInt(-1)!=int(v) || row.at(2).toString()!=name || !(height>0 && height<=54))
                        throw std::runtime_error("Invalid surface palette entry");
                    // The scale denominator must match the mesh bound to
                    // this variant. Discard the geometry after this check.
                    const auto geometry=spec.generate(l.id,v);
                    if (std::abs(height-geometry.heightM)>1e-6)
                        throw std::runtime_error("Surface palette height differs from its prototype");
                    // Only archived mixed resources measured the mesh for clearance.
                    if (input.contains("plateFragments") && !input.contains("basalContactRevision") &&
                        geometry.trunkRadiusM>0) {
                        auto& radius=legacyBaseRatio[l.id];
                        for (const auto& vertex : geometry.vertices) if (vertex[1]<=0)
                            radius=std::max(radius,std::hypot(vertex[0],vertex[2])/height);
                    }
                }
                variants[key].at(v)={name,int(v),height,0.,QString::fromStdString(std::string(spec.detail))};
            }
        }
        if (i!=palette.size() || i>64) throw std::runtime_error("Invalid surface palette size");
    }
    Model model(const life::Entity& e) const {
        if (!legacy || e.form==life::Form::Tuft)
            if (const auto spec=life::surface::select(e,morphologyRevision))
                return variants.at(spec->modelKey()).at(spec->variant);
        return stock(e.form,e.heightM,e.lineageId);
    }
};

struct Habitat {
    graph::Module module = stars::withBiosphere();
    std::unique_ptr<graph::Graph> world;
    graph::Entry* host = nullptr;
    bool ownerHalo, rootContact, basalContact;
    std::string reality, revision;
    double seconds;
    life::Pool pool;
    std::unique_ptr<MineralRegions> minerals;

    explicit Habitat(const QJsonObject& input)
        : ownerHalo(input.contains("vertexHalo")), rootContact(input.contains("rootContactRevision")),
          basalContact(input.contains("basalContactRevision")), seconds(input["seconds"].toDouble()) {
        if (basalContact && (!input.contains("plateFragments") ||
                             input["basalContactRevision"]!=life::basalContactRevision))
            throw std::runtime_error("Unrecognized basal contact revision");
        if (input["version"].toInt()!=1 || !input["seconds"].isDouble())
            throw std::runtime_error("Unknown surface resource");
        if (rootContact && input["rootContactRevision"]!=life::rootContactRevision)
            throw std::runtime_error("Unrecognized root contact revision");
        if (ownerHalo && input["vertexHalo"]!=1)
            throw std::runtime_error("Unrecognized vertex halo revision");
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
        if (input.contains("plateFragments")) minerals = std::make_unique<MineralRegions>(input);
    }
};

double scalar(const QJsonValue& value) {
    if (!value.isDouble() || !std::isfinite(value.toDouble())) throw std::runtime_error("Invalid surface sample");
    return value.toDouble();
}

land::RegionTrace traceRequest(const QJsonObject& request) {
    const auto q=request["explain"].toObject();
    if (!request["facts"].toBool() || !q.contains("limit"))
        throw std::runtime_error("Expected facts and a bounded explanation");
    land::RegionTrace trace{scalar(q["x"]),scalar(q["z"]),scalar(q["radius"]),q["limit"].toInt(-1)};
    if (q.contains("clip")) {
        const auto rect=q["clip"].toArray();
        if (rect.size()!=4) throw std::runtime_error("Expected four clip coordinates");
        for (int i=0;i<4;++i) trace.clip[i]=scalar(rect[i]);
    }
    return trace;
}

QJsonObject explainPopulation(const land::RegionTrace& trace, const life::Population& census,
                              const Habitat& habitat, const Shapes& shapes) {
    QJsonArray decisions;
    for (const auto& d : trace.decisions) {
        const auto* entity=census.find(d.id);
        if (bool(entity)!=(d.outcome=="established"))
            throw std::runtime_error("Placement decision disagrees with registered population");
        QJsonObject row{{"id",QString::fromStdString(d.id)},{"cell",d.cell},
                        {"lineageId",QString::fromStdString(d.lineage)},{"rooting",d.rooting},
                        {"nominalXZ",QJsonArray{d.x,d.z}},{"outcome",QString::fromStdString(d.outcome)}};
        if (!d.parent.empty()) row["parentId"]=QString::fromStdString(d.parent);
        if (d.fraction) row["coverFraction"]=*d.fraction;
        if (d.ceilingM) row["growthCeilingM"]=*d.ceilingM;
        if (d.fine) {
            const auto test=life::tuftDecision(*d.fine,d.id);
            row["soil"]=QJsonObject{{"fineFraction",*d.fine},{"draw",test.draw},
                                    {"probability",test.probability},{"passed",test.passes()}};
        }
        if (entity) {
            row["heightM"]=entity->heightM;
            row["form"]=life::nameOf(entity->form);
            row["stratum"]=life::nameOf(entity->stratum);
            if (auto f=life::surface::floweringDecision(*entity,shapes.morphologyRevision))
                row["floweringHabit"]=QJsonObject{{"draw",int(f->draw)},{"threshold",int(f->threshold)},
                                                  {"bins",int(f->bins)},{"passed",f->passes()}};
        }
        decisions.append(row);
    }
    return {{"version",1},{"provider","life.population"},{"pool",QString::fromStdString(census.poolId)},
            {"body",QString::fromStdString(habitat.host->id)},{"seconds",habitat.seconds},
            {"reality",QString::fromStdString(habitat.reality)},{"revision",QString::fromStdString(habitat.revision)},
            {"placementRevision",shapes.placementRevision},{"morphologyRevision",shapes.morphologyRevision},
            {"tuftEstablishmentRevision",life::tuftEstablishmentRevision},
            {"considered",trace.considered},{"decisions",decisions},
            {"status",trace.considered>trace.limit ? "truncated" : "complete"}};
}

QJsonObject resolve(Habitat& h, const Shapes& shapes, const QJsonObject& request) {
    const auto home = request["home"].toArray();
    if (home.size()!=3) throw std::runtime_error("Expected face and two region indices");
    land::Region region{home[0].toInt(-1), home[1].toInt(-1), home[2].toInt(-1),scalar(request["radiusM"]),{}};
    region.rootContact = h.rootContact;
    region.inspectCanopy = request["inspectCanopy"].toBool();
    region.placementRevision = shapes.placementRevision;
    region.ownerHalo = h.ownerHalo;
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
    if (request.contains("surveyLevel")) {
        region.surveyLevel=request["surveyLevel"].toInt(-1);
        if (region.surveyLevel < 1 || request["facts"].toBool())
            throw std::runtime_error("A canopy survey provides estimates only");
    }
    const bool woodyOnly=request["woodyOnly"].toBool();
    std::optional<land::RegionTrace> trace;
    if (request.contains("explain")) trace=traceRequest(request);
    const auto page = land::resolveRegion(*h.world,*h.host,region,h.reality,h.revision,h.seconds,
                                          woodyOnly,trace ? &*trace : nullptr);
    if (!woodyOnly && (!page.population || page.population->poolId!=h.pool.id))
        throw std::runtime_error("Missing or mismatched regional population");
    // An inspector can stop at the registered census. It needs neither
    // fragment placement nor the records and materials used for drawing.
    if (trace && request["explain"].toObject()["only"].toBool())
        return {{"home",home},{"explanation",explainPopulation(*trace,*page.population,h,shapes)}};
    const auto& members=page.entities();
    QByteArray grid;
    auto encode = [](double v){ return char(std::lround(255*std::clamp(v,0.,1.))); };
    for (int i=0;i<64;++i) {
        grid.append(encode(page.fines[i]));
        grid.append(encode(page.mat[i]));
    }
    RegionRecords records;
    const bool facts=request["facts"].toBool();
    std::unordered_map<std::string_view,quint8> labels;
    std::map<QString,quint8> detailLabels;
    std::unordered_map<std::string_view,quint16> roots;
    if (facts) {
        records.beginFacts("land.population/1",{"heightM"});
        for (const auto& l : h.pool.lineages)
            labels.emplace(l.id,records.label({{"lineageId",QString::fromStdString(l.id)},
                                               {"form",life::nameOf(l.form)},{"stratum",life::nameOf(l.stratum)}}));
    }
    if (h.minerals && !region.surveyLevel && !woodyOnly) {
        // Reserve the contacts of all established stems before limiting
        // delivery. A hidden shoot should still exclude a stone.
        GroundOccupancy occupied;
        occupied.fines=page.fines;
        occupied.mat=page.mat;
        for (const auto& e : members) {
            const double x=e.eastM, z=-e.northM;
            double radius;
            if (h.basalContact) radius=life::basalRadiusM(e.form,e.heightM);
            else {
                const auto found=shapes.legacyBaseRatio.find(e.lineageId);
                radius=found==shapes.legacyBaseRatio.end() ? .04 : found->second*e.heightM;
            }
            for (int j=std::max(0,int((z-radius)/16));j<=std::min(7,int((z+radius)/16));++j)
                for (int i=std::max(0,int((x-radius)/16));i<=std::min(7,int((x+radius)/16));++i)
                    occupied.roots[8*j+i].push_back({x,z,radius});
        }
        h.minerals->append(request,records,grid,&occupied);
    }
    int limited = 0;
    const auto omitted=deliver(members,records.size(),[&](const life::Entity& e) {
        const auto model = shapes.model(e);
        const double scale = std::clamp(e.heightM/model.height,.01,std::min(2.,52./model.height));
        limited += scale != e.heightM/model.height;
        const auto row=records.append(e.id,model.name,model.variant,e.eastM,-e.northM,scale,e.turnDeg,!e.parentId.empty());
        if (!facts) return;
        auto label=labels.at(e.lineageId);
        if (!model.detail.isEmpty()) {
            auto [it,added]=detailLabels.try_emplace(model.name);
            if (added) it->second=records.label({{"lineageId",QString::fromStdString(e.lineageId)},
                {"form",life::nameOf(e.form)},{"stratum",life::nameOf(e.stratum)},{"morphology",model.detail}});
            label=it->second;
        }
        if (e.parentId.empty()) {
            roots.emplace(e.id,row);
            records.describe(label,{e.heightM});
        } else if (const auto it=roots.find(e.parentId); it!=roots.end()) {
            records.describe(label,{e.heightM},it->second);
        } else if (page.population && page.population->externalParents.contains(e.parentId)) {
            records.describe(label,{e.heightM},RegionRecords::externalParent,e.parentId);
        } else throw std::runtime_error("Missing surface parent");
    });
    auto reply=records.reply(home,grid,limited);
    if (region.inspectCanopy) {
        QJsonArray cells;
        for (const auto& cell : page.canopyCells) {
            if (!cell) { cells.append(QJsonValue::Null); continue; }
            const auto& d = cell->demand;
            cells.append(QJsonObject{{"cover",d.cover},{"expected",d.expected},{"limit",d.limit},
                                     {"admitted",d.admitted},{"established",cell->established}});
        }
        reply["canopyCells"]=cells;
    }
    if (facts && page.population) {
        auto metadata=reply["facts"].toObject();
        metadata["population"]=QJsonObject{
            {"provider","life.population"},{"count",qint64(members.size())},
            {"externalParents",qint64(page.population->externalParents.size())},
            {"pool",QString::fromStdString(page.population->poolId)}};
        reply["facts"]=metadata;
    }
    if (trace) reply["explanation"]=explainPopulation(*trace,*page.population,h,shapes);
    if (region.surveyLevel) reply["surveyLevel"]=region.surveyLevel;
    if (omitted) reply["omitted"]=qint64(omitted);
    return reply;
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
    if (input.contains("referenceRadiusM")) summary["referenceRadiusM"]=input["referenceRadiusM"];
    if (input.contains("dryGrade")) summary["dryGrade"]=input["dryGrade"];
    if (input.contains("chipSupplyRevision")) summary["chipSupplyRevision"]=input["chipSupplyRevision"];
    if (input.contains("chipSizeRevision")) summary["chipSizeRevision"]=input["chipSizeRevision"];
    if (input.contains("blockProfile")) summary["blockProfile"]=input["blockProfile"];
    if (input.contains("reliefStencil")) summary["reliefStencil"]=input["reliefStencil"];
    if (!support.isEmpty()) summary["support"]=support;
    else {
        summary["pool"]=input["pool"];
        summary["morphologyRevision"]=input["morphologyRevision"];
        summary["placementRevision"]=input["placementRevision"];
        summary["rootContactRevision"]=input["rootContactRevision"];
        if (input.contains("basalContactRevision")) summary["basalContactRevision"]=input["basalContactRevision"];
        summary["vertexHalo"]=input["vertexHalo"];
    }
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

void attachStream(const QJsonArray& catalogue,const QJsonObject& body,double seconds,bool solid,[[maybe_unused]] bool pieces,
                  Scene& scene,QJsonObject& files,QJsonObject& report) {
    const bool frozen=frozenSurface(scene,body) &&
        body["sea-of"].toObject()["value"]=="water" && scene.text.contains("(ice ");
    const bool dry=scene.terrain.value("radiusExplicit").toBool() && scene.terrain.value("model")=="dry-v1" && seaFraction(body)==0.;
    const bool mineral=solid && (frozen || dry) && scene.text.contains("(bare ");
    const auto prop=[&](const char* key) { return body[key].toObject().value("value"); };
    const auto sea=seaFraction(body);
    const auto rockyShore=[&] {
        return sea && substrate::shoreHost(prop("class").toString().toStdString(),
            prop("rock").toDouble(-1),*sea,prop("sea-of").toString().toStdString(),
            prop("sea-phase").toString().toStdString()).status == graph::Status::Available;
    };
    const bool plate=solid && scene.text.contains("(landforms plates)") &&
        (scene.populationSeaPercent || (scene.text.contains("(bare ") && prop("biosphere")=="sterile")) &&
        rockyShore() && groundColor(body);
    if (!scene.populationSeaPercent && !mineral && !plate) return;
    QJsonArray rows;
    for (const auto value : catalogue) {
        auto row=value.toObject();
        row.remove("neighborhood");
        rows.append(row);
    }
    QJsonObject input{{"version",1},{"catalogue",rows},{"body",body["id"]},{"seconds",seconds}};
    if (mineral || plate) {
        input["chipSizeRevision"]=substrate::chipSizeRevision;
        if (plate) {
            input["plateFragments"]=1;
            if (qgetenv("SPLATIVERSE_SURFACE_PROFILE")=="habitat-v1")
                input["chipSupplyRevision"]=substrate::chipSupplyRevision;
        }
        else input["frozen"]=frozen;
        if (dry) input["dryGrade"]=1;
        if (dry || plate) {
            input["reliefStencil"]=1;
            input["blockProfile"]=1;
        }
        input["physicalRadiusM"]=body["radius"].toObject()["value"].toDouble()*stars::physics::earthRadius;
        // The old ice resource has no reference radius. Keep its hash
        // unchanged so an archived session regenerates the original page.
        if (frozen && scene.terrain.value("radiusExplicit").toBool())
            input["referenceRadiusM"]=scene.terrain["referenceRadiusM"];
        input["terrainRevision"]=plate ? surface::plateSea(sea).terrain() :
            frozen ? "frozen-sea-1" : scene.terrain["id"].toString();
        input["albedo"]=frozen ? QJsonArray{iceReflectance[0],iceReflectance[1],iceReflectance[2]}
                              : body["ground-color"].toObject()["value"].toArray();
        if (!scene.populationSeaPercent) {
            const auto resources = MineralRegions(input).resources();
            publish(input,resources,frozen ? "frozen-sea" : "ground",scene,files,report);
            report["fragmentShape"] = resources.shapeEvidence;
            return;
        }
    }
#ifdef BODIES_HAS_PLACEMENT
    input["key"]=body["biosphere-key"].toObject()["value"];
    input["vertexHalo"]=1;
    input["rootContactRevision"]=life::rootContactRevision;
    if (plate) input["basalContactRevision"]=life::basalContactRevision;
    Habitat h(input);
    auto resources=shapesFor(h.pool,input,pieces);
    if (h.minerals) {
        const auto rock = h.minerals->resources();
        for (const auto declaration : rock.declarations) resources.declarations.append(declaration);
        for (auto i=rock.files.begin(); i!=rock.files.end(); ++i) resources.files.insert(i.key(),i.value());
        resources.bindings+=rock.bindings;
        report["fragmentShape"] = rock.shapeEvidence;
    }
    publish(input,resources,{},scene,files,report);
#endif
}

int surfaceWorker(const QString& resource) {
    QFile file(resource);
    if (!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) return 2;
    try {
        const auto input=QJsonDocument::fromJson(file.readAll()).object();
        if (input["version"].toInt()!=1) return 2;
        if (input.contains("frozen") || (input.contains("plateFragments") && !input.contains("key"))) {
            MineralRegions minerals(input);
            return serve([&](const auto& request){
                auto reply=minerals.resolve(request);
                if (request.contains("explain")) {
                    QString status="unavailable";
                    for (const auto value : input["catalogue"].toArray()) {
                        const auto row=value.toObject();
                        if (row["id"]==input["body"] &&
                            row["biosphere"].toObject()["value"].toString()=="sterile")
                            status="sterile";
                    }
                    if (request["explain"].toObject()["only"].toBool())
                        reply=QJsonObject{{"home",request["home"]}};
                    reply["explanation"]=QJsonObject{{"version",1},{"status",status}};
                }
                return reply;
            });
        }
#ifdef BODIES_HAS_PLACEMENT
        Habitat habitat(input);
        const Shapes shapes(habitat.pool,input);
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
