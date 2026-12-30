#include "sheet.h"
#include "../sample/carrier.h"
#include "../sample/lift.h"
#include "../sample/stock.h"
#include "../sample/supply.h"
#include "../sample/ice_optics.h"
#include "../sample/sheet.h"
#include "../sample/haze.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#ifdef QT_GUI_LIB
#include <QImage>
#include <QSaveFile>
#endif

looks::Layers looks::registerLayers(graph::Module& module) {
    using R = graph::Requirement;
    const bool veil = module.supports("ray","distant",{"light","veil"});
    if (veil) {
        auto needs = frames::hazeRequirements();
        needs.push_back({R::Capability,"ray","distant",{},{"light","veil"}});
        module.extend("bodies.ray.distant.veil",needs,[](auto&) {});
    }
    std::vector<std::string> forms{"light","picture","sheet"};
    if (!module.supports("ray","distant",forms)) return {.veil=veil};
    const bool band = module.supports("ray","distant",{"sheet-band"});
    if (band) forms.emplace_back("sheet-band");
    const bool detail = band && module.supports("ray","distant",{"sheet-detail"});
    if (detail) forms.emplace_back("sheet-detail");
    const bool profile = band && module.supports("ray","distant",{"sheet-profile"});
    if (profile) forms.emplace_back("sheet-profile");
    const bool shear = profile && module.supports("ray","distant",{"sheet-shear"});
    if (shear) forms.emplace_back("sheet-shear");
    const bool flow = shear && module.supports("ray","distant",{"sheet-flow"});
    if (flow) forms.emplace_back("sheet-flow");
    const bool depth16 = module.supports("ray","distant",{"sheet-depth16"});
    if (depth16) forms.emplace_back("sheet-depth16");
    const bool taper = detail && profile && module.supports("ray","distant",{"sheet-taper"});
    if (taper) forms.emplace_back("sheet-taper");
    std::vector<R> needs{{R::Capability,"ray","distant",{},forms}};
    for (auto kind : {"planet", "moon"}) {
        needs.push_back({R::Property,kind,"radius","earth"});
        needs.push_back({R::Property,kind,"level-ice-source",""});
        needs.push_back({R::Property,kind,"level-ice-latitude","degree"});
        needs.push_back({R::Property,kind,"level-ice-retained",""});
        needs.push_back({R::Property,kind,"level-ice-particles","1/m2"});
        needs.push_back({R::Property,kind,"level-ice-extinction","m2/kg"});
        needs.push_back({R::Property,kind,"level-east-wind","m/s"});
        needs.push_back({R::Property,kind,"level-wind-source",""});
        needs.push_back({R::Property,kind,"level-upper-east-wind","m/s"});
        needs.push_back({R::Property,kind,"level-ice-slip",""});
        needs.push_back({R::Property,kind,"level-ice-deformation",""});
        needs.push_back({R::Property,kind,"level-ice-taper",""});
    }
    module.extend("bodies.ray.distant.sheet",needs,[](auto&) {});
    return {true,band,detail,profile,shear,flow,depth16,taper,veil};
}

namespace {
// Scene numbers have no exponent syntax. Preserve tiny signed drifts.
QString number(double v) { return QString::number(v,'f',QLocale::FloatingPointShortest); }

struct Layer {
    bool requested;
    QJsonObject detail{{"actual","omitted"},{"status","unsupported"}};
    std::optional<graph::Observation> sample = {};

    void read(const graph::Provider& rule, graph::Sample& query, double physical) {
        detail["provider"] = QString::fromStdString(rule.name);
        detail["revision"] = QString::fromStdString(rule.revision);
        detail["unit"] = QString::fromStdString(rule.unit);
        detail["bodyRadiusM"] = physical;
        try {
            sample = query.inspect(query.frame.id,rule.name);
            detail["status"] = graph::nameOf(sample->status);
            if (!sample->value.is()) {
                detail["reason"] = QString::fromStdString(sample->value.none);
                return;
            }
            detail["validity"] = QString::fromStdString(sample->validity);
            detail["depth"] = sample->value.number;
            if (sample->value.number == 0) detail["reason"] = "Zero optical depth.";
        } catch (const std::exception& error) {
            detail["reason"] = QString::fromUtf8(error.what());
        }
    }
};

// The sampler regenerates unkept draws at full precision. Only an actual
// kept header authorizes replacing them by the printed catalogue values.
void observe(const QJsonArray& catalogue, const QJsonObject& kept, const QString& id,
             double radiusM, double seconds, Layer& ice, Layer& haze) {
    auto module = frames::world();
    graph::Providers providers;
    frames::registerProviders(providers);
    if (ice.requested) {
        frames::registerCarrier(module,providers);
        frames::registerLift(module,providers);
        frames::registerStock(module,providers);
        frames::registerEpochIce(module,providers);
        frames::registerRegionalIce(module,providers);
        frames::registerSupply(module,providers);
        frames::registerIceOptics(module,providers);
        frames::registerSheet(module,providers);
    }
    if (haze.requested) frames::registerHaze(module,providers);
    QByteArray source;
    const auto append = [&](const QJsonObject& row) {
        source += QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
    };
    if (!kept.isEmpty()) append(kept);
    bool companions = false;
    for (const auto& item : catalogue) {
        auto row = item.toObject();
        row.remove("neighborhood");
        if (row.contains("companion-candidates")) companions = true;
        append(row);
    }
    auto input = graph::fromLines(module,source.toStdString());
    graph::Graph world(module,input.seed,std::move(input.statements),input.kept);
    world.parts.insert("climate");
    if (companions) world.parts.insert("companions");
    const auto host = id.toStdString();
    graph::Sample query(world,providers,{host,{0,0,0},seconds,0});
    const auto& radius = world.get(query.frame,"radius");
    const double physical = radius.number * stars::physics::earthRadius;
    // Graph output has six significant digits. Ray rounds its scaled radius
    // to a whole scene unit. Keep the ratio relative to the physical body.
    if (!frames::column::positive(radius) || !std::isfinite(physical) || !(std::abs(radiusM-physical) <= 1e-5*physical))
        throw std::runtime_error("Unconfirmed physical radius");
    if (ice.requested) {
        ice.read(providers.registered().at("bodies.column-ice-sheet"),query,physical);
        if (ice.sample && ice.sample->value.whole) {
            const auto supply = std::static_pointer_cast<const frames::IceSupply>(
                query.inspect(host,"bodies.column-ice-supply").value.whole);
            if (supply && supply->regional) ice.detail["regional"] = frames::describeRegional(*supply);
        }
    }
    if (haze.requested) haze.read(providers.registered().at("bodies.column-haze"),query,physical);
}

#ifdef QT_GUI_LIB
bool save(const auto& sheet, const QString& path) {
    const auto data = weather::rgbaPixels(sheet);
    const QImage image(reinterpret_cast<const uchar*>(data.constData()),sheet.width,sheet.height,
                       sheet.width*4,QImage::Format_RGBA8888);
    if (image.isNull() || QFileInfo(path).isSymLink()) return false;
    if (QFileInfo::exists(path) && QImage(path,"PNG").convertToFormat(image.format()) == image) return true;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && image.save(&file,"PNG") && file.commit();
}
#endif

QString writeSheet(Layer& ice, const QJsonObject& body, looks::Layers supported, const QString& maps,
                   QJsonObject& record, QStringList& notices) {
    const auto id = body["id"].toString();
    auto& detail = ice.detail;
    const auto omit = [&](const QString& reason) {
        detail["reason"] = reason;
        record["sheet"] = detail;
        notices << id + " atmospheric sheet omitted. " + reason;
        return QString{};
    };
    try {
        if (detail.contains("reason")) return omit(detail["reason"].toString());
        const auto sheet = std::static_pointer_cast<const weather::Sheet>(ice.sample->value.whole);
        if (!sheet) return omit("Missing sheet data.");
        if (sheet->band) detail["band"] = weather::describeBand(*sheet->band);
        detail["radiusRatio"] = sheet->radiusRatio;
        detail["driftRadPerSec"] = sheet->driftRadPerSec;
        detail["phaseRad"] = sheet->phaseRad;
        if (sheet->ascentWind) detail["ascentWind"] = weather::describeWind(*sheet->ascentWind);
        if (sheet->momentum) detail["momentum"] = weather::describeMomentum(*sheet->momentum);
        if (!supported.sheet) return omit("Ray lacks distant picture or sheet support.");
        if (sheet->precision == 16) {
            detail["precision"] = 16;
            if (!supported.depth16) return omit("Ray lacks sheet-depth16 support.");
        }
        if (float(sheet->radiusRatio) <= 1) return omit("Sheet height is below Ray's radius precision.");
        if (maps.isEmpty() || record["actual"] != "map") return omit("No base map available.");
#ifndef QT_GUI_LIB
        return omit("PNG encoder unavailable.");
#else
        if (sheet->pixels.size() != size_t(sheet->width) * sheet->height) return omit("Invalid sheet size.");
        const auto digest = weather::rgbaSha256(*sheet);
        const auto name = "sheet-" + digest + ".png";
        const auto path = QDir(maps).absoluteFilePath(name);
        if (!save(*sheet,path)) return omit("Sheet map write failed.");
        detail["picture"] = name;
        detail["width"] = sheet->width;
        detail["height"] = sheet->height;
        detail["rgbaSha256"] = digest;
        detail["actual"] = "sheet";
        const QJsonArray albedo{0.92,0.95,1};
        detail["albedo"] = albedo;
        notices << id + " atmospheric sheet supplements the existing proxy map. Its albedo is illustrative.";
        QString thickness, fallback;
        // Ray checks the inner edge both before and after rounding each
        // parameter to the single precision used by the shader.
        const auto fits = [](const auto& layer) {
            const double half = layer.thicknessRatio/2;
            const float radius = float(layer.radiusRatio);
            const float inner = radius-float(half), outer = radius+float(half);
            return layer.radiusRatio+half <= 2 && float(layer.radiusRatio-half) > 1 &&
                   inner > 1 && inner < outer && outer <= 2;
        };
        const bool profile = supported.profile && sheet->profile && fits(*sheet->profile);
        if (sheet->flow && (!profile || !supported.flow)) {
            detail["flowReason"] = !supported.flow ? "Ray lacks sheet-flow or its sheet-shear prerequisites." :
                                                     "Profile faces outside Ray's precision.";
            notices << id + " omits shared ice flow. " + detail["flowReason"].toString();
        }
        if ((sheet->upper || body.contains("level-upper-east-wind")) && (!profile || !supported.shear)) {
            detail["shearReason"] = !sheet->profile ? "No four-bin ice profile." :
                                    !supported.profile ? "Ray lacks distant sheet-band or sheet-profile support." :
                                    !profile ? "Profile faces outside Ray's precision." :
                                    "Ray lacks distant sheet-shear support.";
            notices << id + " uses only the lower atmospheric wind. " + detail["shearReason"].toString();
        }
        const double radius = profile ? sheet->profile->radiusRatio : sheet->radiusRatio;
        if (!(sheet->thicknessRatio > 0)) fallback = "No supported width from the ice profile.";
        else if (!supported.band) fallback = "Ray lacks distant sheet-band support.";
        else if (!profile && !fits(*sheet))
            fallback = "Sheet faces outside Ray's supported radius range or precision.";
        if (fallback.isEmpty()) {
            const double width = profile ? sheet->profile->thicknessRatio : sheet->thicknessRatio;
            detail["geometry"] = "band";
            detail["radiusRatio"] = radius;
            detail["thicknessRatio"] = width;
            thickness = " (thickness " + number(width) + ")";
            if (profile) {
                detail["fractions"] = weather::describeFractions(*sheet->profile);
                thickness += " (profile";
                for (double share : sheet->profile->fractions) thickness += " " + number(share);
                thickness += ")";
                if (sheet->upper && supported.shear) {
                    detail["upperDriftRadPerSec"] = sheet->upper->radPerSec;
                    detail["upperPhaseRad"] = sheet->upper->phaseRad;
                    thickness += " (upper-drift " + number(sheet->upper->radPerSec) + ")";
                    if (sheet->flow && supported.flow) {
                        const auto& f = *sheet->flow;
                        detail["flow"] = weather::describeFlow(f);
                        detail["flowCoefficients"] = QJsonArray{f.drift,f.amplitudeA,f.rateA,f.amplitudeB,f.rateB};
                        thickness += " (flow " + number(f.drift) + " " + number(f.amplitudeA) + " "
                            + number(f.rateA) + " " + number(f.amplitudeB) + " " + number(f.rateB) + ")";
                    }
                }
            } else if (supported.profile && sheet->profile) {
                notices << id + " uses a uniform atmospheric band. Profile faces outside Ray's precision.";
            }
            const auto& tile = sheet->detail;
            if (!supported.detail) detail["detailReason"] = "Ray lacks distant sheet-detail support.";
            else {
                const auto hash = weather::rgbaSha256(tile);
                const auto file = "sheet-detail-" + hash + ".png";
                const auto tilePath = QDir(maps).absoluteFilePath(file);
                if (!save(tile,tilePath)) detail["detailReason"] = "Sheet detail map write failed.";
                else {
                    detail["detail"] = QJsonObject{{"width",tile.width},{"height",tile.height},
                                                   {"repeats",tile.repeats},{"rgbaSha256",hash},{"picture",file}};
                    thickness += " (detail \"" + tilePath + "\" " + QString::number(tile.repeats) + ")";
                }
            }
            if (detail.contains("detailReason"))
                notices << id + " uses the coarse atmospheric band. " + detail["detailReason"].toString();
        } else {
            detail["geometry"] = "thin";
            detail["reason"] = fallback;
            notices << id + " uses a thin atmospheric sheet. " + fallback;
        }
        if (sheet->taper) {
            // Both forms must actually reach Ray. A rounded profile edge
            // or a failed tile write can invalidate advertised support.
            QString reason;
            if (!fallback.isEmpty()) reason = fallback;
            else if (!supported.profile) reason = "Ray lacks distant sheet-profile support.";
            else if (!profile) reason = "Profile faces outside Ray's precision.";
            else if (!detail.contains("detail")) reason = detail["detailReason"].toString();
            else if (!supported.taper) reason = "Ray lacks distant sheet-taper support.";
            else if (sheet->upper || sheet->flow) reason = "Ice taper requires a single wind.";
            else {
                detail["taper"] = *sheet->taper;
                thickness += " (taper " + number(*sheet->taper) + ")";
            }
            if (!reason.isEmpty()) {
                detail["taperReason"] = reason;
                notices << id + " omits ice taper. " + reason;
            }
        }
        record["sheet"] = detail;
        return "\n  (sheet \"" + path + "\" (radius " + number(radius) + ") (depth "
            + number(sheet->depth) + ") (drift " + number(sheet->driftRadPerSec) + ") (albedo "
            + number(albedo[0].toDouble()) + " " + number(albedo[1].toDouble()) + " " + number(albedo[2].toDouble()) + ")"
            + (sheet->precision == 16 ? " (precision 16)" : "") + thickness + ")";
#endif
    } catch (const std::exception& error) {
        return omit(QString::fromUtf8(error.what()));
    }
}

QString writeVeil(Layer& haze, const QString& id, bool supported, QJsonObject& record, QStringList& notices) {
    auto& detail = haze.detail;
    const auto omit = [&](const QString& reason) {
        detail["reason"] = reason;
        record["veil"] = detail;
        notices << id + " atmospheric veil omitted. " + reason;
        return QString{};
    };
    if (detail.contains("reason")) return omit(detail["reason"].toString());
    const auto layer = std::static_pointer_cast<const frames::Haze>(haze.sample->value.whole);
    if (!layer) return omit("Missing haze data.");
    const double inner = (layer->referenceM + layer->baseM) / layer->bodyRadiusM;
    const double outer = (layer->referenceM + layer->topM) / layer->bodyRadiusM;
    const double depth = haze.sample->value.number;
    const auto evidence = frames::describeHaze(*layer);
    detail["haze"] = evidence;
    detail["albedo"] = evidence["albedo"];
    detail["innerRatio"] = inner;
    detail["outerRatio"] = outer;
    if (!supported) return omit("Ray lacks distant veil support.");
    if (!(inner >= 1 && inner < outer && outer <= 2 && float(inner) < float(outer)))
        return omit("Veil edges outside Ray's supported radius range or precision.");
    if (!(depth <= 100 && float(depth) > 0))
        return omit("Veil depth outside Ray's supported range or precision.");
    // Only the sheet actually delivered to Ray constrains the veil. Compare
    // its outer face in scene precision and again after shader conversion.
    const auto sheet = record.value("sheet").toObject();
    if (sheet["actual"] == "sheet") {
        const double radius = sheet["radiusRatio"].toDouble();
        const double half = sheet["thicknessRatio"].toDouble()/2;
        if (inner < radius + half || float(inner) < float(radius) + float(half))
            return omit("Veil must lie outside the atmospheric sheet.");
    }
    detail["actual"] = "veil";
    record["veil"] = detail;
    const auto& rgb = layer->albedo;
    return "\n  (veil (inner " + number(inner) + ") (outer " + number(outer) + ") (depth " + number(depth)
        + ") (albedo " + number(rgb[0]) + " " + number(rgb[1]) + " " + number(rgb[2]) + "))";
}
} // namespace

QString looks::layers(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
                      double radiusM, std::optional<double> epoch, Layers supported, const QString& maps,
                      QJsonObject& record, QStringList& notices) {
    Layer ice{body.contains("level-ice-extinction") || body.contains("level-east-wind") || body.contains("level-wind-source") ||
              body.contains("level-ice-retained") || body.contains("level-ice-particles") ||
              body.contains("level-ice-source") || body.contains("level-ice-latitude") || body.contains("level-upper-east-wind") ||
              body.contains("level-ice-slip") || body.contains("level-ice-deformation") ||
              body.contains("level-ice-taper")};
    Layer haze{false};
    for (auto it = body.begin(); it != body.end(); ++it)
        if (it.key().startsWith("level-haze-")) haze.requested = true;
    if (!ice.requested && !haze.requested) return {};
    const auto id = body["id"].toString();
    if (epoch) ice.detail["epochSeconds"] = haze.detail["epochSeconds"] = *epoch;
    try {
        if (body["radius"].toObject()["unit"] != "earth") throw std::runtime_error("Unknown radius unit.");
        observe(catalogue,kept,id,radiusM,epoch.value_or(0),ice,haze);
    } catch (const std::exception& error) {
        ice.detail["reason"] = haze.detail["reason"] = QString::fromUtf8(error.what());
    }
    QString text;
    if (ice.requested) text += writeSheet(ice,body,supported,maps,record,notices);
    if (haze.requested) text += writeVeil(haze,id,supported.veil,record,notices);
    return text;
}
