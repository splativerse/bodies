#include "soil.h"
#include "../../climate/climate.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace soil {
namespace {
using graph::Observation, graph::Status;

bool positive(double x) { return std::isfinite(x) && x > 0; }
bool share(double x) { return x >= 0 && x <= 1; }

void validate(const Assumptions& a) {
    if (!positive(a.depthM) || !positive(a.referenceDepthM) || !positive(a.runoffGrade) ||
        !share(a.availableWaterFraction) || !a.availableWaterFraction ||
        !share(a.initialFill) || !share(a.evaporationEnergyFraction))
        throw std::invalid_argument("Soil requires explicit positive depths, accessible capacity and runoff grade, and valid fractions");
}

bool scalar(const Observation& field) {
    const auto& v = field.value;
    return field.status == Status::Available && v.is() && !v.isText && v.list.empty() &&
           std::isfinite(v.number) && v.number >= 0 && (!field.resolutionM || positive(*field.resolutionM));
}

std::optional<double> coarsest(std::initializer_list<const Observation*> fields) {
    std::optional<double> result;
    for (const auto* field : fields)
        if (field->resolutionM && positive(*field->resolutionM))
            result = std::max(result.value_or(0.), *field->resolutionM);
    return result;
}

Observation missing(const char* field, const Observation& obs) {
    const std::string why = obs.value.is() ? "invalid input" : obs.value.none;
    return Observation::absent(Status::Unknown, std::string(field) + ": " + why);
}

constexpr auto moistureKey = "bodies.soil-moisture", rootingKey = "bodies.soil-rooting";
} // namespace

Assumptions exampleAssumptions() {
    // A half-metre column, 15% accessible water by volume, initially half full.
    // Example incident energy budget and a 1:2 half-runoff grade.
    return {.5,.15,.5,.5,.75 * .25,.5};
}

double rootableFraction(double wetShare, double depthM, double referenceDepthM) {
    if (!share(wetShare) || !std::isfinite(depthM) || depthM < 0 || !positive(referenceDepthM))
        throw std::invalid_argument("Invalid exposed area or rooting depth");
    return (1 - wetShare) * std::min(1.,depthM / referenceDepthM);
}

Result estimate(const graph::Point& point, const Inputs& f, const Assumptions& a) {
    validate(a);
    if (point.frame.empty() || point.reality.empty() != point.revision.empty() ||
        !std::isfinite(point.seconds) || !std::isfinite(point.radius) || point.radius < 0 ||
        (point.resolutionM && !positive(*point.resolutionM)))
        throw std::invalid_argument("Invalid soil sample identity, time, footprint or resolution");
    for (double x : point.metres)
        if (!std::isfinite(x)) throw std::invalid_argument("Invalid soil sample position");
    auto unavailable = [&](const Observation& reason) {
        return Result{point,f,a,reason,reason,{}};
    };
    if (!scalar(f.inundated) || (f.inundated.value.number != 0 && f.inundated.value.number != 1))
        return unavailable(missing("Centre inundation",f.inundated));
    if (f.inundated.value.number)
        return unavailable(Observation::absent(Status::Inapplicable,"Inundated centre has no land column"));
    if (!scalar(f.wetShare) || f.wetShare.value.number >= 1)
        return unavailable(missing("Wet share at a dry centre",f.wetShare));

    Observation roots = rootableFraction(f.wetShare.value.number,a.depthM,a.referenceDepthM);
    roots.resolutionM = coarsest({&f.inundated,&f.wetShare});
    roots.validity = "Assumed rootable fraction from exposed area and depth " + std::to_string(a.depthM)
        + " m relative to " + std::to_string(a.referenceDepthM) + " m. Uncalibrated.";
    auto noWater = [&](const Observation& reason) {return Result{point,f,a,reason,roots,{}};};
    if (!scalar(f.liquidFraction) || !share(f.liquidFraction.value.number))
        return noWater(missing("Liquid season fraction",f.liquidFraction));
    if (!f.liquidFraction.value.number)
        return noWater(Observation::absent(Status::Inapplicable,"No liquid season"));
    if (!scalar(f.yearDays) || !positive(f.yearDays.value.number)) return noWater(missing("Year length",f.yearDays));
    if (!scalar(f.slope)) return noWater(missing("Rise/run",f.slope));
    if (!scalar(f.precipitationKgM2Day)) return noWater(missing("Liquid precipitation",f.precipitationKgM2Day));
    if (!scalar(f.lightWm2)) return noWater(missing("Irradiance",f.lightWm2));

    constexpr double densityKgM3 = 1000., secondsPerDay = 86400.;
    const double days = f.yearDays.value.number * f.liquidFraction.value.number;
    const double capacity = densityKgM3 * a.depthM * a.availableWaterFraction;
    const double initial = capacity * a.initialFill;
    const double rain = f.precipitationKgM2Day.value.number * days;
    const double lossLimit = f.lightWm2.value.number * a.evaporationEnergyFraction * secondsPerDay
                           / climate::water.boils * days;
    if (!positive(days) || !positive(capacity) || !std::isfinite(rain + initial) || !std::isfinite(lossLimit))
        return noWater(Observation::absent(Status::Unknown,"Soil budget outside supported range"));
    const double runoff = rain * (f.slope.value.number / (f.slope.value.number + a.runoffGrade));
    const double infiltration = rain - runoff;
    const double evaporation = std::min(lossLimit,initial + infiltration);
    const double change = infiltration - lossLimit;
    const double final = std::clamp(initial + change,0.,capacity);
    const double overflow = std::max(0.,initial + change - capacity);

    // With constant seasonal rates the store changes linearly until it fills
    // or dries, then remains at that bound. Integrate the ramp and plateau.
    const double ramp = change == 0 ? 0 : std::clamp((final - initial) / change,0.,1.);
    Observation moisture = (final + .5 * ramp * (initial - final)) / capacity;
    moisture.resolutionM = coarsest({&f.inundated,&f.wetShare,&f.slope,&f.precipitationKgM2Day,
                                     &f.lightWm2,&f.liquidFraction,&f.yearDays});
    std::ostringstream note;
    note << "Seasonal storage estimate. Assumed depth " << a.depthM << " m, accessible pore fraction "
         << a.availableWaterFraction << ", initial fill " << a.initialFill << ", evaporative energy fraction "
         << a.evaporationEnergyFraction << ", half-runoff grade " << a.runoffGrade << ". Uncalibrated.";
    moisture.validity = note.str();
    return {point,f,a,moisture,roots,Budget{days,capacity,initial,rain,runoff,lossLimit,evaporation,overflow,final}};
}

void registerProviders(graph::Providers& providers, graph::Kinds kinds, InputsAt resolve, const Assumptions& assumptions) {
    validate(assumptions);
    if (!kinds || !resolve || providers.find(moistureKey) || providers.find(rootingKey))
        throw std::invalid_argument("Soil needs applicable kinds, an input resolver and unclaimed soil fields");
    providers.add({moistureKey,"1",kinds,
        [resolve=std::move(resolve),assumptions](graph::Sample& s, graph::Entry& e) -> Observation {
            if (s.point.frame != e.id)
                return Observation::absent(Status::Unknown,"Resolve contact in the local surface frame");
            auto result = std::make_shared<Result>(estimate(s.point,resolve(s,e),assumptions));
            auto out = result->moisture;
            out.value.whole = std::move(result);
            return out;
        },true,true,"1","Mean fraction of accessible water stored over the liquid season"});
    providers.add({rootingKey,"1",kinds,
        [](graph::Sample& s, graph::Entry& e) -> Observation {
            const auto& out = s.inspect(e.id,moistureKey);
            const auto result = std::static_pointer_cast<const Result>(out.value.whole);
            return result ? result->rooting : out;
        },true,true,"1","Assumed rootable share of exposed terrain within the footprint"});
}
} // namespace soil
