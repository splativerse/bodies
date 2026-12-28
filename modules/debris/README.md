# Debris in a stellar belt

`debris::sample(belt, star, seconds, limit)` in [sample.h](sample.h)
takes two resolved JSON rows from the [system generator](../../system/README.md).
Use the same system epoch as the surrounding orbits. The provider depends
on Qt 6 Core and the shared orbital and physical definitions in Bodies.
It reads no files and creates no global state.

| Input | Required fields |
| --- | --- |
| Parent star | `id`, `kind=star`, nonnegative integer `seed`, `mass` in earth masses |
| Belt | `id`, `kind=belt`, `parent` matching the star, `inner` and `outer` in km, `mass` in earth masses, `largest` in m, `bodies`, `ice`, `eccentricity` and `inclination` in degrees |
| Query | Finite signed seconds and a budget of 1–1024, default 256. A population above one requires at least two slots. |

Physical fields use the generator's `value` and `unit` conventions. Missing
inputs, unsupported units and inconsistent bounds return an object with
a `refused` reason. Zero members above the size threshold gives an empty
array and zero optical depth. A missing count remains an error.

## Reading a sample

The aggregate includes `seconds`, `frame`, `parent`, `population`, `innerM`,
`outerM`, `minDiameterM`, `tailMaxDiameterM`, `massKg`, `densityKgM3`,
`opticalDepth`, `method`, `assumptions` and `members`. The output frame is
centred on the parent and uses [system axes](../../system/places.h).
The reference plane is XZ, north is +Y and a prograde circular orbit
from +X travels towards −Z.

The first member is the largest sphere. Each member has `id`, `positionM`,
`velocityMps`, `periodS`, `diameterM` and `weight`. The ID suffix gives
the diameter rank, starting at 1. Scope an ID to its system seed and
parent. To inspect more members, raise the budget. Existing IDs keep their
diameters and orbits. We split the widest remaining interval in logarithmic
rank and sample its new part at the leading rank. A member's positive integer
weight counts all the ranks it represents. Weights sum to the population.
Each member keeps its own physical diameter. Weight never increases its
size or places a cluster of replicas at its position.

## Assumptions of seeded-kepler-ranks-v1

[The belt rules](../../system/rules.cpp) give a diameter, a count above
1 km and a bulk mass. Export rounding can affect these independently, so
the count is authoritative. The two constituents have densities 920 and
3000 kg/m³. Specific volumes add in proportion to the ice mass fraction.

Reserve the actual largest sphere. For the remaining bodies take a
differential number density proportional to D⁻³ over diameters from
L = 1000 m to U. With x = U/L, the mean cubed diameter is
2L³x²/(x+1). Solve for x using the remaining mass, mixture density and
count. Cap U at the largest diameter. Any excess mass beyond that cap
stays outside the estimate. The mean squared diameter is
2L² ln(x)/(1−x⁻²), with limit L² at x = 1.

Geometric optical depth is the total projected area divided by the area
of the annulus. We use the largest sphere's cross section and the
integrated squared-diameter moment for the tail, independent of the
sample budget. This gives a dimensionless normal mean over the entire
belt. It excludes sub-kilometre dust, scattering and local clumping.
Summing representative cross sections times weights would bias the
estimate towards large bodies.

The seed, parent and rank identify each orbit. The graph's mean
eccentricity and inclination set Rayleigh scales before truncation. Cap
eccentricity at the smaller of 0.8 and the value that fits between both
edges, and inclination at 90°. Draw the semimajor axis uniformly in its
logarithm over the remaining safe range. The [shared orbit functions](../../system/places.h)
place each member at a uniform initial mean anomaly and advance it under
the parent star's gravity. The reported velocity differentiates that same
ellipse. The model omits collisions, mutual gravity, resonances, spin and
shape beyond a spherical diameter.

### Viewing the distribution

The graph schema exported by `looks --schema` records the requirements
of `bodies.debris.sample`. Each quick or complete belt reply carries
`debris`. With no epoch the orbital sample uses zero seconds. A
nonempty `debris.refused` explains an unavailable distribution.

`bodies.debris.orbit` additionally requires a canonical groundless
camera and distant spheres with explicit focus scale. A renderer missing
these capabilities leaves Spatial’s diagram available. On a compatible
renderer, `go b2 orbit` in system 3 frames the largest member. Subtract
its parent-relative position before changing scale. The 16 displayed
representatives keep their physical diameters and relative distances.
The camera follows the focus as time changes while its axes remain
parallel to the parent frame. Reflectance is an illustrative mixture
based on the ice fraction. No terrain, bulk opacity or collision is
implied by the round proxies.
