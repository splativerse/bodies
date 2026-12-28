# Seasonal water storage on exposed land

`bodies_soil` estimates accessible water and a rootable area fraction. It can run before any vegetation has been generated. The model assumes a finite, permeable soil column on land. Use another model or leave the estimate unknown when that premise lacks support. A wet footprint edge can reduce the rootable area. A centre in standing liquid is outside this land model.

## Run the isolated checks

From the Bodies checkout, with Latentverse available as described in the [build guide](../../README.md), run the following commands.

```sh
cmake -S . -B build-soil -DBODIES_TESTS=ON
cmake --build build-soil --target soil_test
ctest --test-dir build-soil -R '^soil$' --output-on-failure
```

The target links only the graph library. It uses the same water latent heat as the [climate model](../../climate/climate.h). No rendering, population or map modules are required.

## Supply a site

Use [soil.h](soil.h) directly or register the two graph properties with an explicit kind mask, input resolver and set of assumptions. Linking the module activates no providers. The caller supplies a ground contact in a stable local frame. All fields must apply to that contact, epoch and physical footprint.

```cpp
auto assumptions = soil::exampleAssumptions();
const auto result = soil::estimate(point, inputs, assumptions);
// Alternatively, resolveInputs receives a graph::Sample and a target entry.
soil::registerProviders(providers, kinds, resolveInputs, assumptions);
```

Each input is a `graph::Observation`. Preserve its source, measurement or modeling method in `validity`, and its native filter width in `resolutionM`. A large seasonal climate band can support a coarse water estimate over a much smaller terrain footprint. Neither screen pixels nor a requested fine filter create finer climate evidence.

| Input | Physical meaning |
| --- | --- |
| `inundated` | 0 for a land centre, 1 for an inundated centre |
| `wetShare` | Fraction of the footprint covered by standing water, from 0 to 1 |
| `slope` | Nonnegative grade, vertical rise divided by horizontal run |
| `precipitationKgM2Day` | Mean liquid supply per square metre per 86,400 s day over the liquid season |
| `lightWm2` | Mean incident shortwave flux at the land surface over the same season, including night |
| `liquidFraction` | Fraction of an orbital year with supported liquid conditions |
| `yearDays` | Orbital period in 86,400 s days |

For modeled precipitation, label it as an estimate of potential supply. The model cannot establish local rainfall from nominal climate class, ocean proximity or foliage. Supply the climate model's fluxes or measurements, never values inferred from a display category.

## Choose assumptions explicitly

`exampleAssumptions()` opts into an illustrative column. These values are uncalibrated test parameters. A caller may provide a different complete `Assumptions` object. Missing or out-of-range parameters are rejected.

| Assumption | Example | Meaning |
| --- | ---: | --- |
| `depthM` | 0.5 m | Positive assumed soil depth on exposed ground |
| `availableWaterFraction` | 0.15 | Accessible fraction of bulk soil volume, greater than 0 and at most 1 |
| `referenceDepthM` | 0.5 m | Positive depth at which all exposed area counts as rootable |
| `initialFill` | 0.5 | Fraction of accessible storage filled at season start |
| `evaporationEnergyFraction` | 0.1875 | Assumed absorption of 75% of incident flux with 25% of absorbed energy available for evaporation |
| `runoffGrade` | 0.5 | Positive rise/run at which half the precipitation runs off |

## Read the budget

The model treats all liquid days as one period with constant rates. The year length times the liquid fraction gives its duration in days. Multiply total depth by the accessible volume fraction and an assumed water density of 1000 kg/m³ to obtain capacity. The example holds 75 kg/m² and starts at 37.5 kg/m².

1. Multiply the daily supply by the period. Direct runoff receives the fraction `slope / (slope + runoffGrade)`.
2. Multiply incident flux by the evaporation energy fraction and period in seconds. Divide by the latent heat of vaporization in J/kg to obtain an evaporation limit in kg/m².
3. Storage rises or falls linearly with infiltration minus potential evaporation. Limit evaporation by available water. Any excess above capacity leaves as overflow. Integrate the linear change and the remaining constant interval to obtain the seasonal mean fill fraction.

The [test](test.cpp) checks that initial water plus precipitation equals final water plus runoff, evaporation and overflow. All water terms are cumulative kg/m² on the exposed column. The model omits groundwater, percolation, wind, vegetation feedback and carryover between seasons. Replaying a query in reverse time has no hidden storage state.

- `bodies.soil-moisture` is the seasonal mean fill fraction. It is inapplicable with no liquid season. Missing or unsupported environmental fields yield an unknown estimate.
- `bodies.soil-rooting` is `(1 − wetShare) × min(1, depthM / referenceDepthM)`. This geometric proxy survives missing rainfall data. Its meaning is conditional on the assumed depth and penetrability.
- Both outputs are inapplicable at an inundated centre. An unconfirmed centre or inconsistent wet footprint yields unknown values.

The result keeps the original point, observations, assumptions and optional water budget. Each available output reports the coarsest known relevant input filter width. Numerical uncertainty stays unset. The graph caches the result once per sample behind the moisture observation.

## Resolve fine material on the surveyed coast

[FinePatch](fines.h) estimates the local area fraction of penetrable fine
material. The input is a complete survey of `bodies.soil-rooting` at
121 cell centres in a fixed east/north tangent frame on one host. Pass
indices −5 through 5 on both axes, spaced 16 m apart, each with an 8 m
footprint radius. Use the same epoch, host, anchor and survey revision
for all inputs.

```cpp
soil::FinePatch patch;
for (int north = -5; north <= 5; ++north)
    for (int east = -5; east <= 5; ++east)
        patch.observe(east, north, rootingAt(east, north));
const auto fines = patch.resolve(hostSeed);
const double localShare = soil::FinePatch::at(fines, eastM, northM);
```

1. Bilinear interpolation gives an upper bound from nearby exposed
   centres. An observed zero contributes with full weight. Inundated
   centres are inapplicable and drop out of both sums. A neighbourhood
   with no applicable support contributes zero. Other missing or invalid
   inputs fail the survey. The outer half cells hold the nearest edge.
2. Revision 1 multiplies this bound by a repeatable mixture of two
   smooth fields. The 4 m band contributes 73% and a rotated 0.75 m
   band contributes 27%. The seed belongs to this host and this single
   coastal survey. Reusing it at a different anchor would repeat the
   pattern. The model assumes these scales and weights. The survey
   cannot establish local grain size, mineralogy or weathering history.
3. The result contains 353 × 353 unsigned bytes, sampled every 0.5 m
   from −88 to +88 m inclusive. Rows run south to north and each row
   runs west to east. Each byte is the fraction times 255 rounded down.
   `at` samples these bytes bilinearly and rejects out-of-bounds requests.

Consumers use the same resolved field before any geometry budget is
applied. Retain the survey for provenance. A small byte value alone
cannot tell whether the site is inundated. Check actual ground contact
separately. The 0.5 m spacing describes procedural detail within a coarse
observation and does not increase the resolution of the input evidence.
