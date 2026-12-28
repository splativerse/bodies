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

## Directional geometric optical depth

Use `debris-ray` on resolved system rows. This optional CPU query and the
[orbit sampler](sample.h) read the same population model. A ray uses the
aggregate directly and never draws representatives. It runs without Ray,
a scene directory or a display.

```sh
build/bin/debris-ray --schema
build/bin/system 3 | build/bin/debris-ray b2 star 0 1e11 1e11 0 0 -1 0
build/bin/system 3 | build/bin/debris-ray b2 star 0 -4e11 0 0 1 0 0
build/bin/system 3 | build/bin/debris-ray b2 star -3600 -4e11 0 0 1 0 0 4e11
```

Arguments are `BELT PARENT SECONDS X Y Z DX DY DZ [MAX_M]`. Supply a
parent-centred origin in metres and a nonzero direction vector, which the
query normalizes. The optional nonnegative range is in metres. Signed
seconds use the same ±10¹² s window as scene snapshots. The individual
members move with time. The ensemble remains axisymmetric about +Y at
every epoch. Inclination describes the spread of member orbits about XZ.
It does not rotate the entire belt.

The first ray crosses the full thickness along the normal. Its dimensionless
`opticalDepth` equals `normalOpticalDepth`, about 4.87 × 10⁻¹¹. The second
passes through two parts of the annulus separated by a central gap.
The total `pathM` is 267,383,800,000 m and the depth about 1.43 × 10⁻⁹.
The final example stops inside the gap after one crossing. The output
`intervalsM` lists up to two entry and exit distances measured forward
from the supplied point. An empty list means a measured miss.

### The uniform-annulus-v1 approximation

The [query](ray.h) uses a uniform distribution over annular area between
the catalogue radii. Approximate each thin orbit's height as
`y = r i sin(phase)`. For the untruncated Rayleigh law with mean inclination
μ in radians, the mean of i² is 4μ²/π. Uniform phase contributes 1/2.
The mean of r² over the annulus is (inner² + outer²)/2. Matching this
vertical variance to a uniform slab with variance H²/3 gives
`halfHeightM = H = μ sqrt(3 (inner² + outer²) / π)`. This approximation
discards local clumping, truncation tails and radial gradients in density.

The solver clips the forward ray to |y| < H and the outer cylinder,
then removes the interior of the inner cylinder. Radial bounds include
the inner edge and exclude the outer edge. A tangent contributes zero
length. The path integral is `normalOpticalDepth × pathM / (2H)`.
`transmission = exp(-opticalDepth)` estimates the probability of avoiding
a geometric occultation for independent Poisson encounters. It includes
only the census of bodies at least 1 km in diameter. Dust, wavelength,
reflectance, absorption and scattering are unresolved. A renderer that
traces individual bodies would need to remove their contribution from
any overlapping aggregate.

The `bodies.debris.ray` extension reports missing model inputs as
`status=unknown` with a null depth and an explanation in `none`.
An occupied belt outside 0 < μ ≤ 0.15 rad has `status=unsupported`.
The upper bound limits the small-angle approximation. A zero inclination
would make this volume model singular. An empty census still gives zero
depth even when the slab thickness and path are unavailable. Uncertainty
is unquantified. Invalid query coordinates, ambiguous IDs and parent
mismatches fail the command.
