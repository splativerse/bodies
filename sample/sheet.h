#pragma once
#include "epoch_ice.h"
#include <QJsonArray>
#include <QJsonObject>
#include "../modules/weather/stock.h"
#include "../modules/weather/sheet.h"
#include <QCryptographicHash>
#include <QString>

namespace weather {
inline QJsonObject describeBand(const Sheet::Band& band) {
    return {{"latitudeDeg",band.latitudeDeg},{"step",band.step},{"iceKgM2",band.iceKgM2}};
}

inline QJsonArray describeFractions(const OpticalProfile& profile) {
    QJsonArray out;
    for (double share : profile.fractions) out.append(share);
    return out;
}

inline QString rgbaSha256(const auto& sheet) {
    QByteArray pixels(4*int(sheet.pixels.size()),Qt::Uninitialized);
    auto* dest = pixels.data();
    for (const auto value : sheet.pixels) {
        for (int c = 0; c < 3; ++c) *dest++ = char(value);
        *dest++ = char(255);
    }
    return QString::fromLatin1(QCryptographicHash::hash(pixels,QCryptographicHash::Sha256).toHex());
}
} // namespace weather

namespace frames {
// Changing the repeat count at a season boundary would move every wisp
// even in still air. Use the mean angular thickness of the resolved slabs
// in this same orbital solution. Rejected and thin steps supply no width.
inline double seasonalWidth(const EpochIce& trial) {
    double total = 0;
    int count = 0;
    // Sum in calendar order at every epoch, reusing the current ascent.
    for (int step = 0; step < int(trial.season.starts.size()); ++step) {
        std::string reason;
        const auto parcel = step == trial.step ? std::optional{trial.parcel} :
                                                 weather::seasonalIce(trial.season,step,reason);
        if (parcel && parcel->slabM > 0) {
            total += parcel->slabM/(trial.season.radiusM + parcel->centroidM);
            ++count;
        }
    }
    return total/count; // The current step always supplies a resolved width.
}

inline void registerSheet(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    using R = graph::Requirement;
    const auto* zonal = providers.find("bodies.column-band-ice");
    if (!zonal || zonal->unit != "kg/m2" || !(zonal->kinds & stars::Planet))
        throw std::invalid_argument("Seasonal sheet requires a compatible band inventory");
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-ice-latitude","degree"});
        needs.push_back({R::Property,kind,"level-ice-extinction","m2/kg"});
        needs.push_back({R::Property,kind,"level-east-wind","m/s"});
        needs.push_back({R::Property,kind,"radius","earth"});
        needs.push_back({R::Property,kind,"day","hour"});
    }
    for (const auto& [key,unit] : std::map<std::string,std::string>{{"ice-stock","kg/m2"},{"radius","m"}}) {
        const auto* source = providers.find("bodies.column-"+key);
        if (!source || source->unit != unit || (source->kinds & hosts) != hosts)
            throw std::invalid_argument("Suspended sheet requires compatible bodies.column-"+key);
    }
    module.extend("bodies.atmosphere.ice-sheet",needs,[](auto&){});
    providers.add({"bodies.column-ice-sheet","",hosts,[](Sample& s, Entry& e) -> Observation {
        const bool seasonal = e.stated.contains("level-ice-latitude") || e.given.contains("level-ice-latitude");
        const auto& source = s.inspect(e.id,seasonal ? "bodies.column-band-ice" : "bodies.column-ice-stock");
        if (!source.value.is()) return source;
        if (!source.value.whole) return Observation::absent(Status::Unsupported,"Missing ice inventory");
        std::optional<weather::Sheet::Band> band;
        weather::Parcel low{};
        double referenceM = 0;
        if (seasonal) {
            const auto trial = std::static_pointer_cast<const EpochIce>(source.value.whole);
            low = trial->parcel;
            referenceM = trial->season.radiusM;
            band = {trial->latitudeDeg,trial->step,low.iceKgM2};
        } else {
            const auto cases = std::static_pointer_cast<const weather::Stock>(source.value.whole);
            low = cases->front();
            if (!(low.iceKgM2 > 0) && cases->back().iceKgM2 > 0)
                return graph::Value::nothing("Only one trial produced ice. No common stock to distribute.");
        }
        if (low.iceKgM2 == 0) {
            Observation clear = 0.;
            clear.validity = seasonal ? "The selected ascent produced no suspended ice." :
                                        "Neither trial produced suspended ice. Other absorbers are independent.";
            return clear;
        }
        const auto& extinction = s.graph.get(e,"level-ice-extinction");
        if (!column::scalar(extinction) || extinction.origin != graph::Origin::Stated || extinction.number < 0)
            return graph::Value::nothing("Need stated level-ice-extinction");
        if (extinction.number == 0) {
            Observation clear = 0.;
            clear.validity = "Stated zero mass extinction for suspended ice.";
            return clear;
        }
        const auto& wind = s.graph.get(e,"level-east-wind");
        if (!column::scalar(wind) || wind.origin != graph::Origin::Stated)
            return graph::Value::nothing("Need stated level-east-wind, including zero for still gas");
        if (!seasonal) {
            const auto& radius = s.inspect(e.id,"bodies.column-radius").value;
            if (column::positive(radius)) referenceM = radius.number;
        }
        const auto& bulk = s.graph.get(e,"radius");
        if (!(referenceM > 0) || !column::positive(bulk))
            return graph::Value::nothing("Need the pressure and bulk radii");
        const double r = referenceM + low.centroidM;
        auto field = std::make_shared<weather::Sheet>();
        const double bodyRadiusM = bulk.number*stars::physics::earthRadius;
        field->radiusRatio = r/bodyRadiusM;
        const double width = low.slabM/bodyRadiusM;
        if (width > 0 && field->radiusRatio-width/2 > 1 && field->radiusRatio+width/2 <= 2) {
            field->thicknessRatio = width;
            field->profile = weather::opticalProfile(low,referenceM,bodyRadiusM);
        }
        // The seasonal centroid can change at each step. Applying its
        // current angular speed to all elapsed time would jump in longitude.
        const double windRadiusM = seasonal ? bodyRadiusM : r;
        field->driftRadPerSec = wind.number/windRadiusM;
        field->phaseRad = std::remainder(s.point.seconds*field->driftRadPerSec,2*stars::physics::pi);
        if (!(field->radiusRatio > 1 && field->radiusRatio <= 2 && std::abs(field->driftRadPerSec) <= 1 &&
              std::isfinite(field->phaseRad)))
            return Observation::absent(Status::Unsupported,"Unsupported sheet radius, speed or epoch");
        const auto& day = s.graph.get(e,"day");
        const double spin = column::positive(day) ? 2*stars::physics::pi/(3600*day.number) : 0;
        const double bands = weather::pattern::bandCount(windRadiusM,spin,std::abs(wind.number));
        const auto key = graph::keyed(e.seed,"bodies.column-ice-sheet/1/"+e.id);
        field->band = band;
        const auto latitude = band ? std::optional<int>(band->latitudeDeg) : std::nullopt;
        if (!weather::distribute(*field,key,bands,low.iceKgM2*extinction.number,latitude) || field->depth > 100)
            return Observation::absent(Status::Unsupported,"Sheet peak optical depth outside (0,100]");
        std::optional<double> angularWidth;
        if (seasonal && field->thicknessRatio > 0)
            angularWidth = seasonalWidth(*std::static_pointer_cast<const EpochIce>(source.value.whole));
        weather::addDetail(*field,graph::keyed(e.seed,"bodies.column-ice-sheet/detail/1/"+e.id),angularWidth);
        const auto direction = radialSite(s,e);
        if (direction.value.is()) {
            field->probeLatitudeDeg = direction.value.list[0];
            field->probeLongitudeDeg = direction.value.list[1];
        }
        Observation out = field->depth;
        out.value.whole = field;
        if (band) {
            out.resolutionM = source.resolutionM;
            out.validity = "Coarse peak optical depth for one seasonal band. Hypothetical sea-level ascent, "
                           "full retention, stated extinction and rigid wind at the bulk equator. "
                           "Detail pitch uses the year's resolved slabs. No local cloud forecast.";
        } else out.validity = "Coarse peak vertical optical depth. Lesser retained ice trial spread over a sphere at "
                       "its ice centroid. Illustrative structure, rigid drift in the rotating body frame.";
        if (field->thicknessRatio > 0)
            out.validity += " Uniform slab from the ice variance, bounded by the ascent. Illustrative detail can double local depth.";
        else if (width > 0)
            out.validity += " Thin sheet, slab faces outside the supported radius range.";
        else
            out.validity += " Thin sheet, vertical spread unresolved.";
        if (field->profile)
            out.validity += " Optional four-bin profile integrates ice linearly between pressure samples.";
        return out;
    },false,false,"5","Visible ice optical depth at the crest of the drifting field"});
}
} // namespace frames
