#include "frames.h"
#include "landscape.h"
#include "shore_fragments.h"
#include <regolith/loads.h>
#include <regolith/mobility.h>
#include "../modules/surface/landscape.h"
#include "thermal.h"
#include "carrier.h"
#include "lift.h"
#include "stock.h"
#include "epoch_ice.h"
#include "supply.h"
#include "ice_optics.h"
#include "sheet.h"
#include "haze.h"
#ifdef BODIES_HAS_LIFE
#include "land_site.h"
#include "../system/biosphere.h"
#endif
#include "../modules/substrate/providers.h"
#include "../modules/surface/shoreline.h"
#include "scene/scene.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <iostream>
#include <iterator>

namespace {
QString text(const std::string& s) { return QString::fromStdString(s); }
double number(const char* arg) {
    bool ok;
    const double n = QString::fromUtf8(arg).toDouble(&ok);
    if (!ok || !std::isfinite(n)) throw std::invalid_argument("expected a finite number");
    return n;
}
double checked(double x) {
    if (!std::isfinite(x)) throw std::invalid_argument("result exceeds the numeric range");
    return x;
}
QJsonValue optionalText(const std::string& value) {
    return value.empty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text(value));
}
QJsonValue optionalNumber(std::optional<double> value) {
    return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}
QJsonObject describeParcel(const weather::Parcel& c) {
    QJsonArray levels;
    for (const auto& level : c.levels)
        levels.append(QJsonObject{{"pressurePa",checked(level.pressurePa)},{"riseM",checked(level.riseM)},
            {"temperatureK",checked(level.temperatureK)},{"iceMassFraction",checked(level.iceMassFraction)},
            {"iceKgM2",checked(level.iceKgM2)}});
    return {{"startK",c.startK},{"startMoleFraction",c.startMoleFraction},
        {"topK",c.topK},{"waterKgM2",c.waterKgM2},{"iceKgM2",c.iceKgM2},
        {"vapourKgM2",c.waterKgM2-c.iceKgM2},{"centroidM",c.centroidM},{"levels",levels}};
}
QJsonObject answer(const graph::Observation& sample, const graph::Provider& provider) {
    const auto& v = sample.value;
    QJsonObject out{{"unit", text(provider.unit)}, {"provider", text(provider.name)},
                    {"status", graph::nameOf(sample.status)}, {"revision", optionalText(provider.revision)},
                    {"method", optionalText(provider.method)}, {"validity", optionalText(sample.validity)},
                    {"resolutionM", optionalNumber(sample.resolutionM)}, {"uncertainty", optionalNumber(sample.uncertainty)}};
    if (!v.is()) {
        out["value"] = QJsonValue::Null;
        out["none"] = text(v.none);
    } else if (v.isText) out["value"] = text(v.text);
    else if (v.list.empty()) out["value"] = checked(v.number);
    else {
        QJsonArray a;
        for (const auto x : v.list) a.append(checked(x));
        out["value"] = a;
    }
    landscape::describe(out,sample,provider);
    if ((provider.name == "bodies.column-epoch-ice" || provider.name == "bodies.column-band-ice") && v.whole) {
        const auto trial = std::static_pointer_cast<const frames::EpochIce>(v.whole);
        out["latitudeDeg"] = trial->latitudeDeg;
        out["step"] = trial->step;
        out["yearFraction"] = checked(trial->yearFraction);
        out["yearSeconds"] = checked(trial->yearSeconds);
        out["solarDeclinationDeg"] = checked(trial->solarDeclinationDeg);
        out["pressurePa"] = checked(trial->pressurePa);
        out["startK"] = checked(trial->parcel.startK);
        out["waterKgM2"] = checked(trial->parcel.waterKgM2);
    }
    if (provider.name == "bodies.column-regional-ice" && v.whole) {
        const auto field = std::static_pointer_cast<const frames::RegionalIce>(v.whole);
        out["step"] = field->epoch.step;
        out["yearFraction"] = checked(field->epoch.yearFraction);
        out["yearSeconds"] = checked(field->epoch.yearSeconds);
        out["solarDeclinationDeg"] = checked(field->epoch.solarDeclinationDeg);
        out["pressurePa"] = checked(field->pressurePa);
        QJsonArray zones;
        for (const auto& zone : field->zones) {
            QJsonObject row{{"latitudeDeg",zone.latitudeDeg}};
            if (const auto& parcel = zone.parcel) {
                row["status"] = graph::nameOf(graph::Status::Available);
                row["startK"] = checked(parcel->startK);
                row["iceKgM2"] = checked(parcel->iceKgM2);
                row["waterKgM2"] = checked(parcel->waterKgM2);
            } else {
                row["status"] = graph::nameOf(graph::Status::Unsupported);
                row["none"] = text(zone.reason);
            }
            zones.append(row);
        }
        out["zones"] = zones;
    }
    if (provider.name == "bodies.column-seasonal-ice" && v.whole) {
        const auto data = std::static_pointer_cast<const frames::SeasonalIce>(v.whole);
        out["latitudeDeg"] = data->season.latitudeDeg;
        out["pressurePa"] = checked(data->season.pressurePa);
        QJsonArray trials;
        for (size_t i = 0; i < data->parcels.size(); ++i) {
            if (const auto& trial = data->parcels[i]) {
                trials.append(QJsonObject{{"startK",checked(trial->startK)},
                    {"waterPa",checked(data->season.starts[i].waterPa)},
                    {"waterKgM2",checked(trial->waterKgM2)}, {"iceKgM2",checked(trial->iceKgM2)}});
            } else trials.append(QJsonObject{{"none",text(data->rejected[i])}});
        }
        out["trials"] = trials;
    }
    if (provider.name == "bodies.column-ice-lift" && v.whole) {
        QJsonArray levels;
        for (const auto& level : std::static_pointer_cast<const weather::Profile>(v.whole)->levels) {
            const auto bounds = [](weather::Interval pair) { return QJsonArray{checked(pair[0]),checked(pair[1])}; };
            levels.append(QJsonObject{{"pressurePa",checked(level.pressurePa)}, {"riseM",bounds(level.riseM)},
                                      {"temperatureK",bounds(level.temperatureK)}, {"iceRatio",bounds(level.iceRatio)}});
        }
        out["levels"] = levels;
    }
    if (provider.name == "bodies.column-ice-stock" && v.whole) {
        QJsonArray cases;
        for (const auto& c : *std::static_pointer_cast<const weather::Stock>(v.whole))
            cases.append(describeParcel(c));
        out["cases"] = cases;
    }
    if (provider.name == "bodies.column-ice-supply" && v.whole) {
        const auto supply = std::static_pointer_cast<const frames::IceSupply>(v.whole);
        out["source"] = text(supply->source);
        out["referenceM"] = checked(supply->referenceM);
        if (supply->regional) out["regional"] = frames::describeRegional(*supply);
        else out["parcel"] = describeParcel(supply->parcel);
        if (supply->otherIceKgM2) out["otherIceKgM2"] = checked(*supply->otherIceKgM2);
        if (const auto& band = supply->band)
            out["band"] = weather::describeBand({band->latitudeDeg,band->step,band->parcel.iceKgM2});
    }
    if (provider.name == "bodies.column-ice-optics" && v.whole) out["optics"] = frames::describeIceOptics(v);
    if (provider.name == "bodies.column-haze" && v.whole)
        out["haze"] = frames::describeHaze(*std::static_pointer_cast<const frames::Haze>(v.whole));
    if (provider.name == "bodies.column-ice-sheet" && v.whole) {
        const auto field = std::static_pointer_cast<const weather::Sheet>(v.whole);
        if (field->ascentWind) out["ascentWind"] = weather::describeWind(*field->ascentWind);
        if (field->band) out["band"] = weather::describeBand(*field->band);
        if (field->precision == 16) out["precision"] = 16;
        out["width"] = field->width;
        out["height"] = field->height;
        out["radiusRatio"] = field->radiusRatio;
        if (field->thicknessRatio > 0) out["thicknessRatio"] = field->thicknessRatio;
        if (field->profile) {
            const auto& profile = *field->profile;
            out["profile"] = QJsonObject{{"radiusRatio",profile.radiusRatio},{"thicknessRatio",profile.thicknessRatio},
                                          {"fractions",weather::describeFractions(profile)}};
        }
        out["driftRadPerSec"] = field->driftRadPerSec;
        out["phaseRad"] = field->phaseRad;
        if (field->momentum) out["momentum"] = weather::describeMomentum(*field->momentum);
        if (field->flow) out["flow"] = weather::describeFlow(*field->flow);
        if (field->upper) {
            out["upperDriftRadPerSec"] = field->upper->radPerSec;
            out["upperPhaseRad"] = field->upper->phaseRad;
        }
        out["rgbaSha256"] = weather::rgbaSha256(*field);
        const double lat = field->probeLatitudeDeg, lon = field->probeLongitudeDeg;
        const auto coarse = weather::depthsAt(*field,lat,lon);
        QJsonObject probe{{"latitudeDeg",lat},{"longitudeDeg",lon},{"opticalDepth",coarse.total}};
        if (field->upper) {
            probe["lowerOpticalDepth"] = coarse.lower;
            probe["upperOpticalDepth"] = coarse.upper;
        }
        const auto& tile = field->detail;
        if (tile.repeats) {
            out["detail"] = QJsonObject{{"width",tile.width},{"height",tile.height},
                                        {"repeats",tile.repeats},{"rgbaSha256",weather::rgbaSha256(tile)}};
            const auto resolved = weather::depthsAt(*field,lat,lon,true);
            probe["resolvedDepth"] = resolved.total;
            if (field->taper) {
                out["taper"] = *field->taper;
                const auto bounds = field->profile->bounds(resolved.insetFraction);
                probe["insetFraction"] = resolved.insetFraction;
                probe["baseRadiusRatio"] = bounds.baseRadiusRatio;
                probe["topRadiusRatio"] = bounds.topRadiusRatio;
            }
            if (field->upper) {
                probe["lowerResolvedDepth"] = resolved.lower;
                probe["upperResolvedDepth"] = resolved.upper;
            }
        }
        out["probe"] = probe;
    }
    if (!v.note.empty()) out["note"] = text(v.note);
    if (v.is()) out["origin"] = graph::nameOf(v.origin);
#ifdef BODIES_HAS_LIFE
    if (provider.name == "life.growth" && v.whole) land::describeGrowth(out, v);
    if (provider.name == "life.cover" && v.whole) land::describe(out, v);
#endif
    return out;
}

QJsonObject observe(graph::Sample& sample, const std::string& id, const graph::Provider& provider) {
    try {
        auto result = answer(sample.inspect(id,provider.name),provider);
        if (provider.name == "bodies.column-ice-sheet" && result.contains("probe")) {
            const auto supply = std::static_pointer_cast<const frames::IceSupply>(
                sample.inspect(id,"bodies.column-ice-supply").value.whole);
            if (supply && supply->regional) {
                result["regional"] = frames::describeRegional(*supply);
                auto probe = result["probe"].toObject();
                const int latitude = frames::climateLatitude(probe["latitudeDeg"].toDouble());
                const auto& zone = supply->regional->zones[(latitude+90)/10];
                probe["supplyStatus"] = zone.parcel ? "available" : "unsupported";
                if (!zone.parcel) probe["none"] = text(zone.reason);
                result["probe"] = probe;
            }
        }
        return result;
    } catch (const frames::Unavailable& why) {
        return answer(graph::Observation::absent(why.status,why.what()),provider);
    }
}

// The system module permits a primary and direct stellar companions.
// Traverse those edges only. Never walk every planet, moon or scene to
// discover sources, or infer them from the renderer's selected lights.
QJsonArray sources(graph::Sample& sample, const graph::Providers& providers) {
    QJsonArray rows;
    auto& g = sample.graph;
    const auto add = [&](graph::Entry& source) {
        QJsonObject row{{"id",text(source.id)}};
        for (const auto* key : {"bodies.offset", "bodies.distance", "bodies.irradiance"}) {
            const auto& rule = providers.registered().at(key);
            row[key] = observe(sample,source.id,rule);
        }
        rows.append(row);
    };
    add(g.root());
    for (const auto& child : g.children(g.root()))
        if (child->kind == stars::Star && g.there(*child)) add(*child);
    return rows;
}
}

int main(int argc, char** argv) try {
    bool biosphere = false, terrain = false, regional = false;
    while (argc > 1) {
        const std::string_view arg(argv[1]);
        if (arg == "--with=biosphere" && !biosphere) biosphere = true;
        else if (arg == "--with=landscape" && !terrain) terrain = true;
        else if (arg == "--with=regional-ice" && !regional) regional = true;
        else if (arg.substr(0,7) == "--with=") throw std::invalid_argument("Unknown or duplicate sample profile");
        else break;
        for (int i = 1; i < argc; ++i) argv[i] = argv[i+1];
        --argc;
    }
#ifdef BODIES_HAS_LIFE
    auto module = biosphere ? frames::world(stars::withBiosphere()) : frames::world();
#else
    if (biosphere) throw std::invalid_argument("Build sample with Life to resolve the biosphere profile");
    auto module = frames::world();
#endif
    QJsonObject shoreline;
    graph::Providers providers;
    frames::registerProviders(providers);
    frames::registerHaze(module,providers);
    frames::registerCarrier(module,providers);
    frames::registerLift(module,providers);
    frames::registerStock(module,providers);
    frames::registerSeasonalIce(module,providers);
    frames::registerEpochIce(module,providers);
    if (regional) frames::registerRegionalIce(module,providers);
    frames::registerSupply(module,providers);
    frames::registerIceOptics(module,providers);
    frames::registerSheet(module,providers);
    frames::registerThermal(module,providers);
    substrate::registerProviders(module,providers,frames::radialSite);
    substrate::registerFragmentArea(module,providers);
    const auto probe = qEnvironmentVariable("SPLATIVERSE_TERRAIN_PROBE");
    if (!probe.isEmpty()) surface::registerShoreline(module, providers, frames::radialSite, probe, shoreline);
    if (module.extensions.count("bodies.surface.footprint")) surface::registerShoreFragments(module,providers);
    surface::registerLandform(module, providers, frames::radialSite);
    if (terrain) {
        surface::registerLandscape(module,providers,frames::radialSite,probe);
        landscape::registerBankProfile(module,providers);
        substrate::registerBankRise(module,providers);
        landscape::registerInterface(module,providers);
        regolith::registerLoads(module, providers, stars::Planet | stars::Moon);
        landscape::registerLoose(module,providers);
        auto needs = module.extensions.at("bodies.surface.loose-inventory");
        for (const auto& requirement : module.extensions.at("bodies.surface.slope-load")) {
            if (std::none_of(needs.begin(),needs.end(),[&](const auto& r) {
                return r.type == requirement.type && r.kind == requirement.kind &&
                       r.name == requirement.name && r.unit == requirement.unit && r.fields == requirement.fields;
            })) needs.push_back(requirement);
        }
        regolith::registerMobility(module,providers,stars::Planet | stars::Moon,needs);
        landscape::registerExchange(module,providers);
        landscape::registerRegolith(module,providers);
        landscape::registerShelf(module,providers);
        landscape::registerDrainage(module,providers);
        landscape::registerExposure(module,providers);
    }
#ifdef BODIES_HAS_LIFE
    if (biosphere) land::registerProviders(module, providers);
#endif
    if (argc > 1 && std::string(argv[1]).rfind("--", 0) == 0)
        return graph::sceneCommand(module, argc, argv, &providers, frames::validate);
    if (argc < 8) {
        std::cerr << "Usage: sample [--with=regional-ice] --schema\n       sample [--with=regional-ice] FRAME X Y Z SECONDS RADIUS [--sources=irradiance] [--resolution=M] [--reality=ID --revision=ID] TARGET... < world.jsonl\n";
        return 2;
    }
    graph::Point point{argv[1], {number(argv[2]),number(argv[3]),number(argv[4])}, number(argv[5]), number(argv[6])};
    bool irradiance = false;
    int first = 7;
    for (; first < argc; ++first) {
        const std::string word(argv[first]);
        if (word.rfind("--",0)) break;
        const auto at = word.find('=');
        const auto key = word.substr(0,at);
        if (at == std::string::npos || at+1 == word.size()) throw std::invalid_argument("expected --option=value");
        const auto value = word.substr(at+1);
        if (key == "--resolution" && !point.resolutionM) point.resolutionM = number(value.c_str());
        else if (key == "--sources" && value == "irradiance" && !irradiance) irradiance = true;
        else if (key == "--reality" && point.reality.empty()) point.reality = value;
        else if (key == "--revision" && point.revision.empty()) point.revision = value;
        else throw std::invalid_argument("unknown or duplicate option " + key);
    }
    if (first == argc) throw std::invalid_argument("expected a sample target");
    const std::string source{std::istreambuf_iterator<char>(std::cin), {}};
    auto data = graph::fromLines(module, source);
    // A selected source requests the same optional provider as the zones
    // command. Avoid a full orbital solve on unrelated samples.
    if (!regional && std::any_of(data.statements.begin(),data.statements.end(),[](const auto& item) {
            return item.values.contains("level-ice-source") || item.given.contains("level-ice-source");
        }))
        frames::registerRegionalIce(module,providers);
    graph::Graph world(module, data.seed, std::move(data.statements), data.kept);
    world.parts.insert("climate");
    if (biosphere) world.parts.insert("biosphere");
    // Derived rows are regenerated from the seed on read. Restore the
    // selected profile only for a catalog that requested companions.
    if (source.find("\"companion-candidates\"") != std::string::npos)
        for (const auto& line : QByteArray::fromStdString(source).split('\n')) {
            const auto row = QJsonDocument::fromJson(line).object();
            if (row["id"] == text(module.root) && row.contains("companion-candidates")) {
                world.parts.insert("companions");
                break;
            }
        }
    frames::validate(world, argv[1]);
    graph::Sample sample(world, providers, std::move(point));
    QJsonArray entries;
    for (int i = first; i < argc; ++i) {
        frames::validate(world, argv[i]);
        QJsonObject row{{"id", QString::fromUtf8(argv[i])}};
        const auto* target = world.find(argv[i]);
        const bool includeZones = regional || (target && (target->stated.contains("level-ice-source")
                                                       || target->given.contains("level-ice-source")));
        for (const auto& [key, provider] : providers.registered()) {
            if (!includeZones && key == "bodies.column-regional-ice") continue;
            row[text(key)] = observe(sample,argv[i],provider);
        }
        entries.append(row);
    }
    auto& frame = sample.frame;
    const auto& p = sample.point;
    QJsonObject out{{"frame", text(frame.id)}, {"metres", QJsonArray{p.metres[0], p.metres[1], p.metres[2]}},
                    {"seconds", p.seconds}, {"radius", p.radius}, {"targets", entries},
                    {"resolutionM", optionalNumber(p.resolutionM)},
                    {"reality", optionalText(p.reality)}, {"revision", optionalText(p.revision)}};
    if (frame.kind == frames::Scene) {
        out["parent"] = text(frame.parent->id);
        const auto key = frame.stated.count("asset") ? "asset" : "generator";
        out[key] = text(world.get(frame, key).text);
        // Report the validated frame origin independently of the requested
        // local displacement. Keep the authored meridian even at a pole.
        if (frame.stated.count("latitude"))
            out["anchor"] = QJsonObject{{"latitudeDeg",world.get(frame,"latitude").number},
                                        {"longitudeDeg",world.get(frame,"longitude").number},
                                        {"heightM",world.get(frame,"height").number}};
    }
    if (irradiance) out["sources"] = sources(sample, providers);
    if (!shoreline.isEmpty()) out["shoreline"] = shoreline;
    std::cout << QJsonDocument(out).toJson(QJsonDocument::Compact).constData() << '\n';
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
