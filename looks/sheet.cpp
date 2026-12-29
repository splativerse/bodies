#include "sheet.h"
#include "../sample/lift.h"
#include "../sample/stock.h"
#include "../sample/sheet.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#ifdef QT_GUI_LIB
#include <QImage>
#include <QSaveFile>
#endif

looks::Sheets looks::registerSheet(graph::Module& module) {
    std::vector<std::string> forms{"light","picture","sheet"};
    if (!module.supports("ray","distant",forms)) return Sheets::Unsupported;
    const bool band = module.supports("ray","distant",{"sheet-band"});
    if (band) forms.emplace_back("sheet-band");
    const bool detail = band && module.supports("ray","distant",{"sheet-detail"});
    if (detail) forms.emplace_back("sheet-detail");
    using R = graph::Requirement;
    std::vector<R> needs{{R::Capability,"ray","distant",{},forms}};
    for (auto kind : {"planet", "moon"}) {
        needs.push_back({R::Property,kind,"radius","earth"});
        needs.push_back({R::Property,kind,"level-ice-latitude","degree"});
        needs.push_back({R::Property,kind,"level-ice-extinction","m2/kg"});
        needs.push_back({R::Property,kind,"level-east-wind","m/s"});
    }
    module.extend("bodies.ray.distant.sheet",needs,[](auto&) {});
    if (detail) return Sheets::Detail;
    return band ? Sheets::Band : Sheets::Thin;
}

namespace {
// The sampler regenerates unkept draws at full precision. Only an actual
// kept header authorizes replacing them by the printed catalogue values.
graph::Observation observe(const QJsonArray& catalogue, const QJsonObject& kept, const QString& id,
                           double radiusM, double seconds, QJsonObject& detail) {
    auto module = frames::world();
    graph::Providers providers;
    frames::registerProviders(providers);
    frames::registerLift(module,providers);
    frames::registerStock(module,providers);
    frames::registerEpochIce(module,providers);
    frames::registerSheet(module,providers);
    const auto& rule = providers.registered().at("bodies.column-ice-sheet");
    detail["provider"] = QString::fromStdString(rule.name);
    detail["revision"] = QString::fromStdString(rule.revision);
    detail["unit"] = QString::fromStdString(rule.unit);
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
    detail["bodyRadiusM"] = physical;
    return query.inspect(host,rule.name);
}

#ifdef QT_GUI_LIB
bool save(const auto& sheet, const QString& path) {
    const QImage scalar(sheet.pixels.data(),sheet.width,sheet.height,sheet.width,QImage::Format_Grayscale8);
    const auto image = scalar.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull() || QFileInfo(path).isSymLink()) return false;
    if (QFileInfo::exists(path) && QImage(path,"PNG").convertToFormat(image.format()) == image) return true;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && image.save(&file,"PNG") && file.commit();
}
#endif
} // namespace

QString looks::sheet(const QJsonArray& catalogue, const QJsonObject& kept, const QJsonObject& body,
                     double radiusM, std::optional<double> epoch, Sheets supported, const QString& maps,
                     QJsonObject& record, QStringList& notices) {
    const auto id = body["id"].toString();
    QJsonObject detail{{"actual","omitted"},{"status","unsupported"}};
    if (epoch) detail["epochSeconds"] = *epoch;
    const auto omit = [&](const QString& reason) {
        detail["reason"] = reason;
        record["sheet"] = detail;
        notices << id + " atmospheric sheet omitted. " + reason;
        return QString{};
    };
    try {
        if (body["radius"].toObject()["unit"] != "earth") return omit("Unknown radius unit.");
        auto result = observe(catalogue,kept,id,radiusM,epoch.value_or(0),detail);
        detail["status"] = graph::nameOf(result.status);
        if (!result.value.is()) return omit(QString::fromStdString(result.value.none));
        detail["validity"] = QString::fromStdString(result.validity);
        detail["depth"] = result.value.number;
        if (result.value.number == 0) return omit("Zero optical depth.");
        const auto sheet = std::static_pointer_cast<const weather::Sheet>(result.value.whole);
        if (!sheet) return omit("Missing sheet data.");
        if (sheet->band) detail["band"] = weather::describeBand(*sheet->band);
        detail["radiusRatio"] = sheet->radiusRatio;
        detail["driftRadPerSec"] = sheet->driftRadPerSec;
        detail["phaseRad"] = sheet->phaseRad;
        if (supported == Sheets::Unsupported) return omit("Ray lacks distant picture or sheet support.");
        if (float(sheet->radiusRatio) <= 1) return omit("Sheet height is below Ray's radius precision.");
        if (maps.isEmpty() || record["actual"] != "map") return omit("No base map available.");
#ifndef QT_GUI_LIB
        return omit("PNG encoder unavailable.");
#else
        if (sheet->pixels.size() != sheet->width * sheet->height) return omit("Invalid sheet size.");
        const auto digest = weather::rgbaSha256(*sheet);
        const auto name = "sheet-" + digest + ".png";
        const auto path = QDir(maps).absoluteFilePath(name);
        if (!save(*sheet,path)) return omit("Sheet map write failed.");
        detail["picture"] = name;
        detail["width"] = sheet->width;
        detail["height"] = sheet->height;
        detail["rgbaSha256"] = digest;
        detail["actual"] = "sheet";
        notices << id + " atmospheric sheet supplements the existing proxy map. Its albedo is illustrative.";
        // Scene numbers have no exponent syntax. Preserve tiny signed drifts.
        const auto number = [](double v) { return QString::number(v,'f',QLocale::FloatingPointShortest); };
        QString thickness, fallback;
        // Ray checks the inner edge both before and after rounding each
        // parameter to the single precision used by the shader.
        const double half = sheet->thicknessRatio/2;
        const float radius = float(sheet->radiusRatio);
        const float inner = radius-float(half), outer = radius+float(half);
        if (!(sheet->thicknessRatio > 0)) fallback = "No supported width from the ice profile.";
        else if (supported == Sheets::Thin) fallback = "Ray lacks distant sheet-band support.";
        else if (!(float(sheet->radiusRatio-half) > 1 && inner > 1 && inner < outer && outer <= 2))
            fallback = "Sheet faces outside Ray's supported radius range or precision.";
        if (fallback.isEmpty()) {
            detail["geometry"] = "band";
            detail["thicknessRatio"] = sheet->thicknessRatio;
            thickness = " (thickness " + number(sheet->thicknessRatio) + ")";
            const auto& tile = sheet->detail;
            if (supported != Sheets::Detail) detail["detailReason"] = "Ray lacks distant sheet-detail support.";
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
        record["sheet"] = detail;
        return "\n  (sheet \"" + path + "\" (radius " + number(sheet->radiusRatio) + ") (depth "
            + number(sheet->depth) + ") (drift " + number(sheet->driftRadPerSec) + ") (albedo 0.92 0.95 1)"
            + thickness + ")";
#endif
    } catch (const std::exception& error) {
        return omit(QString::fromUtf8(error.what()));
    }
}
