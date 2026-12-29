#pragma once

#include <sample.h>
#include <functional>
#include <limits>
#include <optional>

namespace soil {

// Physical observations for the same surface footprint. Climate inputs are
// means over the part of the orbit when water can be liquid, nights included.
struct Inputs {
    using O = graph::Observation;
    using S = graph::Status;
    O inundated = O::absent(S::Missing,"centre coverage"); // 0 dry or 1 inundated
    O wetShare = O::absent(S::Missing,"wet area fraction");
    O slope = O::absent(S::Missing,"rise/run"); // absolute grade
    O precipitationKgM2Day = O::absent(S::Missing,"liquid precipitation");
    O lightWm2 = O::absent(S::Missing,"incoming irradiance");
    O liquidFraction = O::absent(S::Missing,"liquid season fraction");
    O yearDays = O::absent(S::Missing,"orbital period"); // 86400 s days
};

struct Assumptions {
    static constexpr double unset = std::numeric_limits<double>::quiet_NaN();
    double depthM = unset, availableWaterFraction = unset, referenceDepthM = unset;
    double initialFill = unset, evaporationEnergyFraction = unset, runoffGrade = unset;
};
Assumptions exampleAssumptions();
double rootableFraction(double wetShare, double depthM, double referenceDepthM);

struct Budget {
    double days, capacityKgM2, initialKgM2;
    double precipitationKgM2, runoffKgM2, evaporationLimitKgM2, evaporationKgM2, overflowKgM2;
    double finalKgM2;
};

struct Result {
    graph::Point point;
    Inputs inputs;
    Assumptions assumptions;
    graph::Observation moisture; // mean fraction of plant-accessible storage
    graph::Observation rooting;  // rootable share of the footprint
    std::optional<Budget> budget;
};

Result estimate(const graph::Point&, const Inputs&, const Assumptions&);
using InputsAt = std::function<Inputs(graph::Sample&, graph::Entry&)>;
void registerProviders(graph::Providers&, graph::Kinds, InputsAt, const Assumptions&);

} // namespace soil
