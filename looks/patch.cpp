#include "patch.h"
#include "shares.h"
#include "../sample/land_site.h"
#include "../modules/surface/shoreline.h"
#include "../system/biosphere.h"
#include "../system/places.h"
#include "../system/stars.h"
#include <life/placement.h>
#include <QCryptographicHash>
#include <QJsonDocument>

namespace looks {
namespace {
constexpr double degree = places::pi / 180, pitch = 16, radius = pitch / 2, filter = 2;
// Keep a separate budget for the small mesh layer. Thirteen clumps
// saturated even the open ground, masking differences in viable cover.
constexpr int reach = 5, tallSlots = 6, lowSlots = 128;
static_assert((2*reach+1)*(2*reach+1)*(tallSlots+lowSlots) <= 32768);
constexpr auto fileName = "coast.scatter.json";
using surface::Location;

struct Coast {
    const Share& origin;
    Location at(double eastM, double northM) const {
        if (!eastM && !northM) return {origin.latitude,origin.longitude};
        using namespace places;
        const auto a = origin.latitude * degree, b = origin.longitude * degree;
        const Vec up{std::cos(a)*std::sin(b),std::sin(a),std::cos(a)*std::cos(b)};
        const Vec east{std::cos(b),0,-std::sin(b)}, north = cross(up,east);
        const auto axis = east*eastM + north*northM;
        const auto angle = length(axis) / surface::terrainRadiusM;
        const auto p = up*std::cos(angle) + unit(axis)*std::sin(angle);
        return {std::asin(p[1])/degree, std::atan2(p[0],p[2])/degree};
    }
};

// Existing meshes stand in for the selected growth stage. Scale is relative
// to each mesh's measured top above its root in metres. The simulator keeps
// the actual plant properties separately from this approximation.
struct Model { const char* name; int variant; double height, radius; };
Model proxy(const life::GrowthShape& shape) {
    const double h = shape.heightM;
    switch (shape.form) {
    case life::Form::Tuft: {
        constexpr Model grass[] = {{"grass",0,.6656,.728},{"grass",1,.6680,.632},{"grass",2,.6517,.649}};
        return grass[graph::keyed(0,shape.lineageId)%3];
    }
    case life::Form::Compact: return h < 18 ? Model{"maple",0,14.1296,3.426} : Model{"maple",2,25.6006,6.619};
    case life::Form::Pole: return h < 16 ? Model{"subalpine-fir",0,10.2385,1.265} : Model{"subalpine-fir",2,23.0965,2.633};
    case life::Form::Branching: return h < 16 ? Model{"aspen",0,11.1530,1.260} : Model{"aspen",2,21.2829,3.290};
    }
    throw std::runtime_error("Unknown growth form");
}

// Prefer mature forms but vary size only between passing stages of the
// same lineage. A stage may be absent even below the tallest one.
double stageHeight(const life::GrowthReport& growth, const life::GrowthShape& shape, const std::string& id) {
    const auto draw = graph::keyed(0,id) % 6;
    const double aim = shape.heightM * (draw == 0 ? .5 : draw <= 2 ? .75 : 1.);
    auto chosen = shape.heightM;
    for (const auto& trial : growth.trials)
        if (trial.check.lineageId == shape.lineageId && trial.check.supported.value.is()
            && trial.check.supported.value.number == 1 && std::abs(trial.plant.heightM-aim) < std::abs(chosen-aim))
            chosen = trial.plant.heightM;
    return chosen;
}

QByteArray digest(const QByteArray& data) {
    return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
}

QJsonObject build(const QJsonArray& catalogue, const QJsonObject& body, int percent, double seconds, Scatter mode, QJsonObject& report) {
    // Rebuild once from the same statements as the site command. The
    // neighbourhood annotation is a viewer transform, outside this graph.
    QByteArray source;
    bool companions = false;
    for (const auto& item : catalogue) {
        auto row = item.toObject();
        row.remove("neighborhood");
        if (row.contains("companion-candidates")) companions = true;
        source += QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
    }
    auto module = stars::withBiosphere();
    graph::Providers providers;
    land::registerProviders(module,providers);
    auto input = graph::fromLines(module,source.toStdString());
    graph::Graph world(module,input.seed,std::move(input.statements),input.kept);
    world.parts.insert("climate");
    world.parts.insert("biosphere");
    if (companions) world.parts.insert("companions");
    const auto key = body["id"].toString().toStdString();
    auto* host = world.find(key);
    if (!host || !world.there(*host) || host->kind != stars::Planet ||
        world.get(*host,"biosphere").text != "established" ||
        world.get(*host,"biosphere-key").text != body["biosphere-key"].toObject()["value"].toString().toStdString())
        throw std::runtime_error("Unconfirmed biosphere identity");
    const auto plates = surface::plateSea(world.get(*host,"sea").number);
    if (plates.percent != percent) throw std::runtime_error("Survey and rendered terrain have different sea levels");
    const Coast coast{shareOf(plates.percent)};
    std::vector<Location> centres;
    for (int z=-reach; z<=reach; ++z)
        for (int x=-reach; x<=reach; ++x) centres.push_back(coast.at(x*pitch,z*pitch));
    const auto wet = surface::footprints(qEnvironmentVariable("SPLATIVERSE_TERRAIN_PROBE"),plates,centres,radius,filter);

    // Each immutable request carries the world-frame direction of one cell.
    // Lookup by direction avoids sharing a mutable cursor across providers.
    std::map<places::Vec,size_t> index;
    std::vector<places::Vec> positions;
    for (const auto& [lat,lon] : centres) {
        const double a = lat*degree, b = lon*degree, r = surface::terrainRadiusM;
        places::Vec point{r*std::cos(a)*std::sin(b),r*std::sin(a),r*std::cos(a)*std::cos(b)};
        index.emplace(point,positions.size());
        positions.push_back(point);
    }
    providers.add({"ray.terrain.wet-share","",stars::Planet,
        [&](graph::Sample& s, graph::Entry& e) {
            if (&e != host || s.point.frame != key || s.point.radius != radius || s.point.resolutionM != filter)
                return graph::Observation::absent(graph::Status::Missing,"Different terrain footprint");
            return wet.at(index.at(s.point.metres));
        },true,true,"1","Fraction covered at five surveyed points"});
    const auto revision = digest(source).toStdString();
    QJsonArray instances;
    struct Source { Model model; QString lineage; double viableHeightM, cover; };
    std::vector<Source> sources;
    std::vector<life::Stem> stems;
    const bool meadow = mode == Scatter::Meadow;
    const bool layered = mode == Scatter::Layered || meadow;
    QJsonObject counts;
    std::array<int,2> centreCounts{};
    std::array<double,2> centreArea{};
    int dry = 0, flooded = 0, limited = 0;
    for (size_t i=0; i<centres.size(); ++i) {
        const int span = 2*reach+1, x = int(i%span)-reach, z = int(i/span)-reach;
        graph::Point point{key,positions[i],seconds,radius,filter,std::to_string(input.seed),revision};
        graph::Sample sample(world,providers,point);
        const auto& reading = sample.inspect(key,"life.growth");
        if (reading.status == graph::Status::Inapplicable) { ++flooded; continue; }
        if (!reading.value.is() || !reading.value.whole) throw std::runtime_error(reading.value.none);
        const auto growth = std::static_pointer_cast<const life::GrowthReport>(reading.value.whole);
        ++dry;
        const auto cell = "plate-coast/1/" + std::to_string(host->seed) + "/" + std::to_string(plates.percent) + "/" + std::to_string(x) + "/" + std::to_string(z);
        if (!x && !z) {
            report["pool"] = QString::fromStdString(sample.get(key,"life.pool").text);
            const auto& cover = sample.get(key,"life.cover").list;
            report["cover"] = QJsonArray{cover.at(0),cover.at(1)};
        }
        // A stock fir is much wider than a slender stem. Limit the number
        // drawn using proxy crown area without changing the graph estimates.
        life::GrowthReport proxies{growth->viable,growth->shapes,{},growth->site};
        for (auto& shape : proxies.shapes) {
            const auto model = proxy(shape);
            shape.crownRadiusM = std::max(shape.crownRadiusM,model.radius*shape.heightM/model.height);
        }
        double cover = 0;
        for (const auto& shape : growth->shapes)
            if (shape.form == life::Form::Tuft) cover += shape.fraction;
        for (const auto& plant : life::place(proxies,cell,pitch,tallSlots,mode == Scatter::Strict ? 13 : lowSlots)) {
            const auto& shape = growth->shapes.at(plant.shape);
            const auto model = proxy(shape);
            const double height = stageHeight(*growth,shape,plant.id);
            const double scale = std::min({2.,52./model.height,height/model.height});
            if (scale < .01) { ++limited; continue; }
            if (scale < height/model.height) ++limited;
            if (!x && !z) {
                const auto layer = shape.stratum == life::Stratum::Ground ? 0 : 1;
                const double crown = scale * model.radius;
                ++centreCounts[layer];
                centreArea[layer] += places::pi * crown * crown;
            }
            const auto lineage = QString::fromStdString(shape.lineageId);
            if (layered) {
                const bool tuft = shape.form == life::Form::Tuft;
                stems.push_back({plant.id,x*pitch+plant.eastM,z*pitch+plant.northM,
                                 tuft ? height : 0.,tuft ? shape.fraction : 0.});
                sources.push_back({model,lineage,shape.heightM,std::min(1.,cover)});
            }
            counts[lineage] = counts.value(lineage).toInt() + 1;
            const auto [lat,lon] = coast.at(x*pitch+plant.eastM,z*pitch+plant.northM);
            instances.append(QJsonObject{{"id",QString::fromStdString(plant.id)},{"model",model.name},
                {"variant",model.variant},{"latitudeDeg",lat},{"longitudeDeg",lon},{"scale",scale},{"turnDeg",plant.turnDeg}});
        }
    }
    if (layered) {
        // Resolve the whole patch together. A shoot can cross a cell edge
        // and is grounded separately from its source on the display mesh.
        const auto primary = instances.size();
        const auto patchId = report["pool"].toString().toStdString() + "/plate-coast/1/" + std::to_string(plates.percent);
        int dense = 0, tall = 0;
        double totalHeight = 0;
        for (const auto& shoot : life::spread(stems,(2*reach+1)*pitch,32768-primary)) {
            constexpr Model sward[] = {{"sward",0,.2977,.790},{"sward",1,.2888,.893},{"sward",2,.2878,.881}};
            constexpr Model thick[] = {{"meadow",0,.3339,1.247},{"meadow",1,.3253,1.320},{"meadow",2,.3306,1.109}};
            constexpr Model high[] = {{"tall-grass",0,.7311,1.327},{"tall-grass",1,.7390,1.251},{"tall-grass",2,.7339,1.613}};
            const auto& [parent,lineage,viable,cover] = sources.at(shoot.parent);
            const auto stand = meadow ? life::stand(shoot,patchId,viable,cover) : life::Stand{shoot.heightM,false};
            const auto v = parent.variant;
            const bool longBlades = meadow && stand.heightM > .46;
            const bool full = stand.dense || stand.heightM > 2*parent.height;
            const auto& model = longBlades ? (full ? high[v] : parent) : (full ? thick[v] : sward[v]);
            const double scale = stand.heightM/model.height;
            if (scale < .01 || scale > 2) { ++limited; continue; }
            dense += full;
            tall += longBlades;
            totalHeight += stand.heightM;
            const auto [lat,lon] = coast.at(shoot.eastM,shoot.northM);
            if (std::abs(shoot.eastM) < radius && std::abs(shoot.northM) < radius) {
                ++centreCounts[0];
                centreArea[0] += places::pi*scale*scale*model.radius*model.radius;
            }
            counts[lineage] = counts.value(lineage).toInt()+1;
            instances.append(QJsonObject{{"id",QString::fromStdString(shoot.id)},{"model",model.name},
                {"variant",model.variant},{"latitudeDeg",lat},{"longitudeDeg",lon},{"scale",scale},
                {"turnDeg",shoot.turnDeg},{"secondary",true}});
        }
        const int extra = int(instances.size()-primary);
        report["secondarySupplied"] = extra;
        if (meadow) {
            report["denseGroups"] = dense;
            report["tallGroups"] = tall;
            if (extra) report["meanShootHeightM"] = totalHeight / extra;
        }
    }
    const auto hash = digest(QJsonDocument(instances).toJson(QJsonDocument::Compact));
    const auto id = "coast-v1-" + QString::fromLatin1(hash);
    report["id"] = id;
    report["dryCells"] = dry;
    report["inundatedCells"] = flooded;
    report["limited"] = limited;
    report["lineages"] = counts;
    report["supplied"] = instances.size();
    report["widthM"] = (2*reach+1)*pitch;
    report["centre"] = QJsonArray{coast.origin.latitude,coast.origin.longitude};
    report["centreCounts"] = QJsonArray{centreCounts[0],centreCounts[1]};
    report["centreCrownAreaM2"] = QJsonArray{centreArea[0],centreArea[1]};
    report["cellWidthM"] = pitch;
    QJsonObject resource{{"id",id},{"version",1},{"instances",instances}};
    if (mode == Scatter::Sample) resource["smallPolicy"] = "sample";
    if (layered) resource["smallPolicy"] = "layered";
    return resource;
}
} // namespace

void attachPatch(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                 Scatter mode, Scene& scene, QJsonObject& files, QJsonObject& report) {
    if (!scene.populationSeaPercent || qEnvironmentVariable("SPLATIVERSE_SURFACE_PATCH") != "1") return;
    if (mode == Scatter::Unsupported) {
        scene.said << "This renderer lacks scatter-v1. Showing preview plants.";
        return;
    }
    try {
        QJsonObject evidence;
        if (scene.text.count("(landforms plates)") != 1)
            throw std::runtime_error("Unsupported plate template");
        const auto patch = build(catalogue,body,scene.populationSeaPercent,seconds,mode,evidence);
        if (mode == Scatter::Meadow) scene.text.replace("/planet/plants.inc", "/planet/meadow.inc");
        else if (mode == Scatter::Layered) scene.text.replace("/planet/plants.inc", "/planet/layered.inc");
        files[fileName] = QString::fromUtf8(QJsonDocument(patch).toJson(QJsonDocument::Compact));
        scene.text.replace("(landforms plates)", "(landforms plates) (scatter \"coast.scatter.json\")");
        report["scatter"] = evidence;
        scene.said << QString("The surveyed coast uses %1 proxy plants across 176 m. No plants beyond this patch. %2 hit mesh limits.")
            .arg(evidence["supplied"].toInt()).arg(evidence["limited"].toInt());
    } catch (const std::exception& e) {
        scene.said << "Coastal patch unavailable. Showing preview plants. " + QString::fromUtf8(e.what());
    }
}
} // namespace looks
