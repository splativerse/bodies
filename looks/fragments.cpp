#include "fragments.h"
#include "ground.h"
#include "../sample/frames.h"
#include "../system/physics.h"
#include <substrate/placement.h>
#include <substrate/providers.h>
#include <QCryptographicHash>
#include <QJsonDocument>

namespace looks {
Fragments registerFragments(graph::Module& module) {
    using R = graph::Requirement;
    std::vector<std::string> forms{"bare","fragment-v1"};
    if (!module.supports("ray","planet",forms)) return Fragments::Unsupported;
    const bool fines = module.supports("ray","planet",{"fragment-fines"});
    if (fines) forms.emplace_back("fragment-fines");
    std::vector<R> needs{{R::Capability,"ray","planet",{},forms}};
    for (auto kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"radius","earth"});
        for (auto field : {"ground","ground-color","sea","sea-phase","sea-of"})
            needs.push_back({R::Property,kind,field});
    }
    module.extend("bodies.surface.fragments",needs,[](auto&){});
    return fines ? Fragments::WithFines : Fragments::Instances;
}

namespace {
constexpr double contact = 1., degree = M_PI/180;
constexpr auto fileName = "site.fragments.json";

QJsonArray array(const auto& values) {
    QJsonArray out;
    for (double x : values) out.append(x);
    return out;
}

QJsonObject build(const QJsonArray& catalogue, const QJsonObject& body, double seconds, const QString& location,
                  const Scene& scene, bool frozen, Fragments supported, QJsonObject& evidence) {
    const auto parts = location.split(',');
    bool a, b;
    double latitude = parts.value(0).toDouble(&a), longitude = parts.value(1).toDouble(&b);
    if (parts.size()!=2 || !a || !b || !(std::abs(latitude)<=90 && std::abs(longitude)<=180))
        throw std::runtime_error("SPLATIVERSE_FRAGMENT_SITE needs latitude,longitude in degrees");
    if (longitude==180) longitude = -180;
    if (std::abs(latitude)==90) longitude = 0;
    if (latitude==0) latitude = 0; // canonical signed zero in grid identities
    if (longitude==0) longitude = 0;

    auto module = frames::world();
    graph::Providers providers;
    substrate::registerProviders(module,providers,frames::radialSite);
    substrate::registerFragmentPlacement(module,providers);
    // Navigator may pass a kept system without its file header. Preserve
    // the supplied draws and recompute the physical relations from them.
    auto source = graph::keeping(module,"surface snapshot");
    bool companions = false;
    for (const auto& row : catalogue) {
        auto entry = row.toObject();
        entry.remove("neighborhood");
        if (entry.contains("companion-candidates")) companions = true;
        source += QJsonDocument(entry).toJson(QJsonDocument::Compact).toStdString() + "\n";
    }
    auto data = graph::fromLines(module,source);
    graph::Graph world(module,data.seed,std::move(data.statements),data.kept);
    world.parts.insert("climate");
    if (companions) world.parts.insert("companions");
    const auto host = body["id"].toString().toStdString();
    auto* target = world.find(host);
    if (!target || !world.there(*target)) throw std::runtime_error("Missing fragment host");

    const auto radius = body["radius"].toObject();
    const double physical = radius["value"].toDouble()*stars::physics::earthRadius;
    const bool legacySea = frozen && !scene.terrain.value("radiusExplicit").toBool();
    const double displayed = legacySea ? surface::terrainRadiusM : scene.terrain["referenceRadiusM"].toDouble();
    const double resolved = world.get(*target,"radius").number*stars::physics::earthRadius;
    if (radius["unit"]!="earth" || !(physical>0 && displayed>0 && std::abs(physical-resolved)<physical*1e-5)
        || (!legacySea && displayed!=std::round(physical)))
        throw std::runtime_error("Unconfirmed fragment host radius");

    // fragment-v1 accepts 64 L0 tiles. The patch diagonal is <= sqrt(2)
    // times its width. Each projected face angle stretches by at most
    // sqrt(2), so 1.4 tile widths span <3 intervals on either axis.
    // Even at a cube corner we touch at most 3 * 4 * 4 = 48 tiles.
    constexpr double tileAngle = (M_PI/2)/65536;
    const double span = std::floor(1.4*displayed*tileAngle);
    if (span < 3) throw std::runtime_error("No room for a 3 m survey within the fragment tile budget");
    const int reach = span>=40 ? 2 : span>=24 ? 1 : 0;
    const double width = std::min(8.,span);

    // The two axes describe the same local metres. A legacy sea projection
    // can have a different radius and hence a different angular footprint.
    const auto survey = substrate::site(latitude,longitude,physical,0);
    const auto drawing = substrate::site(latitude,longitude,displayed,0);
    const auto revision = frozen ? "frozen-sea-1" : scene.terrain["id"].toString().toStdString();
    const auto grid = "tangent-" + QString::number(width).toStdString() + "-v1/" +
                      QString::number(latitude,'g',17).toStdString() + "/" +
                      QString::number(longitude,'g',17).toStdString();
    auto scenario = substrate::exampleScenario();
    scenario.revision = "visible-2";
    scenario.blockAreaSpread = .70;
    scenario.chipSizing = substrate::chipSizeRevision;
    scenario.diameterM[1] = .12; // keep the shortest dimension above 3 cm
    const auto support = frozen ? "frozen-sea" : "ground";
    QJsonArray instances;
    substrate::Shares residual{};
    int blocks = 0, reserved = 0, cells = 0;
    const auto albedo = frozen ? array(iceReflectance) : body["ground-color"].toObject()["value"].toArray();
    if (albedo.size()!=3 || std::any_of(albedo.cbegin(),albedo.cend(),[](auto v) {
            return !v.isDouble() || !(v.toDouble()>=0 && v.toDouble()<=1);
        })) throw std::runtime_error("Missing linear ground reflectance");
    for (int y=-reach; y<=reach; ++y) for (int x=-reach; x<=reach; ++x) {
        const auto p = survey.direction(x*width,y*width);
        graph::Point point{host,{p[0]*physical,p[1]*physical,p[2]*physical},seconds,width/2,1.,
                           std::to_string(data.seed),revision};
        graph::Sample sample(world,providers,point);
        const auto site = substrate::estimate(sample,host);
        const substrate::Cell cell{grid+"/"+std::to_string(x)+"/"+std::to_string(y),width};
        const auto scoped = substrate::bindCell(providers,cell,site,scenario,{6,18,0});
        graph::Sample query(world,scoped,site.point);
        const auto placement = substrate::placedFragments(query);
        const auto& patch = *placement;
        if (patch.support != (frozen ? substrate::Support::FrozenSea : substrate::Support::Ground))
            throw std::runtime_error("Substrate and rendered support disagree");
        if (!frozen && scene.terrain["material"] != (site.material.value.text=="ice" ? "ice" : "rock"))
            throw std::runtime_error("Dry relief material and substrate disagree");
        ++cells;
        for (size_t i=0;i<residual.size();++i) residual[i] += patch.residualCover->at(i);
        for (const auto& f : patch.fragments) {
            const double east = x*width+f.eastM, north = y*width+f.northM;
            // A fractured hull can reach a corner of the stated plan bounds.
            if (std::hypot(east,north)<contact+std::hypot(f.axesM[0],f.axesM[1])/2) {
                ++reserved;
                residual[2+size_t(f.layer)] += M_PI/4 * f.axesM[0]*f.axesM[1]/(width*width);
                continue;
            }
            const auto d = drawing.direction(east,north);
            const bool block = f.layer==substrate::Layer::Block;
            blocks += block;
            instances.append(QJsonObject{{"id",QString::fromStdString(f.id)},{"model",block ? "block" : "chip"},
                {"latitudeDeg",std::atan2(d[1],std::hypot(d[0],d[2]))/degree},{"longitudeDeg",std::atan2(d[0],d[2])/degree},
                {"axesM",array(f.axesM)},{"turnDeg",f.turnDeg},{"burialM",f.burialM},{"albedo",albedo}});
        }
    }
    for (auto& value : residual) value /= cells;
    const double widthM = width*(2*reach+1);
    QJsonObject resource{{"version",1},{"support",support},{"instances",instances}};
    if (supported == Fragments::WithFines) {
        // Equal-area cells. This single mean describes the uninstanced grain
        // layer over the patch, without assigning locations to individual grains.
        constexpr auto grain = size_t(substrate::Layer::Grain);
        resource["fines"] = QJsonObject{{"latitudeDeg",latitude},{"longitudeDeg",longitude},{"widthM",widthM},
                                        {"diameterM",scenario.diameterM[grain]},{"share",residual[2+grain]}};
    }
    const auto bytes = QJsonDocument(resource).toJson(QJsonDocument::Compact);
    const auto id = "fragments-1-" + QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    resource["id"] = id;
    evidence = {{"id",id},{"support",support},{"centre",QJsonArray{latitude,longitude}},
        {"widthM",widthM},{"physicalRadiusM",physical},{"referenceRadiusM",displayed},
        {"chipSizeRevision",scenario.chipSizing},{"reserved",reserved},{"blocks",blocks},{"chips",instances.size()-blocks},{"residualCover",array(residual)}};
    if (resource.contains("fines")) evidence["fines"] = resource["fines"];
    return resource;
}
} // namespace

bool frozenSurface(const Scene& scene, const QJsonObject& body) {
    // Legacy complete seas use a descriptive ground name. Explicit
    // projections use the address token and carry their own datum.
    return (scene.ground=="continuous sea" || scene.terrain.value("continuousSea").toBool()) &&
           groundOf(body)==Ground::Frozen && seaFraction(body)==1.;
}

void attachFragments(const QJsonArray& catalogue, const QJsonObject& body, double seconds,
                     Fragments supported, Scene& scene, QJsonObject& files, QJsonObject& report) {
    const auto location = qEnvironmentVariable("SPLATIVERSE_FRAGMENT_SITE");
    if (location.isEmpty()) return;
    const bool frozen = frozenSurface(scene,body);
    const bool dry = scene.terrain.value("radiusExplicit").toBool() && scene.terrain.value("model")=="dry-v1" && seaFraction(body)==0.;
    if (!frozen && !dry) return;
    if (frozen && body["sea-of"].toObject()["value"]!="water") {
        scene.said << "Fragments require a confirmed water constituent on a frozen sea.";
        return;
    }
    if (supported == Fragments::Unsupported || !scene.text.contains("(bare ") || !scene.text.contains("(planet (seed 1)") ||
        (frozen && !scene.text.contains("(ice "))) {
        scene.said << "Fragments require fragment-v1 support and a bare solid surface.";
        return;
    }
    try {
        QJsonObject evidence;
        const auto resource = build(catalogue,body,seconds,location,scene,frozen,supported,evidence);
        files[fileName] = QString::fromUtf8(QJsonDocument(resource).toJson(QJsonDocument::Compact));
        scene.text.replace("(planet (seed 1)", "(planet (seed 1) (fragments \"site.fragments.json\")");
        report["fragments"] = evidence;
        scene.said << QString("The %1 m survey uses %2 blocks and %3 chips with illustrative sizes. %4")
            .arg(evidence["widthM"].toDouble()).arg(evidence["blocks"].toInt()).arg(evidence["chips"].toInt())
            .arg(resource.contains("fines") ? "Fines use a mean area share across the patch. Individual grains are unresolved."
                                            : "Fines remain unresolved.");
        if (frozen) scene.said << (scene.terrain.value("radiusExplicit").toBool()
            ? "Level ice and its RGB reflectance are assumed. The patch uses the body's radius."
            : "Level ice and its RGB reflectance are assumed. The patch keeps local distances on the Earth-size sphere.");
    } catch (const std::exception& e) {
        scene.said << "Fragment placement unavailable. " + QString::fromUtf8(e.what());
    }
}
} // namespace looks
