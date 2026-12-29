#pragma once
#include "supply.h"
#include <QJsonArray>
#include <QJsonObject>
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
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-east-wind","m/s"});
        needs.push_back({R::Property,kind,"level-upper-east-wind","m/s"});
        needs.push_back({R::Property,kind,"radius","earth"});
        needs.push_back({R::Property,kind,"day","hour"});
    }
    for (const auto& [key,unit] : std::map<std::string,std::string>{{"ice-supply","kg/m2"},{"ice-optics",""}}) {
        const auto* source = providers.find("bodies.column-"+key);
        if (!source || source->unit != unit || (source->kinds & hosts) != hosts)
            throw std::invalid_argument("Suspended sheet requires compatible bodies.column-"+key);
    }
    module.extend("bodies.atmosphere.ice-sheet",needs,[](auto&){});
    providers.add({"bodies.column-ice-sheet","",hosts,[](Sample& s, Entry& e) -> Observation {
        const auto& optics = s.inspect(e.id,"bodies.column-ice-optics");
        if (!optics.value.is()) return optics;
        if (optics.value.number == 0) {
            Observation clear = 0.;
            clear.validity = optics.validity;
            clear.resolutionM = optics.resolutionM;
            return clear;
        }
        const auto& source = s.inspect(e.id,"bodies.column-ice-supply");
        if (!source.value.whole) return Observation::absent(Status::Unsupported,"Missing ice supply");
        const auto supply = std::static_pointer_cast<const IceSupply>(source.value.whole);
        const auto& low = supply->parcel;
        const double referenceM = supply->referenceM;
        const bool seasonal = bool(supply->band);
        std::optional<weather::Sheet::Band> band;
        if (seasonal) band = {supply->band->latitudeDeg,supply->band->step,low.iceKgM2};
        const auto& wind = s.graph.get(e,"level-east-wind");
        if (!column::scalar(wind) || wind.origin != graph::Origin::Stated)
            return graph::Value::nothing("Need stated level-east-wind, including zero for still gas");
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
        const bool upper = e.stated.contains("level-upper-east-wind") || e.given.contains("level-upper-east-wind");
        if (upper && field->profile) {
            const auto& speed = s.graph.get(e,"level-upper-east-wind");
            if (!column::scalar(speed) || speed.origin != graph::Origin::Stated)
                return graph::Value::nothing("Need stated level-upper-east-wind");
            const double rate = speed.number/windRadiusM;
            const double phase = std::remainder(s.point.seconds*rate,2*stars::physics::pi);
            if (!(std::abs(rate) <= 1 && std::isfinite(phase)))
                return Observation::absent(Status::Unsupported,"Unsupported upper sheet speed or epoch");
            field->upper = {rate,phase};
        }
        const auto& day = s.graph.get(e,"day");
        const double spin = column::positive(day) ? 2*stars::physics::pi/(3600*day.number) : 0;
        const double bands = weather::pattern::bandCount(windRadiusM,spin,std::abs(wind.number));
        const auto key = graph::keyed(e.seed,"bodies.column-ice-sheet/1/"+e.id);
        field->band = band;
        const auto latitude = band ? std::optional<int>(band->latitudeDeg) : std::nullopt;
        if (!weather::distribute(*field,key,bands,optics.value.number,latitude) || field->depth > 100)
            return Observation::absent(Status::Unsupported,"Sheet peak optical depth outside (0,100]");
        std::optional<double> angularWidth;
        if (seasonal && field->thicknessRatio > 0)
            angularWidth = seasonalWidth(*supply->band);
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
                           "wind at the bulk equator. "
                           "Detail pitch uses the year's resolved slabs. No local cloud forecast.";
        } else out.validity = "Coarse peak vertical optical depth. Lesser retained ice trial spread over a sphere at "
                       "its ice centroid. Illustrative structure in the rotating body frame.";
        if (field->upper)
            out.validity += " Two winds at a common reference radius. Upper wind applies to the top two bins. "
                            "The coarse peak bounds their combined column.";
        else if (upper)
            out.validity += " No four-bin profile. Only the lower wind applies.";
        else out.validity += " Rigid drift.";
        out.validity += " " + optics.validity;
        if (field->thicknessRatio > 0)
            out.validity += " Uniform slab from the ice variance, bounded by the ascent. Illustrative detail can double local depth.";
        else if (width > 0)
            out.validity += " Thin sheet, slab faces outside the supported radius range.";
        else
            out.validity += " Thin sheet, vertical spread unresolved.";
        if (field->profile)
            out.validity += " Optional four-bin profile integrates ice linearly between pressure samples.";
        return out;
    },false,false,"7","Peak visible ice optical depth of the coarse mask before drift"});
}
} // namespace frames
