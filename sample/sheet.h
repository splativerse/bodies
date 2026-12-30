#pragma once
#include "supply.h"
#include <QJsonArray>
#include <QJsonObject>
#include "sheet_patterns.h"
#include <QCryptographicHash>
#include <QString>

namespace weather {
inline QJsonObject describeFlow(const Flow& f) {
    return {{"phaseRad",f.phaseRad},{"sineRad",f.sineRad},{"cosineRad",f.cosineRad}};
}

inline QJsonObject describeMomentum(const Momentum& m) {
    return {{"slip",m.slip},{"spinRadPerSec",m.spinRadPerSec},{"lowerRadiusM",m.lowerRadiusM},
            {"upperRadiusM",m.upperRadiusM},{"profiles",m.profiles}};
}

inline QJsonObject describeWind(const AscentWind& w) {
    return {{"method","ascent"},{"spinRadPerSec",w.spinRadPerSec},{"referenceRadiusM",w.referenceRadiusM},
            {"centroidRadiusM",w.centroidRadiusM},{"driftRadiusM",w.driftRadiusM},{"speedRadiusM",w.speedRadiusM},
            {"profiles",w.profiles},{"speedMps",w.speedMps()}};
}

inline QJsonObject describeBand(const Sheet::Band& band) {
    return {{"latitudeDeg",band.latitudeDeg},{"step",band.step},{"iceKgM2",band.iceKgM2}};
}

inline QJsonArray describeFractions(const OpticalProfile& profile) {
    QJsonArray out;
    for (double share : profile.fractions) out.append(share);
    return out;
}

inline QByteArray rgbaPixels(const auto& sheet) {
    QByteArray pixels(4*int(sheet.pixels.size()),Qt::Uninitialized);
    auto* dest = pixels.data();
    for (const auto value : sheet.pixels) {
        // The red channel remains the high byte for preview tools.
        const auto high = sheet.precision == 16 ? value >> 8 : value;
        *dest++ = char(high);
        *dest++ = char(value & 255);
        *dest++ = char(high);
        *dest++ = char(255);
    }
    return pixels;
}

inline QString rgbaSha256(const auto& sheet) {
    return QString::fromLatin1(QCryptographicHash::hash(rgbaPixels(sheet),QCryptographicHash::Sha256).toHex());
}
} // namespace weather

namespace frames {
inline QJsonObject describeRegional(const IceSupply& supply) {
    return {{"step",supply.regional->epoch.step},{"available",supply.budget.available},
            {"areaFraction",supply.budget.areaFraction},{"centroidM",supply.budget.centroidM}};
}

// Keep the pitch independent of which date is inspected first. The
// current budget already includes every lift in the selected step.
inline std::optional<double> regionalWidth(const IceSupply& supply, weather::IceMoment& ice) {
    const auto& field = *supply.regional;
    double total = 0;
    int count = 0;
    for (int step = 0; step < int(climate::ParcelYear{}.size()); ++step) {
        const auto budget = step == field.epoch.step ? supply.budget :
            weather::budget(weather::regionalIce(field.seasons,step));
        ice.include(budget.areaFraction*budget.meanKgM2,budget.centroidM);
        if (budget.slabM > 0 && budget.centroidM > budget.slabM/2) {
            total += budget.slabM/(supply.referenceM + budget.centroidM);
            ++count;
        }
    }
    if (!count) return std::nullopt;
    return total/count;
}

// Changing the repeat count at a season boundary would move every wisp
// even in still air. Use the mean angular thickness of the resolved slabs
// in this same orbital solution. Rejected and thin steps supply no width.
inline std::optional<double> seasonalWidth(const EpochIce& trial, std::optional<weather::Momentum>& momentum,
                                           weather::IceMoment& ice) {
    double total = 0;
    int count = 0;
    // Sum in calendar order at every epoch, reusing the current ascent.
    for (int step = 0; step < int(trial.season.starts.size()); ++step) {
        std::string reason;
        const auto parcel = step == trial.step ? std::optional{trial.parcel} :
                                                 weather::seasonalIce(trial.season,step,reason);
        if (parcel) ice.include(parcel->iceKgM2,parcel->centroidM);
        if (parcel && parcel->slabM > 0) {
            total += parcel->slabM/(trial.season.radiusM + parcel->centroidM);
            ++count;
            // The two speeds must also stay fixed across season boundaries.
            if (momentum) {
                const double radius = trial.season.radiusM;
                if (const auto profile = weather::opticalProfile(*parcel,radius,radius))
                    momentum->include(*profile,radius);
            }
        }
    }
    if (!count) return std::nullopt;
    return total/count;
}

inline void registerSheet(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
        needs.push_back({R::Property,kind,"level-east-wind","m/s"});
        needs.push_back({R::Property,kind,"level-wind-source",""});
        needs.push_back({R::Property,kind,"level-upper-east-wind","m/s"});
        needs.push_back({R::Property,kind,"level-ice-slip",""});
        needs.push_back({R::Property,kind,"level-ice-deformation",""});
        needs.push_back({R::Property,kind,"level-ice-taper",""});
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
        const bool regional = bool(supply->regional);
        const bool seasonal = regional || supply->band;
        std::optional<weather::Sheet::Band> band;
        if (supply->band) band = {supply->band->latitudeDeg,supply->band->step,low.iceKgM2};
        const bool ascent = e.stated.contains("level-wind-source") || e.given.contains("level-wind-source");
        double speedMps = 0;
        if (ascent) {
            const auto& choice = s.graph.get(e,"level-wind-source");
            if (choice.origin != graph::Origin::Stated || choice.text != "ascent")
                return Observation::absent(Status::Unsupported,"Choose ascent for level-wind-source");
            if (e.stated.contains("level-east-wind") || e.given.contains("level-east-wind"))
                return Observation::absent(Status::Unsupported,"Choose level-wind-source or level-east-wind");
        } else {
            const auto& wind = s.graph.get(e,"level-east-wind");
            if (!column::scalar(wind) || wind.origin != graph::Origin::Stated)
                return graph::Value::nothing("Need stated level-east-wind, including zero for still gas");
            speedMps = wind.number;
        }
        const auto& bulk = s.graph.get(e,"radius");
        if (!(referenceM > 0) || !column::positive(bulk))
            return graph::Value::nothing("Need the pressure and bulk radii");
        const double r = referenceM + (regional ? supply->budget.centroidM : low.centroidM);
        auto field = std::make_shared<weather::Sheet>();
        const double bodyRadiusM = bulk.number*stars::physics::earthRadius;
        field->radiusRatio = r/bodyRadiusM;
        const double width = (regional ? supply->budget.slabM : low.slabM)/bodyRadiusM;
        if (width > 0 && field->radiusRatio-width/2 > 1 && field->radiusRatio+width/2 <= 2) {
            field->thicknessRatio = width;
            if (!regional) field->profile = weather::opticalProfile(low,referenceM,bodyRadiusM);
        }
        // The seasonal centroid can change at each step. Applying its
        // current angular speed to all elapsed time would jump in longitude.
        const double windRadiusM = seasonal ? bodyRadiusM : r;
        const bool upper = e.stated.contains("level-upper-east-wind") || e.given.contains("level-upper-east-wind");
        const bool slip = e.stated.contains("level-ice-slip") || e.given.contains("level-ice-slip");
        const bool deform = e.stated.contains("level-ice-deformation") || e.given.contains("level-ice-deformation");
        if (e.stated.contains("level-ice-taper") || e.given.contains("level-ice-taper")) {
            if (!field->profile)
                return Observation::absent(Status::Unsupported,"Need a resolved four-bin ice profile for level-ice-taper");
            if (upper || slip || deform)
                return Observation::absent(Status::Unsupported,"level-ice-taper requires one wind without slip or deformation");
            const auto& amount = s.graph.get(e,"level-ice-taper");
            if (!column::scalar(amount) || amount.origin != graph::Origin::Stated || amount.number < 0 || amount.number > .75)
                return graph::Value::nothing("Need stated level-ice-taper between zero and 0.75");
            field->taper = amount.number;
        }
        if (regional && (upper || slip))
            return Observation::absent(Status::Unsupported,"Regional ice has one common wind and no separate upper profile");
        const auto& day = s.graph.get(e,"day");
        const double spin = column::positive(day) ? 2*stars::physics::pi/(3600*day.number) : 0;
        if (slip) {
            if (upper)
                return Observation::absent(Status::Unsupported,"Choose level-ice-slip or level-upper-east-wind");
            if (!field->profile)
                return Observation::absent(Status::Unsupported,"Need a resolved four-bin ice profile for level-ice-slip");
            if (!(spin > 0 && std::isfinite(spin)))
                return graph::Value::nothing("Need a resolved positive spin period for level-ice-slip");
            const auto& fraction = s.graph.get(e,"level-ice-slip");
            if (!column::scalar(fraction) || fraction.origin != graph::Origin::Stated ||
                fraction.number < 0 || fraction.number > 1)
                return graph::Value::nothing("Need stated level-ice-slip between zero and one");
            field->momentum = {fraction.number,spin};
            if (!seasonal) field->momentum->include(*field->profile,bodyRadiusM);
        }
        std::optional<double> angularWidth;
        weather::IceMoment iceYear;
        if (seasonal && (field->thicknessRatio > 0 || ascent)) {
            const auto pitch = regional ? regionalWidth(*supply,iceYear) :
                                           seasonalWidth(*supply->band,field->momentum,iceYear);
            if (field->thicknessRatio > 0) angularWidth = pitch;
        }
        if (ascent) {
            if (!(spin > 0 && std::isfinite(spin)))
                return graph::Value::nothing("Need a positive spin period for ascent wind");
            if (!seasonal) iceYear.include(low.iceKgM2,low.centroidM);
            if (!(iceYear.mass > 0 && iceYear.moment > 0))
                return Observation::absent(Status::Unsupported,"Need ice above the pressure reference for ascent wind");
            const double centroid = referenceM + iceYear.moment/iceYear.mass;
            // With slip, the second lift starts where the first ends.
            // Keep the speed conversion unchanged for explicit replay.
            const double end = field->momentum ? field->momentum->lowerRadiusM : centroid;
            if (!(end > referenceM))
                return Observation::absent(Status::Unsupported,"Need a drift radius above the pressure reference");
            field->ascentWind = {spin,referenceM,centroid,end,windRadiusM,iceYear.profiles};
            speedMps = field->ascentWind->speedMps();
            if (!(centroid > referenceM && speedMps < 0))
                return Observation::absent(Status::Unsupported,"Unresolved ascent wind");
        }
        field->driftRadPerSec = speedMps/windRadiusM;
        field->phaseRad = std::remainder(s.point.seconds*field->driftRadPerSec,2*stars::physics::pi);
        if (!(field->radiusRatio > 1 && field->radiusRatio <= 2 && std::abs(field->driftRadPerSec) <= 1 &&
              std::isfinite(field->phaseRad)))
            return Observation::absent(Status::Unsupported,"Unsupported sheet radius, speed or epoch");
        if ((upper || slip) && field->profile) {
            double rate;
            if (field->momentum) {
                const auto& m = *field->momentum;
                if (!(m.profiles > 0 && m.upperRadiusM > m.lowerRadiusM && m.lowerRadiusM > 0))
                    return Observation::absent(Status::Unsupported,"Unresolved separation of ice profile halves");
                rate = m.upperRate(field->driftRadPerSec);
            } else {
                const auto& speed = s.graph.get(e,"level-upper-east-wind");
                if (!column::scalar(speed) || speed.origin != graph::Origin::Stated)
                    return graph::Value::nothing("Need stated level-upper-east-wind");
                rate = speed.number/windRadiusM;
            }
            const double phase = std::remainder(s.point.seconds*rate,2*stars::physics::pi);
            if (!(std::abs(rate) <= 1 && std::isfinite(phase)))
                return Observation::absent(Status::Unsupported,"Unsupported upper sheet speed or epoch");
            field->upper = {rate,phase};
        }
        if (deform) {
            if (!field->profile)
                return Observation::absent(Status::Unsupported,"Need a four-bin ice profile for level-ice-deformation");
            if (!field->upper)
                return graph::Value::nothing("Need level-upper-east-wind or level-ice-slip for level-ice-deformation");
            const auto& amount = s.graph.get(e,"level-ice-deformation");
            if (!column::scalar(amount) || amount.origin != graph::Origin::Stated || amount.number < 0 || amount.number > 1)
                return graph::Value::nothing("Need stated level-ice-deformation between zero and one");
            field->flow = weather::flowAt(field->driftRadPerSec,field->upper->radPerSec,amount.number,s.point.seconds);
            if (!field->flow) return Observation::absent(Status::Unsupported,"Unsupported flow epoch");
        }
        const double bands = weather::pattern::bandCount(windRadiusM,spin,std::abs(speedMps));
        const auto key = graph::keyed(e.seed,"bodies.column-ice-sheet/1/"+e.id);
        field->band = band;
        const auto latitude = band ? std::optional<int>(band->latitudeDeg) : std::nullopt;
        bool distributed;
        if (regional) {
            const auto ice = std::static_pointer_cast<const weather::IceOptics>(optics.value.whole);
            weather::RegionalDepths means;
            const auto& zones = supply->regional->zones;
            static_assert(std::tuple_size_v<weather::RegionalDepths> == climate::Climate::places);
            for (size_t i=0; i<zones.size(); ++i)
                if (zones[i].parcel) means[i] = zones[i].parcel->iceKgM2*ice->extinctionM2Kg;
            distributed = patterns::regional(*field,key,bands,means);
        } else distributed = weather::distribute(*field,key,bands,optics.value.number,latitude);
        if (!distributed || field->depth > 100)
            return Observation::absent(Status::Unsupported,"Sheet peak optical depth outside (0,100]");
        const auto detailKey = graph::keyed(e.seed,"bodies.column-ice-sheet/detail/1/"+e.id);
        if (regional) patterns::detail(*field,detailKey,angularWidth);
        else weather::addDetail(*field,detailKey,angularWidth);
        if (field->taper && !field->detail.repeats)
            return Observation::absent(Status::Unsupported,"Need fine detail for level-ice-taper");
        const auto direction = radialSite(s,e);
        if (direction.value.is()) {
            field->probeLatitudeDeg = direction.value.list[0];
            field->probeLongitudeDeg = direction.value.list[1];
        }
        Observation out = field->depth;
        out.value.whole = field;
        if (regional) {
            out.resolutionM = source.resolutionM;
            out.validity = "Regional peak optical depth. Only supported low-land estimates contribute. "
                           "Unresolved areas omitted. One common ice-mass-weighted altitude and spread.";
        } else if (band) {
            out.resolutionM = source.resolutionM;
            out.validity = "Coarse peak optical depth for one seasonal band. Hypothetical sea-level ascent, "
                           "wind at the bulk equator. "
                           "Detail pitch uses the year's resolved slabs. No local cloud forecast.";
        } else out.validity = "Coarse peak vertical optical depth. Lesser retained ice trial spread over a sphere at "
                       "its ice centroid. Illustrative structure in the rotating body frame.";
        if (field->ascentWind) {
            out.validity += " Estimated drift from co-rotation at the pressure reference and torque-free ascent"
                            " at fixed latitude.";
            out.validity += field->momentum ? " First lift ends at the centre of the lower half."
                                           : " Lift ends at the ice centroid.";
            if (seasonal) out.validity += " Ice-mass-weighted centroid over supported steps of the year.";
        }
        if (field->momentum) {
            out.validity += " Upper drift estimated from spin, lower wind and stated fraction of torque-free "
                            "ascent at fixed latitude.";
            if (seasonal) out.validity += " Half heights averaged over resolved profiles in the orbital year.";
        } else if (field->upper)
            out.validity += " Two winds at a common reference radius. Upper wind applies to the top two bins. "
                            "The coarse peak bounds their combined column.";
        else if (upper)
            out.validity += " No four-bin profile. Only the lower wind applies.";
        else out.validity += " Rigid drift.";
        if (field->flow)
            out.validity += " One coarse envelope moves at the mean drift with latitude-dependent deformation. "
                            "Fine detail follows each wind with a half turn of the upper tile.";
        out.validity += " " + optics.validity;
        if (field->thicknessRatio > 0)
            out.validity += " Uniform slab from the ice variance, bounded by the ascent. Illustrative detail can double local depth.";
        else if (width > 0)
            out.validity += " Thin sheet, slab faces outside the supported radius range.";
        else
            out.validity += " Thin sheet, vertical spread unresolved.";
        if (field->profile) {
            out.validity += " Four bins share the sampled pressure interval weights.";
            if (field->taper)
                out.validity += " Fine detail contracts the profile about its optical centroid at fixed local depth.";
            if (weather::firstIceRise(low) > 0)
                out.validity += " First ice ramp starts at dry saturation above the reference.";
        }
        return out;
    },false,false,"13","Peak visible ice optical depth of the coarse mask before drift"});
}
} // namespace frames
