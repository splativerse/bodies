# A star system from one seed

`system` works out a star, its planets, their moons and rings, and its belts from one number, and prints them as data. It is a module of [latentverse](https://github.com/splativerse/latentverse). It needs no window and no graphics card.

```sh
./build/bin/system 14 --table                       # for people, the deepest gravity well first
./build/bin/system 14 | jq -r 'select(.kind=="planet") | [.id, .period.value] | @tsv'
./build/bin/system 14 --set "p1.mass=2 jupiter"     # state one value, the rest follows
./build/bin/system 14 > a.jsonl; $EDITOR a.jsonl; ./build/bin/system - < a.jsonl
./build/bin/system 14 --why p1.radius               # where a value comes from
./build/bin/system - --table < system/sun.jsonl   # our own system
ctest --test-dir build -R system
```

`--keep` marks the output as kept. `--at p4` prints one body, what it goes around, and all below it. `--with climate` adds the climate, and `--with places` where the bodies stand, see below. `--rules` prints the table of all properties, `--all` adds the candidates that found no room and the reason, and `--orbit` sorts the table from the star outward.

## Search for a scenario biosphere

To try the optional [Life occurrence scenario](https://github.com/splativerse/life#choose-a-world-occurrence-scenario), supply a Life checkout at revision `2e2b7aa` or a compatible successor. An embedding build can also define the `life_occurrence` target before adding Bodies. Selection requires both the dependency and the runtime option. The ordinary system generator, including its seed revision, stays unchanged.

```sh
cmake -S . -B build-life -DLIFE=../life
cmake --build build-life --target system
ctest --test-dir build-life -R system-biosphere
build-life/bin/system --with biosphere --schema
build-life/bin/system --with biosphere --rules
```

The [adapter](biosphere.cpp) supplies four properties on planets. `biosphere-world` and `biosphere-key` are the graph entry ID and its full 64-bit seed, encoded as text. `biosphere-age` in Gyr assumes coeval formation with the root star. `biosphere-eligible` screens for terrestrial vegetation in this scenario. It requires exposed ground and a partial water sea. The climate model must converge and predict liquid water at the global annual mean sea-level temperature and modeled atmospheric pressure. This conservative test can miss seasonal havens. It cannot predict local soil moisture, oxygen, nutrients, or the presence of organisms at a landing site.

The screen uses the [climate phase relation](../climate/climate.h) with `warmth` in K and `climate-pressure` converted from bar to Pa. The latter includes modeled changes in carbon dioxide. The search below separately constrains `pressure`, the initial atmosphere. The occurrence profile has no independent Earth-like pressure cutoff. Missing or unconverged climate evidence leaves occupancy unknown where a climate is needed. Known exclusions such as a methane sea can rule out this scenario independently. Add `--with climate` to inspect the modeled fields and use the climate-refined `water` property in searches.

Generated `water` and `sea-phase` are broad estimates that can reflect light alone or a seasonal thaw. Selecting extra output fields must leave the mean climate screen unchanged. A host-supplied phase or a definite water class such as `frozen` or `boils away` is independent evidence. If it conflicts with the phase at the modeled mean, eligibility and occurrence stay unknown until the conflict is resolved. Inspect `biosphere-reason` to see why.

Life revision 1 selects established worlds from eligible planets at least **0.5 Gyr** old whose draw is below **0.5**. These are scenario assumptions. The model provides no estimate of the real frequency of life.

In this adapter, the revision 1 occurrence draw uses the numeric system seed and graph path through the entry seed and ID. Alternate realities or generator versions that reuse those inputs can share a draw. Use the full reality identity, generation revision and canonical world identity for a population pool. The occurrence key alone cannot identify that pool.

### Reproduce the bounded search

```sh
coast='kind=planet class=rock ground=yes pressure>0.65 pressure<1.6 sea>0.08 sea<0.88 gravity>6 gravity<15 light>0.55 light<1.5 water=liquid warmth>273 warmth<305 cloud>0.05 settled=yes'
build-life/bin/system --with climate --with biosphere --seeds 20000 \
  --find "$coast biosphere=established" --find "$coast biosphere=sterile" > coast.jsonl
build-life/bin/system 17305 --with biosphere --inspect p2.biosphere-eligible
build-life/bin/system 17305 --with biosphere --inspect p2.biosphere-reason
build-life/bin/system 17305 --with biosphere --set p2.biosphere-fraction=0 --inspect p2.biosphere
```

The generated search returned four worlds with identical eligibility under this screen. A fresh query restores the same draw. The last command changes the scenario fraction for the same world, retaining its physical inputs and draw while making the result sterile.

| Seed and body | Outcome | Age (Gyr) | Draw | Climate pressure (bar) | Mean (K) | Sea fraction |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 5158/p3 | established | 1.963 | 0.096957 | 1.27315 | 287.100 | 0.496871 |
| 8946/p3 | established | 0.969892 | 0.041265 | 0.684859 | 282.222 | 0.610824 |
| 17305/p2 | established | 2.7649 | 0.253770 | 1.35271 | 293.894 | 0.343593 |
| 9354/p6 | sterile | 0.684093 | 0.966414 | 0.975774 | 274.786 | 0.119271 |

Keep the selected parts, host and Life revisions, scenario parameters, query and seed range with any saved results. Population composition and actual ground observations require separate site samples. Nothing in this profile changes vegetation placement or the opening view.

## Optional wide companions

Use `--with companions` to search a generated profile that can put a second
star beside the primary. The ordinary profile and the primary's planetary
draws are unchanged. The profile is part of a reproducible choice of world.
Pass it again when regenerating with `system -`. A kept list retains its
membership. The [point sampler](../sample/README.md) recovers the choice
from the exported root's `companion-candidates` property.

```sh
build/bin/system --with companions --find 'star.companions=1 kind=moon air=lost sea=0 light<0.00003' --seeds 406
build/bin/system 406 --with companions --inspect s1.period
build/bin/system 406 --with companions --with places --with climate > binary.jsonl
build/bin/sample p1.m1 0 0 0 0 0 star s1 < binary.jsonl
build/bin/looks --scenes looks/scenes --epoch 0 --quick p1.m1 < binary.jsonl
```

The [registered extension](companions.h) uses an independent one-in-four
draw for a candidate. The root star's `companions` counts accepted
secondaries. Seed 1 has none. In seed 406, `s1` is another `star` with
`parent=star`, the same age and metallicity and no modeled disk. Its mass
is uniform from the larger of 0.08 solar masses and one quarter of the
primary mass up to the primary mass. Both stars use the same luminosity,
radius, lifetime and temperature rules.

The primary defines the moving origin. The relative orbit is circular in
the reference plane. Phase increases from +X toward −Z. `orbit`, `place`
and `barycenter` give separation, relative position and the stellar center
of mass in au at epoch zero. The period uses both masses. The minimum
separation is the largest of 0.1 au, ten times the sum of the stellar radii
and six times the farthest planetary apoapsis or belt edge. Candidates draw
between one and two times that minimum and must lie within 5000 au.
These choices give bounded test cases. The
[binary stability study by Holman and Wiegert](https://arxiv.org/abs/astro-ph/9809315)
discusses the separate question of long-term orbital stability. This model
omits orbital perturbations, disk evolution and stability integration.

Planetary climate, thermal estimates, previews and the search field
`light` still use the primary. The explicit epoch sky report and the
sampler resolve both sources independently. At the center of `406 p1.m1`
at epoch zero the respective irradiances are about 0.02559 and 0.0005822
W/m². Those numbers exclude shadowing and atmospheric attenuation.

## Visible layers on hydrogen worlds

`bodies.atmosphere.envelope` requires `ground=no` and `air=hydrogen`. It puts
one `envelope-level` called `visible-proxy` at the bulk radius. Its pressure,
temperature, altitude above any deep interior and local weather remain unknown.
Inspect a warm giant or change one input on a cooler giant with these commands.

```sh
build/bin/system --find 'class=giant balance>500 envelope-jet-spacing>0' --seeds 334
build/bin/system 278 --inspect p7.envelope-jet-spacing
build/bin/system 278 --set 'p7.envelope-wind=80 m/s' --inspect p7.envelope-jet-spacing
```

The provider converts the bulk radius to `envelope-radius` R in metres and
the day to `envelope-rotation` Ω in radians per second. Faster rotation
increases the northward gradient of the Coriolis parameter. At a representative
`envelope-latitude` φ of 45°, `envelope-beta` is β = 2Ω cos(φ)/R. Using the
transition wavenumber from [Rhines (1975)](https://courses.physics.ucsd.edu/2020/Winter/physics116/Rhines75.pdf#page=1),
we choose half a wavelength between adjacent light and dark bands.
`envelope-jet-spacing` is therefore π√(2U/β) metres.

U is `envelope-wind`, an assumed root mean square turbulent speed. Stronger
eddies give broader bands at the same rotation. The seeded log-uniform
20–150 m/s prior preserves the old illustration's range and gives equal
weight to equal speed ratios. [Observed giant planet winds](https://www.stsci.edu/stsci/meetings/shst2/mcgrathm.html)
give a sense of scale for zonal flow. They do not establish turbulent speed
or an uncertainty interval on a generated planet. No spacing is inferred at
the poles, at equatorial breakup, for zero speed or when the spacing would
exceed a pole-to-pole arc. The [map](../plate/README.md#what-is-guessed)
uses the resulting length. This model predicts neither storm positions nor
the number of jets on a particular planet.

## Standpoint

The `bodies.standpoint` extension adds one optional property describing
a body's reference for observation. Ask for it on one object, include it
on every row, or search by profile.

```sh
build/bin/system 3 --inspect p4.standpoint
build/bin/system 3 --with standpoint
build/bin/system --find "standpoint=envelope" --seeds 3
```

A [single rule](standpoint.h) selects `ground`, `envelope`, `photosphere`
or `annulus`. Each result carries a short explanation in `note`. A missing
reference returns null with a reason in `none`. For planets and moons
`--inspect` lists the ground and air properties behind the result.
This rule draws no new values, requires no climate calculation and
leaves the default rows and generation revision unchanged.

[Regions](../regions/README.md#standpoint-profile) uses the same rule
for resolved catalogues, including those made without `--with standpoint`.
Pass `--with climate` to include modeled climate facts where available.

## Sea material

The [`bodies.surface.material` extension](sea_material.h) supplies a reference
material for a sea on a planet or moon. Inspect the rules and their inputs
directly from the generator.

```sh
build/bin/system --schema | jq '.extensions[] | select(.name == "bodies.surface.material")'
build/bin/system - --with climate --inspect p12.sea-tension < system/kept-190.jsonl
build/bin/system - --with climate --inspect p12.sea-solid-density < system/kept-190.jsonl
build/bin/system 10 --with climate --inspect p13.sea-index
build/bin/system 10 --with climate --inspect p13.sea-rms-slope
build/bin/system 685713 --with climate --inspect p2.sea-phase
```

`sea-phase` requires ground, a positive sea fraction and a supported
condensate. For water, `frozen` selects the solid reference and `may be liquid`
selects the liquid reference. The assessment follows `water`, including its
climate refinement when requested. On 685713 p2 a methane inventory is
unknown. Its phase and coefficients remain null. Zero coverage, absent ground
and unsupported material models have separate reasons in `none`.

Below water's triple pressure, a positive sea inventory can supply an
ice reference only where the [climate phase model](../climate/climate.h)
allows solid water at the mean temperature. Ice that would sublimate
uses the existing vapor category `boils away`. Its sea phase, density
and refractive index are unavailable. The inventory itself stays fixed.
On dry terrain the historical `frozen` label below triple pressure only
rules out liquid water. With zero coverage there is no surface sea to
classify. These estimates do not track sublimation rates or buried ice.

| Reference | `sea-density` (kg/m³) | `sea-index` (589 nm) | `sea-tension` (N/m) |
| --- | ---: | ---: | ---: |
| Liquid water | 998.2 | 1.333 | 0.0727361 |
| Ice | 917 | 1.309 | Inapplicable |

Use `sea-density` for the estimated phase of the sea. A separate
`sea-solid-density` describes the same condensate in its solid phase.
For the retained system 190, p12 has a liquid reference of 998.2 kg/m³
and a solid reference of 917 kg/m³. A user placing a test slab can use
the second value even if the sea is liquid or its phase is unresolved.
This reference predicts neither naturally occurring ice nor ice formation.
Both values require ground, positive sea coverage and a supported
condensate. Missing inventories and unsupported materials remain null.

The [density table](https://openstax.org/books/university-physics-volume-1/pages/14-1-fluids-density-and-pressure)
uses water at 20 °C and ice at 0 °C. The [optical reference](https://openstax.org/books/university-physics-volume-3/pages/1-1-the-propagation-of-light)
is a single visible wavelength. The liquid tension uses the ordinary-water
column at 20 °C in [IAPWS G14-19, table 2](https://www.iapws.org/relguide/Seawater-Surf.pdf#page=4).
These estimates ignore salinity, local pressure, temperature gradients and
seasonal phase changes. The graph reports the approximation in `note` and
the derivation in `--inspect`. Query a [point](../sample/README.md#surface-at-a-point)
separately to determine whether the sea covers a location.

For a continuous solid sea, `sea-rms-slope` supplies a dimensionless
optical roughness. The provider assumes a root mean square slope of 0.015
along each tangent axis, with no preferred direction. This preview value
has no local measurements behind it. The graph records the assumption in
`note`. An author can state a different value independently of `sea-index`.
Partial coverage and unresolved phase leave the estimate unavailable.

## A local survey of loose material

The `bodies.surface.loose-survey` extension lets an author describe one
circular area per planet or moon. Use body-fixed latitude (north positive)
and longitude (east positive) in degrees, then the surface distance from
the centre to the edge in metres. The disk and its inputs stay fixed as
the observer and clock move.

```sh
./build/bin/system 5158 --set 'p3.loose-latitude=22.7011208 degree' \
  --set 'p3.loose-longitude=-151.4149915 degree' --set 'p3.loose-radius=125 m' \
  --set 'p3.loose-depth=0.25 m' --set 'p3.loose-friction=0.15' \
  --set 'p3.loose-resistance=0.02 m/s2'
```

These are illustrative values. The disk needs a positive radius. The
three material inputs are independent and nonnegative. `loose-depth`
gives the available thickness in metres. `loose-friction` gives a
dimensionless coefficient. `loose-resistance` adds a resisting
acceleration in m/s². Explicit zero means no contribution from that
term. An omitted property stays unknown. The generator never assigns
these properties from a material name or from the
[regolith exchange scenario](../modules/regolith/README.md).

For an [inventory survey](../modules/regolith/README.md#start-from-mass-and-strength),
keep the disk and `loose-friction`. Replace `loose-depth` and
`loose-resistance` with the following stated properties.

| Name | Unit | Meaning |
| --- | --- | --- |
| `loose-mass-area` | kg/m2 | Nonnegative available mass per square metre along the slope |
| `loose-bulk-density` | kg/m3 | Positive mass per bulk volume, including voids |
| `loose-cohesion` | Pa | Nonnegative cohesive shear strength at the base of the layer |

Supplying any of these three fields selects the inventory calculation
for that body. Combining the two survey forms leaves sampled depth and
resistance unsupported. Different bodies may use different forms.

For a [finite deposit](../modules/regolith/README.md#measure-a-finite-deposit),
replace `loose-mass-area` with `loose-deposit-mass` in kg and
`loose-deposit-radius` in m. The two radii have different purposes.
`loose-radius` bounds the observations. The smaller deposit radius
describes where the initial material lies. Both use the survey centre.
All three alternatives use declared inputs. The generator leaves them
absent by default.

## Molecular atmosphere

The optional inputs `level-pressure` in Pa and `level-radius` in metres
belong to `bodies.atmosphere.reference`. Supply both on the same planet
or moon to [sample a pressure level](../sample/README.md#atmospheric-pressure-reference).
This leaves the ground pressure and the visible envelope proxy unchanged.

At the same reference, state either or both [gas intervals](../sample/README.md#gas-bounds-at-one-pressure-level).
Use `level-temperature-min` and `level-temperature-max` in positive kelvin,
and `level-water-fraction-min` and `level-water-fraction-max` as unitless
water vapour mole fractions from 0 to 1. Endpoints are inclusive. Neither
the planet's balance temperature nor its initial dry gas mixture supplies
these bounds.

For a [dry ascent](../sample/README.md#dry-ascent) at the initial ground
reference, the sampler can estimate both molar mass and dry exponent
from the validated nitrogen, carbon dioxide and methane mixture.
An explicit `level-dry-exponent` (dimensionless, strictly between zero
and one) overrides that estimate. Supplying `level-molar-mass` (positive
g/mol) selects a separate carrier and requires its own exponent for
ascent. At a supplied pressure level, state both gas properties.

To distribute [suspended ice](../sample/README.md#suspended-ice-and-optical-depth)
over a globe, state `level-east-wind` in m/s relative to the rotating
equator or choose [`level-wind-source=ascent`](../sample/README.md#drift-from-ascent)
to estimate drift from spin and ice height. Optionally state
`level-upper-east-wind` in m/s for the top
half of a resolved four-bin profile. Zero holds that half still.
Alternatively set `level-ice-slip` from zero (rigid) to one
([torque-free ascent](../sample/README.md#upper-drift-from-ascent)).
Without either upper input the entire field follows the first wind.
With a resolved profile and both winds, `level-ice-deformation` from
zero to one controls the bending of a shared cloud outline. Omit it
to move the two copies independently.

With one wind, a resolved four-bin profile and fine detail, the optional
[local taper](../sample/README.md#local-ice-profile-bounds)
`level-ice-taper` sets the maximum fractional reduction in thickness
between 0 and 0.75 inclusive. The input has no units or generated default.

Choose either nonnegative `level-ice-extinction` in `m2/kg`
or a fraction `level-ice-retained` and a remaining particle count
`level-ice-particles` in `1/m2`. These inputs have no generated defaults.

The pressure column also supports independent haze. Supply a suspended
mass fraction, extinction, heights above the reference and scattering
albedos as described in [Looks](../looks/README.md). No water parcel
is needed. A missing haze inventory remains unknown.

To take the parcel from a planet's current orbital season, also set
`level-ice-latitude` in degrees. Choose a multiple of 10 from −90 to 90.
This selects a single [source band](../sample/README.md#a-seasonal-ice-band).
Omit the supplied parcel fields. The seasonal trial has its own reference
pressure, radius, composition, water supply and starting temperature.

For all supported latitudes, choose `level-ice-source=regional` instead
of a single latitude. This [regional layer](../sample/README.md#regional-ice-layer)
requires a common equatorial wind and a stated extinction coefficient.
The generator leaves those values open. Unsupported regions retain their
refusal reasons when inspected.

The [clear gas provider](atmosphere.md) resolves molecular columns,
scale heights and three-band optical depths. The guide shows how to
vary pressure and absorption independently for the same world.

## Thermal emission from dry ground

Find a candidate, inspect the physical inputs and replace the estimate
with an independently supplied ground temperature.

```sh
build/bin/system --find 'air=lost sea=0 balance>1450' --seeds 109
build/bin/system 109 --why p4.thermal-peak
build/bin/system 109 --inspect p4.thermal-spectrum
build/bin/system 109 --set 'p4.surface-temperature=1500 K' --inspect p4.thermal-spectrum
```

For 109 p4 the annual equilibrium temperature is 1629.83 K. The actual
`surface-temperature` remains unknown. The [thermal provider](thermal.h)
requires exposed ground, a lost atmosphere, no contradicting pressure and
zero sea coverage. These conditions can hold for planets and moons.

| Resolved row | Vacuum equilibrium | Uniform temperature supplied |
|---|---:|---:|
| `thermal-base` (W/m²) | 140.77 from [internal heat](geology.md) | 287063 |
| `thermal-solar` (W/m²) | 1600450 | 0 |
| `thermal-peak` (K) | 2304.98 | 1500 |
| `thermal-spectrum` (W/m²/sr/nm) | 64.4614, 27.8768, 4.9839 | 0.343672, 0.0631161, 0.00246148 |

The model and both fluxes must have origin `follows`. Stating any of
these outputs directly leaves the derived peak and spectrum unavailable.
The point sampler and scene adapter reject that combination too. To vary
the inputs, state `surface-temperature`, `heat-below` or `albedo`.

The sphere intercepts sunlight over a disk one quarter of its surface area.
This gives a normal absorbed flux of `4 σ balance⁴`. At zenith angle θ the
emitted power per unit area is `thermal-base + thermal-solar × max(0, cos θ)`.
The [local equilibrium approximation](https://doi.org/10.1051/0004-6361/201117054)
uses annual mean irradiance, unit emissivity and zero thermal inertia.
Only internal heat remains on the night side. A stated temperature instead
supplies the full emitted power `σT⁴` at every point.

With [SI constants](https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf)
and [Planck's law](https://docs.astropy.org/en/stable/modeling/physical_models.html),
the spectrum samples emission at normal incidence at 640, 550 and 440 nm.
The reflected fractions in `ground-color` stay independent. These are
blackbody estimates. They omit heat transport, time-varying illumination,
material emissivity, melting and vapor loss. An incandescent spectrum
by itself cannot identify a magma ocean.

## The data

One body stands on each line, as JSON: the star, then each planet from the inside out, each with its ring and moons behind it.

```json
{"id":"p3","kind":"planet","parent":"star","mass":{"value":1.2,"unit":"earth","origin":"drawn"},"radius":{"value":1.05,"unit":"earth","origin":"follows"}}
```

- **Origin** is `stated`, `drawn` or `follows`. What does not exist has `"value":null` and the reason under `none`.
- **A name has one unit** for all bodies, so a file can be sorted. `"mass":"2 jupiter"` is turned into that unit when it is read.
- **Read again,** only what is stated counts, and all else is worked out anew. A bare `"mass":2` is a stated value. A drawn number that was edited but still says `drawn` does not count.
- **A body with an id of its own** joins the others. `"candidates":0` on a star or a planet keeps generated ones away. `"room":"none"` removes a body. A short line stays for it, with its `room` as null, or the seed would bring it back when the file is read again.
- **What else stands beside a stated value,** such as `source`, `error` or `at`, comes out again word for word. The program does not use it.
- **A stated `period`** gives the orbit, if that is not stated too.
- **`null` with `none`** states that there is no such thing. A limit is something else, see below.
- **What is missing** in a line does not apply to such a body. `null` alone means that nobody stated it.
- **A note** provides context for a derived value, including where a relation was used outside its range.
- **A kept file** has `{"kept":"2026-12-25","generator":4}` as its first line, or `kept` and `generator` beside a title. Its bodies stay as they are, none comes and none goes. A drawn value counts as given and still says `drawn`, and what follows is worked out by the relations of today. So a system that somebody likes survives a new version of the generator, and one value can be stated while the rest stays. [kept-190.jsonl](kept-190.jsonl) is one, written by version 1. [kept-1797.jsonl](kept-1797.jsonl) is another, with a broad ring around `p16` and an ocean on `p4`. [kept-278.jsonl](kept-278.jsonl) has two belts, one between its planets and its giant, and a small world with a moon where water may be liquid.
- **A line with `title` or `sources`** and no `id` is passed on as it came.

## Looking for a kind of body

```sh
./build/bin/system --find "class=rock air sea<.2 warmth>270" --seeds 1000 --with climate
./build/bin/system --queries system/kinds.txt --most 0 --with climate   # how many of each kind
./build/bin/system - --find "water=liquid" < system/sun.jsonl
./build/bin/system - --find "buried-water=possible" < system/sun.jsonl
```

`--find` looks through the seeds from 1 on, or through one system on standard input, and prints a line for each body that meets all conditions, with its seed. Behind them comes a line with the counts. A condition is a name with a word or a number, in the usual unit, or a name alone for some of it. `star.class=G` asks about the star. A word such as `ice` finds `ice and rock` too, unless a body that meets the rest is just that word. Each system works out only what is asked for, and conditions that need the climate come last, so 1,000 systems took .4 and .9 seconds for the first two lines here, on four cores.

[kinds.txt](kinds.txt) gives names to thirteen such queries, from `lava` to `hot-giant`. The generator knows none of them. [How often each comes out](kinds.md), and what holds the rare ones back, stands on a page of its own.

[kinds.jsonl](kinds.jsonl) is a made-up system with one planet of each of these kinds. It states the few values that make each kind, and the rest is worked out. The test holds it against the queries, and takes one stated value away from each planet to see that it is of its kind no more.

## The color of bare ground

`ground-color` holds three shares, of red, green and blue light that ground without plants and snow sends back. How bright it is follows from `albedo`, of which no more than .35 counts, since the rest is cloud.

| Ground | Hue | From |
| --- | --- | --- |
| Rock without air | that of soil from the Moon | sample 62231, .108 at 415 nm and .178 at 753 nm ([Pieters 1999](https://sites.brown.edu/relab/files/2022/02/Pieters_NV99_8025.pdf)), evenly between them |
| Rock with iron under air | rust, that of Mars | its geometric albedo in three bands ([Mallama and others 2017](https://arxiv.org/abs/1609.05048), table 7). It sends back more of the infrared, so visible light gets .68 of `albedo` |
| Ice | gray | |
| Under more than 10 bar, where the light boils a sea away | dark gray, .1, a free choice | the ground of Venus is dark and has no color ([Pieters and others 1986](https://ui.adsabs.harvard.edu/abs/1986Sci...234.1379P/abstract)) |

The rule was fitted to the Moon and to Mars: the hue of both, and the brightness of Mars. So those two prove nothing. It was tested only on Mercury and on four deserts of the Earth. The last columns say how far the rule is off, and what the test allows.

| | Rule | Measured | Hue | Brightness |
| --- | --- | --- | --- | --- |
| Moon | .127 .111 .092 | .155 .136 .113 | taken from it | 18 % darker, 25 allowed |
| Mars | .252 .170 .088 | .250 .170 .088 | taken from it | taken from it |
| Mercury | .101 .089 .074 | .158 .142 .105 (Mallama) | 12 %, 13 allowed | 35 % darker, 40 allowed |
| Earth, mean of four deserts | .308 .208 .108 | .24 .17 .10 | 14 %, 15 allowed | 23 % brighter, 30 allowed |

The Moon and Mercury come out dark because their measured numbers are for light that falls straight on and comes straight back. The deserts are the Sahara, the Gobi, the Atacama and those of Australia, read by eye from figure 17 of [Roccetti and others 2024](https://arxiv.org/abs/2407.18030). They differ by a factor of three among themselves.

The row `iron` holds the core as well, so it says only whether there is any iron to rust, below .01 there is not. How warm the ground is does not count, since most bodies with dense air have no `warmth`. Titan comes out gray, for nothing here knows its haze.

## Real stars and planets

What is known about a real system is stated, and the generator draws the rest. Such a file needs a `seed` of its own on the line of the star, for example made from its name. Without one it is seed 1, and all such stars get the same dice. Three things that observers bring along have rows of their own. A plain seed does not show them.

- **`least-mass`** is what the pull on a star gives: the mass times the sine of the angle between the axis of the path and our line of sight. The star has one such angle, **`view`**, for all its planets: 90 degrees is edge-on. The mass follows from both.
- **`view` is drawn once,** with its cosine spread evenly, as for paths that lie any way in space. The smallest angles are left out if a planet would weigh more than 13 Jupiters or two neighbors would not stay apart. Two that are close at any angle, as in a resonance, weigh at most twice the least, which is a guess. `--why star.view` names the reason. If a planet has a `view` of its own, a true mass beside the least one, or `"transits":"yes"`, no dice are rolled, and its angle counts for the others too.
- **`found-pull` and `found-period`** on the star say how well somebody looked: down to which pull, in m/s, and up to which period, in days, the list of its planets is complete. A drawn planet that such a list would hold gives way, and `--all` shows it with that reason. No other planet moves up or changes. Without both nothing gives way. The pull is that of one planet alone: whether a real list would have seen it beside louder ones is not asked.

- **`least` and `most`** beside `"value":null` are limits, for a value that nobody measured. It is drawn once, from the part of its odds that lies within them, and still says `drawn`. The limits stay beside it. If the odds never reach them, a note says so. A value that follows from others does not bend to a limit: a conflict is named.

## Where the bodies stand

No data say which way an orbit lies, nor where on it a body is. `--with places` prints what [places.h](places.h) makes up for that from the name of the body, the same each time, for whoever draws the system. Each planet and moon gets four lists of `x`, `y` and `z`, all along the same axes: `y` is up from the plane of reference, and the three are right-handed.

| Property | What it holds |
| --- | --- |
| `to-nearest` | the way from what the body goes around to the nearest point of its orbit, of length 1 |
| `ahead` | the way it goes there, of length 1 and at a right angle to `to-nearest` |
| `place` | where it stands now, in au from the middle of what it goes around |
| `axis` | the axis around which it turns, of length 1, toward its north |

The whole orbit follows from the first two, in the length of `orbit`: `to-nearest` · (cos t − e) + `ahead` · √(1 − e²) · sin t, for t from 0 to 360 degrees, where e is the `eccentricity`, at most .99.

```json
"place":{"value":[-0.939098,-0.0360216,0.123926],"unit":"au","note":"made up from the name, since no data say it","origin":"follows"}
```

Each of them has the `note` that it is made up. The size, the shape and the lean of the orbit and the tilt are those of the data, so a place moves when somebody states another one of them. A star has none of the four: it stands in the middle, upright. Numbers have six digits.

## Sea, volcanoes and climate

- **`sea`** is the share of the ground under a sea. It follows from the water that a body got, which is the row `ice`, and from the relief of its ground. The relief is chosen so that the water of the Earth covers .71 of it.
- **`volcanoes`** is the gas that comes out of the ground, 1 for the Earth. It fades with age, and faster in small bodies, with a drawn factor of 2 up or down. The heat of tides is not in it, so Io gets too little.
- **[Internal heat and ice](geology.md)** give a first estimate of melting below a frozen surface from the rock, age and orbit. `--why europa.ice-shell` on `sun.jsonl` shows how far down the ice reaches.
- **`--with climate`** works out warmth, snow and cloud by [climate](../climate/README.md): `warmth`, `latitudes`, `snow-line`, `white`, `cloud`, `freezes`, `settled` and what the air came to be. It takes 1 to 60 ms for a body. `--why p3.warmth` works without it.
- **`water` follows the climate** with this option, where there is one: what thaws at some time of the year may be liquid. Without it the word goes by the light alone, as air and sea do in any case. `--why` says which of them decided.
- **`albedo` and `balance` stay the guess** without a climate, since air and water are worked out from them first. The light that the climate sends back is `climate-albedo`.
- **Where one side always faces the star** nothing goes by latitude, so `latitudes` and `snow-line` are empty and say why. `from-noon` has the warmth for each 10 degrees from the point under the star, and `thawed` the share of the ground above freezing. Under thin air neither `thawed` nor `white` is known.
- **Most bodies with air get no climate yet,** and the reason stands under `none`. Of 4,963 bodies with air in 2,000 systems 256 have one. Of the 632 that always face their star and get light for liquid water, 134 have one, 196 have more than 2 bar, 133 have no sea, 96 have too much carbon dioxide for the model, 56 would lose carbon dioxide to the far side, and 17 have less than .01 bar.

## Rings

A ring is countless pieces, from dust to blocks of ice, kept as one entry. No dice say whether a planet has one:

- **Where:** close to a planet its tides pull a loose heap apart, so no moon can form there (Roche). That limit is the outer edge, and it follows from the density of the planet and of the matter.
- **Who:** a ring is worn away within some hundred million years, so moons have to feed it. A planet with a hull of hydrogen and at least one moon has a ring. Others have none: the blow that made their one moon left nothing near.
- **From what:** the ring is made of what its innermost moon is made of. The more moons, the heavier it is.
- **Drawn** are the inner edge, the mass and the largest pieces, all free choices. `lets-through` and `smallest` follow. Most rings are so thin that hardly anything shows: 73 % let 99 % of the light through.

| Outer edge | Worked out | Seen |
| --- | ---: | ---: |
| Jupiter | 129,900 km | 128,940, main ring |
| Saturn | 119,300 km | 136,780, ring A |
| Uranus | 58,700 km | 51,149, Epsilon |
| Neptune | 58,400 km | 62,933, Adams |

No number was tuned to these four, but they were known when the rule was chosen. The seen edges are from the NASA fact sheets, for [Jupiter](https://nssdc.gsfc.nasa.gov/planetary/factsheet/jupringfact.html), [Saturn](https://nssdc.gsfc.nasa.gov/planetary/factsheet/satringfact.html), [Uranus](https://nssdc.gsfc.nasa.gov/planetary/factsheet/uranringfact.html) and [Neptune](https://nssdc.gsfc.nasa.gov/planetary/factsheet/nepringfact.html). The thin outer rings of dust, such as Saturn's E ring, are left out. So are bands within a ring.

## Belts

A belt is countless bodies that never grew into a planet, kept as one entry with the star as its parent. A star has at most two, `b1` beyond its last planet and `b2` between two planets. `--all` says why one is missing.

- **Edges:** a planet sweeps 1.3 (its mass / the star's)^(2/7) of its orbit clean ([Wisdom 1980](https://ui.adsabs.harvard.edu/abs/1980AJ.....85.1122W)). One as heavy as Neptune sweeps up to where bodies go round twice for one of its turns, and outward to where they go round twice for three. Beyond the last planet a belt ends with the disk.
- **Which gap:** the widest beside a giant, since the giant keeps bodies from growing together. Where no giant explains it, a gap has to have room for a whole planet that is missing. Its outer edge has to be 10 times as far as its inner one, **a free choice**, made so that a fifth to a quarter of all systems have an inner belt.
- **How broad:** the outer edge is at most 4 times as far as the inner one, a free choice. Further in the bodies meet so much more often that they are gone.
- **Mass:** the solids that no planet took there (`leftover`), times the share that is still there (`survives`). That share is drawn, from .00003 to .003, and is **a free choice**.
- **Wearing down:** bodies in a belt grind each other to dust, and that sets a limit that falls with age ([Wyatt and others 2007](https://arxiv.org/abs/astro-ph/0610102), equation 19). How much the bodies withstand, 10,000 J/kg, is a free choice. A belt under a millionth of an Earth is not listed.
- **Matter:** `ice` as for planets, by the frost line at the middle of the belt.
- **Paths:** `eccentricity` is the mean of its bodies, drawn from .03 to .15, a free choice. `inclination` is half of it, in radians.
- **Bodies:** the number above a size falls with the square of the size, so the `largest` one has half of the mass. `bodies` counts those above 1 km.

Our own system has both belts [as stated values](sun.jsonl) with their sources. This is what the rule gives for them:

| | Worked out | Seen |
| --- | ---: | --- |
| Main belt, edges | 1.69 to 3.28 au | 2.06 to 3.27 |
| Main belt, bodies above 1 km, from its mass | 1.0 million | 1.2 million, give or take 0.5 ([Tedesco and Desert 2002](https://www.esa.int/Our_Activities/Space_Science/New_study_reveals_twice_as_many_asteroids_as_previously_believed)) |
| Kuiper belt, edges, with 59 au for the disk | 39.5 to 59 au | 40 to 47, the main part ([Petit and others 2011](https://arxiv.org/abs/1108.4836)) |
| Kuiper belt, solids left | none | |

- **The Kuiper belt comes out empty.** Uranus and Neptune are taken to have grown where they are, and there they use up all solids out to the edge of the disk. They probably grew closer in and moved out later, and the generator knows no planets that move.
- **The main belt** keeps .00004 of what was there, near the lower end of what is drawn.
- **Far out there are too few small bodies:** the masses come from [Pitjeva and Pitjev 2018](https://arxiv.org/abs/1811.05191), and with that of the Kuiper belt the square gives some 2,000 bodies above 100 km, where [about 130,000](https://arxiv.org/abs/1108.4836) are estimated (Hahn and Malhotra 2005).

**Not here yet:** comets, and a cloud of them far outside, like the Oort cloud around the Sun.

## How it works

- [stars.cpp](stars.cpp) says what a star system brings along: its kinds, units and columns, and what may contradict itself. [latentverse](https://github.com/splativerse/latentverse) does the rest and knows no star.
- [rules.cpp](rules.cpp) holds one table. A row is a property: name, unit, which bodies have it, the odds or relation with its source, and the formula. No property has code elsewhere.
- A formula asks for what it needs. Nobody writes down an order, and a circle is an error.
- Dice are a function of the seed of the body and the name of the property, so a new property moves no old value.
- From a star to planets and from a planet to moons it is one step (`roomFor` in rules.cpp) with two tables: the matter that is offered, how it lies around the body, which sorts of things fit and with what odds, and how much room they need.
- The heaviest candidate is settled first. A lighter one needs room beside it and enough matter left within its reach, or the answer is none. Matter lies in rings, so a heavy planet empties its surroundings and not the far side. Nothing is rolled twice. A body whose weight or path is stated goes before all others.
- Values are rounded to six digits when they are settled, and what follows reads the rounded ones. So the file holds all there is to know.

[form.cpp](https://github.com/splativerse/latentverse/blob/main/form.cpp) is the only file that knows how the data is written and read.

## What it leaves out

- Weather, plates and life.
- Air has a pressure and three gases: carbon dioxide, methane, and nitrogen for all the rest.
- Double stars, stars past their main life, and stars that brighten with age.
- Moons that were caught, and resonances between them.
- Free choices, not known odds: the number of candidates, masses below 30 Earths, how matter lies in the disk and how much there is, its inner edge, the pressure and mix of the air, the first day, what a body sends back of the light, the shares of ice, the relief of the ground, and all about volcanoes.
- The radius of a planet with a hull of hydrogen may be off by a tenth, and the time until one side faces the star by a factor of ten.

## Against what is seen

The test prints these for 10,000 stars.

| | Here | Seen |
| --- | ---: | --- |
| Stars of class M, K, G, F, A, in 100 | 83, 12, 3.3, 1.9, .5 | 76, 12, 7.6, 3.0, .6, main sequence nearby ([LeDrew 2001](https://articles.adsabs.harvard.edu/pdf/2001JRASC..95...32L)) |
| Planets of 1 to 4 Earth radii within 200 days, for each red dwarf | 1.0 | 2.5 ([Dressing and Charbonneau 2015](https://arxiv.org/abs/1501.01623)) |

So there are too few stars like the Sun by half, and too few planets close to red dwarfs by more than half.
