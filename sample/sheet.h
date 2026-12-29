#pragma once
#include "column.h"
#include "../modules/weather/stock.h"
#include "../modules/weather/sheet.h"
#include <QCryptographicHash>
#include <QString>

namespace weather {
inline QString rgbaSha256(const Sheet& sheet) {
    QByteArray pixels;
    pixels.reserve(4*int(sheet.pixels.size()));
    for (const auto value : sheet.pixels) {
        for (int c = 0; c < 3; ++c) pixels.append(char(value));
        pixels.append(char(255));
    }
    return QString::fromLatin1(QCryptographicHash::hash(pixels,QCryptographicHash::Sha256).toHex());
}
} // namespace weather

namespace frames {
inline void registerSheet(graph::Module& module, graph::Providers& providers) {
    using graph::Entry, graph::Observation, graph::Sample, graph::Status;
    constexpr auto hosts = stars::Planet | stars::Moon;
    using R = graph::Requirement;
    std::vector<R> needs;
    for (const auto* kind : {"planet","moon"}) {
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
        const auto& source = s.inspect(e.id,"bodies.column-ice-stock");
        if (!source.value.is()) return source;
        if (!source.value.whole) return Observation::absent(Status::Unsupported,"Missing parcel cases");
        const auto cases = std::static_pointer_cast<const weather::Stock>(source.value.whole);
        const auto& [low,high] = *cases;
        if (high.iceKgM2 == 0) {
            Observation clear = 0.;
            clear.validity = "Neither trial produced suspended ice. Other absorbers are independent.";
            return clear;
        }
        if (!(low.iceKgM2 > 0))
            return graph::Value::nothing("Only one trial produced ice. No common stock to distribute.");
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
        const auto& radius = s.inspect(e.id,"bodies.column-radius").value;
        const auto& bulk = s.graph.get(e,"radius");
        if (!column::positive(radius) || !column::positive(bulk))
            return graph::Value::nothing("Need the pressure and bulk radii");
        const double r = radius.number + low.centroidM;
        auto field = std::make_shared<weather::Sheet>();
        field->radiusRatio = r/(bulk.number*stars::physics::earthRadius);
        field->driftRadPerSec = wind.number/r;
        field->phaseRad = std::remainder(s.point.seconds*field->driftRadPerSec,2*stars::physics::pi);
        if (!(field->radiusRatio > 1 && field->radiusRatio <= 2 && std::abs(field->driftRadPerSec) <= 1 &&
              std::isfinite(field->phaseRad)))
            return Observation::absent(Status::Unsupported,"Unsupported sheet radius, speed or epoch");
        const auto& day = s.graph.get(e,"day");
        const double spin = column::positive(day) ? 2*stars::physics::pi/(3600*day.number) : 0;
        const double bands = weather::pattern::bandCount(r,spin,std::abs(wind.number));
        const auto key = graph::keyed(e.seed,"bodies.column-ice-sheet/1/"+e.id);
        if (!weather::distribute(*field,key,bands,low.iceKgM2*extinction.number) || field->depth > 100)
            return Observation::absent(Status::Unsupported,"Sheet peak optical depth outside (0,100]");
        Observation out = field->depth;
        out.value.whole = field;
        out.validity = "Peak vertical optical depth. Lesser retained ice trial spread over a sphere at "
                       "its ice centroid. Illustrative structure, rigid drift in the rotating body frame.";
        return out;
    },false,false,"1","Visible ice optical depth at the crest of the drifting field"});
}
} // namespace frames
