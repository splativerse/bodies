# Sampling a scene in a system

`sample` is a separate program for inspecting positions and forces. It extends the system module before reading a world. The existing `system` program does not accept the extra scene nodes.
Use the [Latentverse revision pinned by CMake](../CMakeLists.txt) or a matching sibling checkout with `sample.h` and `scene/scene.h`.
Building this target requires Qt 6 Core. No renderer or display is needed.

```sh
cmake -B build
cmake --build build --target sample
cat system/kept-190.jsonl sample/examples.jsonl | build/bin/sample gallery 0 0 0 0 0 workshop p4.m1 p4
```

The workshop is 12 m east and 8 m north of the gallery. Both are attached to a moon.
The gallery is 100 m above the moon's reference sphere. Run the same command with 5000 in place of the fourth zero to advance the clock. The workshop stays in place locally while the planet moves in the gallery's sky.

For standalone playback use Latentverse's `scene` command. It has no system generator or Qt dependency. Both programs accept `--resolve ID` and `--path ID`. The sampler adds placement in orbital and geographic frames to the shared scene definition.

## Entries

[The example](examples.jsonl) is a set of additional lines for kept system 190. The parent can precede or follow its child.
`frames::world()` registers `scene` as an explicitly named child of a star, planet, moon or another scene.
Give it one asset ID or one generator ID and a complete coordinate triple. Use source IDs beginning with an ASCII letter, followed by letters, digits, dots, slashes, underscores or hyphens. The word `none` and double dots are reserved. The IDs are data. This program opens no assets and runs no generator.

- `latitude`, `longitude`, `height` on planets and moons use degrees north (−90 through 90), degrees east (−180 through 180) and metres above the graph radius. Longitude defines the tangent axes even at a pole. The scene axes are east, up and south. There is no terrain correction.
- `x`, `y`, `z` use metres in the parent axes. A nested scene inherits those axes. The primary star is the system origin. A body's north pole is +Y and its zero meridian points along +Z at the equator.
- Named instances keep their own identity when they share an asset. A generator ID describes the intended source only. The sample program does not make towns, vehicles or other geometry.

## Request and result

```text
sample [--with=regional-ice] [--with=landscape] [--with=biosphere] FRAME X Y Z SECONDS RADIUS [--sources=irradiance] [--resolution=M] [--reality=ID --revision=ID] TARGET... < world.jsonl
```

The point is a local displacement from FRAME in metres. Time is signed simulation seconds since the generated snapshot. RADIUS is the nonnegative footprint radius in metres.
One JSON object echoes the request, identifies the frame's source for a scene, and lists targets in the requested order.

For a directly geographic scene, the `bodies.sample.geographic-anchor`
extension reports its resolved origin as `anchor.latitudeDeg`,
`anchor.longitudeDeg` and `anchor.heightM`. The longitude retains its sign
at 180° and defines the local axes even at a pole. The separate `metres`
field is the displacement from that origin. Cartesian frames omit `anchor`.
Check the anchor together with the catalogue revision when a temporary
scene ID may refer to more than one selection.

Every property reports a unit, a status and a value. An unavailable property reports a null value and a reason under `none`. The request can include both reality and generation revision. Each result can independently state its provider revision and method.
The top-level `resolutionM` echoes a requested filter width. The property reports the width actually used. A null `uncertainty` means there is no numerical error estimate.
The five frame and force providers below require radius zero. [Substrate](#sample-the-surface-material-and-cover) also supports local disks. Unknown entries and malformed requests fail on stderr with nonzero status.

| Property | Meaning |
| --- | --- |
| `bodies.offset` | Vector from the query point to the target origin in FRAME axes, metres |
| `bodies.distance` | Length of that vector, metres |
| `bodies.height` | Signed distance above a body's reference sphere, metres |
| `bodies.gravity` | Gravitational acceleration toward this body alone in FRAME axes, m/s², from its surface gravity and the inverse square of distance. Unavailable inside the sphere. |
| `bodies.irradiance` | Unattenuated flux from a target star on a plane facing it, W/m². Uses 1361 W/m² per solar luminosity at 1 au and inverse-square dilution. Unavailable at or inside the photosphere. |

Height and gravity apply only to bodies. Gravity excludes rotation, other targets and acceleration of the frame.
To include all illuminating stars, use `--sources=irradiance`. This option
is advertised by the `bodies.sample.irradiance` extension in `sample --schema`.
It adds `sources` alongside the requested targets. Each source has an ID,
offset, distance and normal irradiance evaluated at the same point and
epoch. The primary comes first, followed by any accepted
[wide companion](../system/README.md#optional-wide-companions).
A rejected candidate contributes no row. These are point observations.
With a nonzero footprint or an explicit filter the fields report
`unsupported`. Ordinary queries keep their original target list and omit
`sources`. No Ray scene or preview is required.

```sh
build/bin/system 406 --with companions --with climate --with places |
  build/bin/sample p1.m1 0 0 0 43 0 --sources=irradiance p1.m1
```

For a specific star, you can still request its ID as a target.
The sampler restores the optional generator profile from the exported primary and
uses the same nonrotating axes for either stellar frame.
[frames.cpp](frames.cpp) and [paused views](../looks/README.md#pause-the-system-at-a-shared-epoch)
share [the orbital and sidereal motion functions](../system/places.h).
It advances independent ellipses using the graph periods, with eccentricity capped at 0.99, and rotates each body around its own pole using its sidereal day.
These are illustrative trajectories. The graph describes a generated epoch, with no measured ephemeris or interaction between orbits.
The observer and target share a clock. Only translations below their nearest common ancestor enter the difference. Local coordinates use doubles throughout. The physical metre here is independent of the scale `looks` uses for Ray's ground. Queries that need an orbit with manually stated frame vectors fail explicitly.

## Envelope reference layer

`build/bin/system 278 --with places | build/bin/sample p7 0 0 0 0 0 p7`
reports `bodies.envelope-*` for the target's [global reference layer](../system/README.md#visible-layers-on-hydrogen-worlds).
Values are independent of the requested point. No local pressure, weather or
uncertainty interval is implied. The same query on p2 returns an unknown jet
spacing and p1 reports that the layer is inapplicable on exposed ground.

### Seasonal ice on a generated world

Read a sea-level climate trial in a specified radial direction. The
following vector points to 70° north on 276/p1.

```sh
build/bin/system 276 |
  build/bin/sample p1 0 0.9396926207859084 0.3420201433256688 0 0 p1 |
  jq '.targets[0]["bodies.column-seasonal-ice"]'
```

The [provider](season.h) uses the nearest 10° latitude, with ties
towards the pole. The same radial direction in an attached scene gives
the same result. A point at the body centre has no direction. The
observation's resolution is the meridional spacing of the climate grid.

`value` gives peak retained ice in kg/m² among supported trials.
Of 24 steps on this band, six support a calculation. Read `trials`
in model year order for starting temperature, water vapour pressure,
total water and retained ice, or a rejection reason. No supported
steps means no estimate. [Seasonal assumptions](../climate/README.md#seasonal-supply-for-an-ice-parcel)
include 80% relative humidity and no particle loss. The scenario
establishes neither local cloud cover nor optical depth. Its pressure
comes from the climate solver. The independent reference below uses
its own inputs.

### Ice at the query epoch

At 80° north on 704/p2, compare the same direction half a year apart.

```sh
for seconds in 0 12957624; do
  build/bin/system 704 |
    build/bin/sample p2 0 0.984807753012208 0.1736481776669304 "$seconds" 0 p2 |
    jq '.targets[0]["bodies.column-epoch-ice"]'
done
```

The [orbital replay](../climate/README.md#ice-at-a-simulation-time)
reports retained ice in kg/m². The zero-based `step` changes from
9 to 21. `yearFraction` measures elapsed time since northern spring.
`solarDeclinationDeg` follows the sky at the sample time. The trial
uses the nearest 10° band. It supplies no particle count or opacity.

### All climate latitudes at one time

```sh
build/bin/system 704 --with climate |
  build/bin/sample --with=regional-ice p2 0 0 0 36000 0 p2 |
  jq '.targets[0]["bodies.column-regional-ice"]'
```

The optional `bodies.atmosphere.regional-ice` extension runs one
spring-aligned climate year for the planet. The observer supplies no
latitude. Each of the 19 rows in `zones` uses the same step as a
directed epoch query. At 36,000 s, 12 lifts succeed and seven exceed
the model's water limit. Each success reports starting temperature in K
and total water and retained ice in kg/m². A failed lift carries its reason
and no mass. A missing climate solution leaves the entire field unavailable.

The unitless `value` counts supported rows including known zero. A count
of zero means no lift could be evaluated. Rows are evenly spaced in
latitude and represent unequal areas. The field supplies no optical depth.
With the option, every requested target gets the regional field. A directed
query also computes the independent point observation. Without the option,
only a target with a stated `level-ice-source` gets the field. See
[provider registration](../modules/README.md#inspect-provider-registration)
for the schema and [regional optics](../modules/weather/README.md) for a
comparison of local and area-weighted values.

### Atmospheric pressure reference

Supply a spherical pressure level in the host frame. This example uses
an explicit scenario on a groundless hydrogen planet.

```sh
build/bin/system 278 --set 'p7.level-pressure=100000 Pa' --set 'p7.level-radius=64000000 m' |
  build/bin/sample p7 0 0 0 0 0 p7 |
  jq '.targets[0] | with_entries(select(.key | startswith("bodies.column-")))'
```

The [reference provider](column.h) returns the stated pressure and radius
as `bodies.column-pressure` and `bodies.column-radius`. It estimates
`bodies.column-gravity` at 284.73 m/s² and `bodies.column-mass` at
351.21 kg/m² **above** that level. Gravity scales with inverse radius
squared outside the bulk sphere. The mass estimate uses pressure divided
by gravity and assumes a thin hydrostatic column. Below the bulk radius
the enclosed mass is unresolved. No weather, cloud height or landing
surface follows from this reference.

Without both values a hydrogen envelope's column remains unknown.
For retained gas over ground, omitting both selects the initial pressure
at the bulk radius. On 5158 p3 this gives 136,648 Pa before climate
adjustments. Supplying only one value leaves the pair unknown. Lost
or frozen air makes the column inapplicable. A conflicting stated level
leaves the result unknown. Query a point without a filter or footprint.
The reference is global and the uncertainty is unquantified.

### Gas bounds at one pressure level

Add temperature and water vapour bounds to the same scenario. These are
illustrative inputs. The generated world alone leaves them unknown.

```sh
build/bin/system 278 --set 'p7.level-pressure=100000 Pa' --set 'p7.level-radius=64000000 m' \
  --set 'p7.level-temperature-min=240 K' --set 'p7.level-temperature-max=250 K' \
  --set p7.level-water-fraction-min=0 --set p7.level-water-fraction-max=0.002 |
  build/bin/sample p7 0 0 0 0 0 p7 |
  jq '.targets[0] | with_entries(select(.key | startswith("bodies.column-")))'
```

| Observation | Inclusive bounds | Origin |
| --- | --- | --- |
| `bodies.column-temperature` | [240, 250] K | Stated |
| `bodies.column-water-fraction` | [0, 0.002] mole fraction | Stated |
| `bodies.column-water-pressure` | [0, 200] Pa | Ideal mixture, total pressure times each mole fraction |

Each pair needs both endpoints in ascending order or equal. A water
fraction of [0, 0] states dry gas. Missing or reversed endpoints leave
that interval unknown. Water partial pressure requires a valid fraction
and pressure reference and is independent of the temperature input.
Changing the query height still returns bounds for the reference level
alone. The sampler infers no vertical profile, full composition,
condensation or motion.

### Ice saturation at one reference level

The [ice reference](ice_reference.h) evaluates the pure-water
[IAPWS sublimation curve](https://iapws.org/public/documents/MdUFK/MeltSub2011.pdf)
for ordinary ice Ih, equation 6. Table 3 gives 8.94735 Pa at 230 K.
The entire temperature range must lie within 50 to 273.16 K. Outside
that range the comparison is unsupported. Other observations remain
available independently.

- `bodies.column-ice-equilibrium` gives the equilibrium vapour pressure
  at the low and high temperatures in Pa. This needs no water fraction.
- `bodies.column-ice-ratio` divides the low water partial pressure by
  the high equilibrium pressure and the high partial pressure by the low
  equilibrium pressure. This treats the two input intervals independently.

In the scenario above equilibrium spans 27.27 to 76.01 Pa, and the
ratio spans 0 to 7.33. Both undersaturation and supersaturation fit
the inputs. Raising the lower water fraction to 0.001 lifts the lower
ratio to 1.32. These bounds include only the specified input ranges.
They exclude fit uncertainty, other phases and nonideal mixture effects.
A supersaturated estimate alone supplies no particle inventory.

### Dry ascent

`bodies.column-ice-lift` tests where a parcel *could* become
supersaturated. [Lift](lift.h) and [ice inventory](stock.h) share two
[dry gas observations](carrier.h), `bodies.column-molar-mass` in g/mol
and the dimensionless `bodies.column-dry-exponent`. On 276/p1 the
initial atmosphere supplies both, along with pressure, radius and
gravity. State the temperature and water vapour bounds for the trial.

```sh
build/bin/system 276 \
  --set 'p1.level-temperature-min=240 K' --set 'p1.level-temperature-max=250 K' \
  --set p1.level-water-fraction-min=0.001 --set p1.level-water-fraction-max=0.002 |
  build/bin/sample p1 0 0 0 0 0 p1 |
  jq '.targets[0] | {massGmol: ."bodies.column-molar-mass".value,
      exponent: ."bodies.column-dry-exponent", top: ."bodies.column-ice-lift".levels[-1],
      iceKgM2: ."bodies.column-ice-stock".value}'
```

The dry gas has a mean molar mass of 28.0164 g/mol and an exponent
near 0.285397. At half pressure the dry parcel reaches 196.92–205.13 K.
The two [ice inventory trials](#suspended-ice-and-optical-depth) include
latent heating and retain about 0.00100 and 0.01902 kg/m².

The [molecular column](../system/molecular.h) must follow from retained
gas, consistent mole fractions and mean mass, pressure and gravity at
the initial ground reference. A stated molecular count skips validation
and leaves both estimates unknown. Climate adjustments and seasonal ice
use a separate reference.

The model divides the molar gas constant by the mole-weighted mean
heat capacity at constant pressure. It normalises the rounded fractions
and holds heat capacities fixed near 250 K throughout ascent. Nitrogen
and carbon dioxide use the [climate model's](../climate/climate.h)
1,040 and 790 J/(kg K), respectively, converted to molar units. Methane
uses 34.6 J/(mol K), the midpoint of the [NIST tabulation](https://webbook.nist.gov/cgi/cbook.cgi?ID=C74828&Mask=1&Units=SI#Thermo-Gas)
at 200 and 298.15 K.

State `level-dry-exponent` to change the cooling rate while keeping
the initial mass. Stating `level-molar-mass` selects a separate gas.
Even an equal mass leaves the exponent unknown until supplied. Stating
both values at full precision changes their origin from `follows` to
`stated` and preserves all nine dry levels and both ice histories.
At a separate pressure level, including on a giant, supply both values.

```sh
build/bin/system 5775 --set 'p5.level-pressure=100000 Pa' --set 'p5.level-radius=65650000 m' \
  --set 'p5.level-temperature-min=240 K' --set 'p5.level-temperature-max=250 K' \
  --set p5.level-water-fraction-min=0.0001 --set p5.level-water-fraction-max=0.0002 \
  --set 'p5.level-molar-mass=2.3 g/mol' --set p5.level-dry-exponent=0.28 |
  build/bin/sample p5 0 0 0 0 0 p5 |
  jq '.targets[0]["bodies.column-ice-lift"].value'
```

The [calculation](../modules/weather/lift.h) uses the
[dry Poisson relation and hydrostatic balance](https://courses.ems.psu.edu/meteo300/book/export/html/2).
For pressure fraction `q = 2^(-i/8)` at indices 0 through 8, the
temperature is `T0 q^k` and the rise in metres is
`R T0 (1 - q^k) / (M g k)`. Here M is in kg/mol, R is the molar gas
constant and k is R divided by the molar heat capacity at constant
pressure. Each entry in `levels` reports `pressurePa`, the intervals
`temperatureK` and `riseM`, and the dimensionless `iceRatio` using
the same ice curve as the single reference. The colder endpoint gives
the smaller rise and the larger saturation ratio at fixed water content.

| Result | Interpretation across the nine samples |
| --- | --- |
| dry | Both water bounds are explicitly zero |
| above | At least one lower ratio bound exceeds one |
| possible | An upper bound reaches one and no lower bound exceeds it |
| below | All upper bounds are below one with some water allowed |

Missing inputs leave the profile unknown. Atmospheric loss or freeze-out
makes it inapplicable. Decline the entire profile outside the ice curve,
above 1% water by mole or beyond a rise of 1% of the reference radius.
These are model limits, not accuracy bounds. Gravity, heat capacity and
carrier molar mass stay fixed. Water remains mixed even past saturation.
The model ignores latent heat, depletion and vapour loading, which can
matter especially in light gases. No clouds or optical depth are implied.

### Regional ice layer

```sh
build/bin/system 704 --with climate --set p2.level-ice-source=regional \
  --set 'p2.level-east-wind=25 m/s' --set 'p2.level-ice-extinction=0.25 m2/kg' |
  build/bin/sample p2 0 0 1 36000 0 p2 |
  jq '.targets[0] | ."bodies.column-ice-supply", ."bodies.column-ice-sheet"'
```

This selects the regional provider automatically. The equatorial probe
returns zero drawn depth and `probe.supplyStatus` of `unsupported` with
a reason. A supported parcel can also have zero depth. Check the status
before drawing conclusions about the atmosphere. The planet's seasonal
source excludes any supplied parcel, individual latitude, particle
model or upper wind. A lack of supported estimates excludes the layer.

Each successful trial owns the area halfway to each adjacent latitude,
clipped at the poles. Its fraction of the sphere is half the difference
of the sines of its two boundaries. The [budget](../modules/weather/budget.h)
weights the mass by that fraction and divides by supported area only.
At 36,000 seconds, 12 latitudes on 704/p2 represent 42.64% of the sphere
and average 3.713 kg/m². This fraction describes model support. Actual
cloud cover is unknown.

The [coarse mask](../modules/weather/regional.h) uses one continuous
pattern. Neighbours share the smaller edge amplitude and spend the
remaining depth inside each cell. The budget accounts for bilinear
filtering at the edges. Zero and unsupported cells receive no ice.
After rounding the 16-bit map, one peak scale conserves its total.
Very faint traces can still disappear in individual pixels.

The layer uses one height and width from the first two moments of
the ice mass over all supported slabs. Local differences in height
are lost. Fine detail and wind use a common scale throughout the
orbital year. Each simulation step can change the selected supply.
Use the [single band](#a-seasonal-ice-band) for a local profile.

### A seasonal ice band

A host can select one latitude for the whole scene. For example, inspect
the sheet at the equator while taking the ice supply from 80° north.

```sh
build/bin/system 704 --with climate --set 'p2.level-ice-latitude=80 degree' \
  --set 'p2.level-east-wind=25 m/s' --set 'p2.level-ice-extinction=2 m2/kg' |
  build/bin/sample p2 0 0 1 0 0 p2 | jq '.targets[0]["bodies.column-ice-sheet"]'
```

The [band provider](epoch_ice.h) runs the epoch trial at the selected
10° grid latitude even when the probe lies elsewhere. Its output
`bodies.column-band-ice` is a retained mass per area. The sheet carries
`band.latitudeDeg`, zero-based `band.step` and `band.iceKgM2`. Expect
positive peak depth and zero depth at this probe. Supplying any parcel
inputs alongside the latitude is unsupported. Missing steps stay absent.

The band runs 5° either side of the selected latitude, clipped at the
poles. The band mass is the supply before additional loss. Its coarse
map mean equals the optical provider's depth after loss. Integrate the quantised, bilinearly
filtered mask with spherical area weights. The margins allow the filter
to reach zero at each boundary. The mask has 1,024 rows and 2,048 columns,
falling to 1,024 columns from 60° and 512 from 80° in either hemisphere.
The shape and fine detail are illustrative. The trial estimates neither
horizontal coverage nor particle sizes.

For this seasonal source, `level-east-wind` is the speed at the bulk
equator. Divide by the bulk radius to obtain the angular speed. The
same radius sets the band spacing. Otherwise a change of cloud height
would change the computed drift for every second since the origin.
The centroid, thickness and peak depth still follow the current step.

To keep wisps in place when the thickness changes, compute the angular
width of each resolved slab in the same spring-aligned year. Divide
its thickness by the radius at its centroid. Use 32 times the mean of
those widths as the target angular period of the detail mask, with the
even rounding below. A rejected or unresolved step contributes no width.
The current step must itself resolve a slab for detail to appear. The
24-step inventory can still change abruptly. During continuous preview
the existing masks drift until the next full scene update.

### Suspended ice and optical depth

The [stock provider](stock.h) uses the dry ascent as a pressure grid.
It follows two parcels, one starting warm and drier, the other cold
and wetter. Both start with all water in the gas. The two values of
`bodies.column-ice-stock` are the resulting masses of suspended ice
in kg/m², in increasing order. They describe two scenarios. They do
not bound all possible histories. Read `cases` to see the initial
conditions, total water, final temperature and ice centroid for each.

Each case has nine `levels` on the same `pressurePa` grid as the dry
lift. Read `riseM` above the reference radius and `temperatureK` after
saturation adjustment. The initial adjustment can warm the parcel at
zero rise. The two parcels can reach different heights at equal pressure.
`iceMassFraction` is the local mass of ice divided by the mass of dry
carrier and all water. Each level's `iceKgM2` is its contribution to
the column integral. Multiply the fraction by half the pressure drop
on each adjoining interval, sum the products and divide by gravity.
Only one interval contributes at either endpoint. The nine contributions
sum to the case's `iceKgM2` and weight its `centroidM`. A clear trial
still supplies all nine samples with zero ice. An unavailable inventory
has no cases.

The [calculation](../modules/weather/stock.h) expands the dry gas
between successive pressures. At each level it solves for equilibrium
with the ice curve above. Per mole of dry carrier, let n = x/(1−x)
be the total water in moles and c the amount in ice. The water pressure
is p(n−c)/(1+n−c). Deposition warms the parcel by
L Mᵥ (c−cₚᵣₑᵥ) k/R, using the water molar mass and a constant
[heat of sublimation](https://polarmet.osu.edu/jbox/pubs/Box_and_Steffen_2001_Sublimation_JGR.pdf#page=4)
of 2.834 MJ/kg. Bisection keeps c between zero and n. Integrate the ice
mass fraction against dp/g by trapezoids. Weight height by that same
mass. The carrier alone supplies heat capacity and sets the pressure
scale. All particles are retained. There is no nucleation delay,
entrainment, precipitation or exchange with the surface.

The [supply provider](supply.h) selects the lesser suspended mass of
the two trials, or the parcel at a selected seasonal latitude. Two dry
trials give zero. If only one forms ice, supply remains unknown.
`bodies.column-ice-supply` records the source, pressure reference radius
and nine samples before any additional loss.

The [optics provider](ice_optics.h) returns the mean vertical optical
depth over the source area in `bodies.column-ice-optics`. It needs no
wind. For positive supply choose one of two assumptions.

* State `level-ice-extinction` in m²/kg to retain all ice and prescribe
  extinction. Zero makes the ice transparent.
* State `level-ice-retained` between 0 and 1 and `level-ice-particles`
  in `1/m2` after loss. Zero retention removes the entire supply. Omit
  the count or set it to zero in that case. A positive count with no
  remaining mass is inconsistent. Mixing both methods is unsupported.

For suspended mass M in kg/m² and count N per m², assume equal solid
water ice spheres of density ρ = 916.7 kg/m³. Their radius is
r = (3M / (4πρN))^(1/3). The [geometric optics estimate, equation 1](https://acp.copernicus.org/articles/24/8085/2024/)
integrated through the column gives depth 3M / (2ρr), equivalently
2πr²N. The [visible-band study](../modules/weather/particles.h)
rejects radii below 20 µm. This is our cutoff. Neither the particle
count nor survival fraction follows from the climate trial. The single
fraction applies equally to every pressure sample, preserving the
centroid and relative profile. The model omits nucleation, size
distributions and settling.

For positive depth the [sheet provider](sheet.h) needs either
`level-east-wind` in m/s at the equator relative to the host or
[drift from ascent](#drift-from-ascent). Zero speed is stationary.
Omitting both leaves the map unknown even with measured depth.

When the lesser trial retains ice at two or more heights, use the same
trapezoid mass contributions to estimate the height variance about the
centroid. A uniform slab of full width w has variance w²/12. Start with
that equivalent width and shorten it symmetrically if either face would
leave the ascent from the reference to half pressure. The centre and
integrated optical depth stay fixed. The optional `thicknessRatio` is the
resulting full width divided by the bulk body radius. With one occupied
height the spread is unresolved and the sheet stays thin. The provider
also retains a thin sheet if a face would touch the body or exceed twice
its radius.

For a resolved sheet, the optional `profile` describes the sampled ascent
from the level before ice first appears (or the first level if already
icy) to the top. Both faces must lie above the body and within twice its
radius. The nested `radiusRatio` and `thicknessRatio` give the midpoint
and full width in bulk radii. The outer fields still describe the uniform
slab. For a clear first sample followed by ice, revision 8 solves for
the first saturation height along the dry ascent. The profile starts
there. If ice already exists at the surface, the uniform fallback
still applies when it fits.

Read `profile.fractions` from bottom to top. Each of four equal height
bins receives its share of the vertical optical depth. Interpolate height
and ice mass fraction linearly in pressure between successive levels.
Split each pressure interval at bin edges and integrate the ice fraction
against pressure drop. When the first ramp starts at saturation, spread
its original pressure weight over the shorter ramp. The total mass stays
the same. Normalising by the total cancels the common gravity
and mass extinction. Neither shape establishes a local cloud base.

For example, add `--set 'p5.level-east-wind=150 m/s'` and
`--set 'p5.level-ice-extinction=6 m2/kg'` to the 5775 command above
and inspect `bodies.column-ice-sheet`. Five occupied levels give an
equivalent width of 1,872 m. The upper limit reduces it to 1,619 m
around a centroid 3,238 m above the stated pressure level. The wider
sampled interval puts about 4%, 22%, 35% and 39% of the depth in its bins.

The [spherical field](../modules/weather/sheet.h) distributes this mean
over a 512 × 256 global mask. The seed and host select the pattern. Rotation
and wind set a characteristic band spacing when both are available.
The provider integrates each quantised row's linear interpolation weight
over the sphere and gives each pole a single value at all longitudes.
This conserves the coarse mean before fine detail and GPU compression.
`bodies.column-ice-sheet` gives the peak vertical depth of the coarse
mask. Its `probe.opticalDepth` reports that depth along the direction of the
sample point in the rotating body frame. For instance,
`build/bin/sample p5 1 0 0 36000 0 p5` probes the equator at 90° east.
At the centre or without a direction on the target, the probe defaults
to 0° north, 0° east. Bilinear sampling wraps longitude and extends the
edge rows to the poles. It uses the original mask before GPU compression.

By default the entire mask drifts at `driftRadPerSec`. Divide the wind
by the radius at the ice centroid for a supplied parcel, or the bulk
radius for a seasonal band. Multiply by the absolute epoch in seconds
and wrap to ±π to get `phaseRad`. Returning to an epoch restores its phase.

The provider accepts a second speed for the upper half of a four-bin
profile. Try `--set 'p5.level-upper-east-wind=-75 m/s'` with the
150 m/s example. The top two bins move west at half the angular speed
of the bottom two. Both speeds use the same reference radius. Read
`upperDriftRadPerSec` and `upperPhaseRad` for the second motion. Zero
holds the upper bins still. Without a profile the provider reports that
only the lower wind applies. The lower wind still sets band spacing.
Changing the upper wind leaves both masks and the four fractions fixed.
This is a prescribed change of speed at mid-height. It does not predict
wind or mixing.

For one shared outline, set `level-ice-deformation` between 0 and 1
with a resolved profile and two winds. Zero moves the outline rigidly
at the mean angular rate. Omit the property to retain independent
translations of the same pattern.

Let D be lower minus upper angular rate, t the epoch in seconds, y
the sine of latitude and k the stated amount. The eastward displacement
of a row in radians is

    meanRate*t + 0.028*k*sin(11*D*t)*sin(11*y) + 0.009*k*sin(19*D*t)*cos(23*y)

The three time-dependent coefficients are `flow.phaseRad` (wrapped),
`flow.sineRad` and `flow.cosineRad`. These illustrative frequencies
give a bounded bend. The maximum departure from the mean speed is
(0.028 × 11 + 0.009 × 19) × |D| = 0.479 × |D| at full strength,
so every row moves within the two wind speeds. Translating each row
preserves its integral, including a seasonal band's clear margins.
Both heights now have identical coarse optical depth. Fine structure
still travels at the two wind speeds. Negate both tiled coordinates
of the upper sample to rotate its detail by half a turn.

For a resolved slab, `detail` describes a second 512 × 512 repeating
mask. For a supplied parcel its period targets 32 slab widths at the equator. Divide the
centroid circumference by this period and round to the nearest even
`repeats` between 2 and 16,384. Use half as many periods from pole
to pole. Warped noise at several scales produces illustrative wisps.
Opposite ranks in the tile sum to 255, so its mean multiplier is exactly
one before compression. The product with the coarse mask can still
change the area mean slightly.

`probe.resolvedDepth` includes this detail. Multiply the coarse depth
by twice the linearly sampled tile value in [0,1]. Blend that multiplier
back to one toward the poles using `smoothstep(0, 0.1, cos(latitude))`
as the weight on the detail. Without deformation both masks share the same phase in each half. The
resolved depth can reach twice the coarse peak. These textures and the
uniform slab do not predict local cloud boundaries or particle supply.

With two winds the probe also returns `lowerOpticalDepth` and
`upperOpticalDepth`, the full coarse mask sampled at each phase before
weighting. Multiply the first by the sum of fractions 0 and 1 and the
second by the sum of fractions 2 and 3. Their sum is `opticalDepth`.
Use the same weights for `lowerResolvedDepth` and `upperResolvedDepth`
to obtain `resolvedDepth`. The mask peak bounds the combined coarse
column even when the two maxima move apart.

### Local ice profile bounds

Try `--set p5.level-ice-taper=0.75` on the supplied 5775 parcel with
one wind. A [single seasonal band](../modules/weather/README.md#vary-the-thickness-of-one-band)
also works. The experiment requires a four-bin profile and fine detail.
Regional sheets, a second wind, slip and deformation are unsupported
with this setting, even when the supplied amount is zero.

`bodies.column-ice-sheet.taper` records the stated maximum reduction
in thickness, a fraction from 0 to 0.75. Omit the setting to omit the
local bounds. Zero reports the full profile interval. A clear sheet
with zero global depth has no profile or probe.

Let `d` be the bilinear fine tile sample in [0,1] at the wind phase,
before polar fade. The detail weight `w` is the same smoothstep used
for resolved depth. Number the four equal bins from 0 at the bottom.
In units of the original profile thickness, the model computes

    inset = taper * w * (1 - d)
    centroid = sum(profile.fractions[i] * (i + 0.5) / 4)
    base = inset * centroid
    top = 1 - inset * (1 - centroid)

Read `probe.insetFraction` for the inset. The sampler reports the two
geometric bounds as `probe.baseRadiusRatio` and `probe.topRadiusRatio`
in bulk radii measured from the body centre. Both use the nested
`profile` interval. The outer slab, masks and profile shares stay fixed.
Divide each bin's extinction per metre by `1 - inset` to preserve
`probe.resolvedDepth` and its optical centroid. Zero depth means
no ice, even where the geometric bounds span a finite interval.

### Drift from ascent

Try a regional layer at two orbital dates, 36000 and 12957624 seconds.

```sh
build/bin/system 704 --with climate --set p2.level-ice-source=regional \
  --set p2.level-wind-source=ascent --set 'p2.level-ice-extinction=0.25 m2/kg' |
  build/bin/sample p2 0 0 1 36000 0 p2
```

Read `ascentWind` on `bodies.column-ice-sheet`. Assume a parcel starts
co-rotating at pressure radius *r₀* and rises at fixed latitude with
no external torque. Conservation of angular momentum gives a drift
relative to the body of *Ω ((r₀/r꜀)² − 1)*, where Ω is the positive
spin rate and *r꜀* is the ice centroid radius. This gives westward
drift. It omits lateral circulation, drag and changes in latitude.
Missing spin leaves the estimate unknown. Stating both a speed and
a source for the same wind is unsupported.

For a supplied parcel use the lower stock trial and quote speed at
the centroid. For a seasonal band or region, weight each supported
centroid by ice mass over the year. Regional mass also accounts for
the area with support. `profiles` counts contributing steps. This keeps
one angular rate through changes in seasonal ice height. Seasonal speeds
use the bulk radius. To replay either case replace the source with
`level-east-wind` set to the signed `speedMps` in m/s. `speedRadiusM`
is the radius for this conversion. Upper drift is a separate choice.

When combining this estimate with `level-ice-slip`, the first lift
ends at the centre of the lower half. Use `driftRadiusM` in place
of the centroid in the angular rate formula above. The second lift
begins at that same radius. At full slip the upper rate therefore
matches one torque-free lift directly to the upper centre. The speed
conversion radius stays unchanged so a stated speed can replay both
halves. With no slip input, `driftRadiusM` equals `centroidRadiusM`.

### Upper drift from ascent

Use `--set p5.level-ice-slip=1` with the lower wind in the supplied
parcel example. Omit `level-upper-east-wind`. Revision 8 estimates a
second angular rate from the body's sidereal day and the separation
between the centres of the lower and upper halves. The same option
works for a seasonal band.

At fixed latitude, the distance to the spin axis scales with radius.
For a parcel with no external torque the
[axial angular momentum](https://atmos.uw.edu/~david/Geen_etal_2020_inpress.pdf#page=10)
per unit mass is conserved. With spin Ω and lower body-relative angular
speed ω, the upper body-relative rate in this trial is

```text
ω + slip × (Ω + ω) × ((lowerRadiusM / upperRadiusM)² − 1)
```

Zero slip locks the two halves together. One gives the torque-free
limit. Intermediate values interpolate between those cases. The
fraction is a scenario input. It cannot tell us the actual torque,
vertical mixing or horizontal pressure gradients.

Inspect `momentum` for the fraction, spin in rad/s, both radii in metres
and the number of contributing profiles. For a seasonal source we average
each radius over resolved profiles in calendar order. The instantaneous
ice inventory still changes. Using a fixed pair for the year's motion
prevents a new layer height from changing all earlier displacement.
For a positive optical depth, competing upper inputs or a missing profile
with requested slip are unsupported. The lower wind remains required.

## Surface at a point

Within a rigid hierarchy the sampler composes the local transforms up to
the common ancestor. A missing rotation period can prevent locating a
star at a nonzero epoch while leaving body-relative height and shoreline
available. Missing gravity makes acceleration unknown independently of
light. Inspect each measurement's `status` and `none` reason. Invalid
scene coordinates, missing targets and failed registrations still reject
the query.

The sampler projects the point radially onto the target body. The result describes
that surface even when the point is above it. A query at the centre has no
direction. The scene time affects the projection through the frame transforms.
The [sea material model](../system/README.md#sea-material) uses a static climate
estimate equivalent to `system --with climate`.

```sh
echo '{"id":"star","seed":10}' | build/bin/sample p13 0 0 5000000 0 0 p13
cat system/kept-190.jsonl sample/examples.jsonl | build/bin/sample harbour 0 0 0 0 0 p12
```

The first surface has complete ice coverage. `bodies.sea-covered` is 1,
`bodies.sea-phase` is `solid`, and `bodies.sea-density` and `bodies.sea-index`
report ice reference values. `bodies.sea-rms-slope` carries the assumed
per-axis optical roughness for a continuous solid sea. A known solid excludes
liquid surface tension. A known liquid excludes solid roughness. Both
exclusions have status `inapplicable`, as do all sea fields on a body
without ground.
The second body has partial coverage. A scene named `harbour` gives no evidence
of a shoreline. Coverage and material properties remain `unknown` with an explanation. For a known
dry body the sampler returns 0 for coverage and null material properties.

At a covered point, `bodies.sea-solid-density` gives the solid reference in
`kg/m3` independently of `bodies.sea-phase`. A liquid water site can supply
both a liquid density and the density of a hypothetical ice sample.
Neither density is available at a dry point or where coverage is uncertain.

A host can supply its own point coverage before calling
[`registerSea`](sea.h). The provider must cover planets and moons and return
a dimensionless 0, 1 or a missing value. It receives the same frame,
displacement, time and footprint as the material query. Reference values at
covered points retain the limitations in `note`. They cannot establish a
local melt, salinity, temperature or wave field.

## Sample the surface material and cover

The `bodies.sample.substrate` extension estimates what covers a patch of
ground. It runs without Life, a terrain probe or a renderer. Compare a mineral
planet and a dry icy moon from the kept system with a continuous frozen sea
from the generator.

```sh
for body in p5 p4.m1; do
    build/bin/sample "$body" 0 0 1 0 8 --resolution=1 --reality=kept-190 --revision=1 "$body" < system/kept-190.jsonl
done
echo '{"id":"star","seed":10}' | build/bin/sample p13 0 0 1 0 8 --resolution=1 --reality=generated-10 --revision=1 p13
```

Use the body or an attached scene as the frame. The examples project the
positive Z direction onto the surface at epoch zero. The radius of each
disk is 8 m and the requested filter width is 1 m. Set radius to zero for
a point. Inspect the returned identity, provider revision, status and
validity before comparing values.

| Property | Meaning |
| --- | --- |
| `bodies.substrate-material` | `mineral` or `ice` from the dry relief estimate, or `water` on a continuous water sea |
| `bodies.substrate-phase` | Assumed `solid` on dry terrain. On water, the estimated `solid` or `liquid` phase |
| `bodies.substrate-slope` | Dimensionless rise over run at the centre, from differences across half a degree of dry relief. The field reports that baseline in metres |
| `bodies.substrate-cover` | Dimensionless estimated area fractions in the order **exposed base, outcrops, blocks, chips, fines**. They sum to one |
| `bodies.fragment-area` | Tangent disk area in m² assigned to blocks, chips and fines, in that order, before placement |
| `bodies.shore-fragment-area` | Potential areas in the same order for a dry mineral footprint on a rocky shore, when the terrain probe supports footprints |

A positive footprint radius is required for area. The two estimates have
different sources. On a partial sea the broad substrate remains unresolved.
The shore provider uses the same [mineral contact rule](../modules/substrate/placement.cpp)
as region placement with the survey's filter and grade. All five samples
must be dry. An inundated centre is inapplicable. A dry centre with a wet
neighbour leaves the exposed area unknown. Neither radius nor filter can
exceed 128 m.

The shore result is the upper estimate for this partition before screening
by soil fines or organic cover. Five dry samples cannot rule out water
between them. The area uses a tangent disk, whereas placement selects
individual fragments in square cells under additional clearance and
budget constraints. Neither estimate establishes a loose depth, mass,
resistance or count of visible fragments.

The dry estimate uses [the terrain source](../modules/surface/relief.h)
and the host's composition. In vacuum it requires a derived `thermal-peak`.
Other dry hosts require a supplied uniform `surface-temperature`. Both
that temperature estimate and the equilibrium `balance` must be below
170 K for the dry ice estimate or 1,000 K for the dry mineral estimate.
These conservative cutoffs bound the two reference models. They cannot
predict melting, sublimation or the retention of volatiles. A conflicting
water estimate rules out dry ice, and bodies able to retain an atmosphere
also need a frozen water estimate. If these checks fail, the dry material,
phase, grade and area shares remain unknown. The dry ice label leaves
its chemistry unresolved. The continuous frozen sea has a known
constituent. Its grade remains unknown and its cover estimate explicitly
assumes level support. Liquid water and gas envelopes have no applicable
solid cover. Partial sea coverage leaves the local substrate unknown, even
on a body with a named coast. Missing physical inputs leave dependent
values unavailable. A null uncertainty means no error bound has been established.

The [distribution model](../modules/substrate/distribution.h) partitions
area once. Steeper ground carries less loose material and the ice estimate
favours larger pieces. These are adjustable assumptions. Two static fields
vary the loose share and fragmentation at 32 m and 2 m scales in body
coordinates. A wider filter attenuates the local variation. A disk averages
32 equal-weight samples using the broad centre grade. Changing the epoch
or viewing distance leaves a body-fixed site unchanged. The default filter
is 1 m. The model supports filter widths through 128 m, disk radii through
the smaller of 128 m and 1% of body radius, and body radii through 10¹⁰ m.

Each dry query constructs the relief shape once and evaluates four heights
for grade. The current shape can hold up to 520 craters, each checked at
all four heights. Cover and grade share the result within one graph sample.
Before sampling a whole map, reuse the immutable shape across a batch
keyed by body identity, generator revision and resolved terrain inputs.

Use the estimates for comparison. They provide no measured rock sizes,
individual placements, collision surface, sublimation, or wind transport.
The point queries below report independent thermal and illumination
evidence where available.

## Sample emitted heat at a point

The optional [thermal sampler](thermal.h) uses the system's
[dry vacuum model](../system/thermal.h). No renderer, map, terrain
probe or display is needed. Try the same planet at noon and midnight.

```sh
for longitude in 0 180; do
  {
    build/bin/system 109 --with climate
    printf '{"id":"site","kind":"scene","parent":"p4","asset":"survey/reference","latitude":0,"longitude":%s,"height":0}\n' "$longitude"
  } | build/bin/sample site 0 0 0 0 0 p4 |
      jq '.targets[0] | with_entries(select(.key | startswith("bodies.thermal-")))'
done
```

| Point observation | Unit | Meaning |
| --- | --- | --- |
| `bodies.thermal-incidence` | Dimensionless | Cosine between the outward radial normal and the host-centred direction to the primary, clamped to [0, 1] |
| `bodies.thermal-flux` | W/m² | Emitted power per unit area, `thermal-base + thermal-solar × incidence` |
| `bodies.thermal-temperature` | K | Blackbody temperature corresponding to the emitted flux |

At epoch zero, 109 p4 emits about 1,600,591 W/m² at 0° longitude and
140.77 W/m² from internal heat on the opposite meridian. Annual mean
illumination sets the normal flux. The query epoch determines its angle.
A stated uniform temperature makes the solar term zero. Flux and temperature
then remain available even if the primary direction is unknown.

The extension `bodies.sample.thermal` requires registered `bodies.offset`
vectors in metres for the primary, planets and moons. It is omitted without
the thermal model. Use the host body or an attached scene as FRAME. Only
the radial projection onto dry, exposed ground in vacuum is supported.
Footprint averaging, adjustable filters and positions within 1 µm of the
centre are unsupported. The reference assumes unit emissivity and omits
companions, terrain shadows, heat storage and transport. Temperature is a
model estimate with no quantified uncertainty.

## Compare a shoreline with Ray's terrain

When Ray is available, build its CPU probe and configure the sampler with
the executable's absolute path. The world file has no control over the
choice of executable. Run these commands from the Bodies checkout with
Ray beside it.

```sh
cmake --build ../ray/build --target wind_fetch
export SPLATIVERSE_TERRAIN_PROBE="$(realpath ../ray/build/wind_fetch)"
build/bin/sample --schema | jq '.providers[] | select(.name|startswith("ray.terrain."))'
{
  cat system/kept-190.jsonl
  echo '{"id":"site","kind":"scene","parent":"p12","asset":"survey/reference","latitude":27.697865396337683,"longitude":-86.86737370363295,"height":0}'
} | build/bin/sample site 0 0 0 0 0 p12 |
    jq '{shoreline, prior:.targets[0]["bodies.sea-covered"], rendered:.targets[0]["ray.terrain.sea-covered"]}'
{
  cat system/kept-190.jsonl
  echo '{"id":"site","kind":"scene","parent":"p12","asset":"survey/reference","latitude":27.694,"longitude":-86.873,"height":0}'
} | build/bin/sample site 0 0 0 43 100 --resolution=16 --reality=showcase --revision=one p12 |
    jq '{reality,revision,seconds,radius,resolutionM,share:.targets[0]["ray.terrain.wet-share"],points:.shoreline.points}'
unset SPLATIVERSE_TERRAIN_PROBE
```

The [optional shoreline adapter](../modules/surface/shoreline.cpp) runs
the configured CPU executable with `--forms` once per sampler process,
including for `sample --schema`. The executable can advertise both terrain
queries by writing this JSON object to standard output and exiting successfully.

```json
{"ray.terrain":{"point":["1"],"footprint":["1"]}}
```

Each array lists supported protocol versions as strings. Point version
`"1"` enables `bodies.surface.shoreline`. Footprint version `"1"` additionally
enables `bodies.surface.footprint` when point version `"1"` is present.
Consumers can check `providers[].name` in the assembled sample schema.
If the executable is unavailable, discovery fails or point version `"1"`
is missing, the sampler publishes only its independent physical providers.
Discovery allows 500 ms and 16 KiB of output.

Both terrain queries require known partial sea coverage and a compatible phase.
Use the queried body as FRAME with body-local Cartesian metres, or any scene
attached to it with a local displacement. Nested scenes follow their host's
motion. Other targets remain inapplicable. The frame resolver uses the graph
radius and scene height to place geographic anchors. A move straight up
preserves the exact anchor coordinates, including the longitude at a pole.
At an exact Cartesian pole with no authored meridian, longitude defaults
to zero. Within 1 µm of the body centre the direction is unsupported.

The adapter projects the resulting direction radially onto the same
[plate terrain variant](../modules/surface/plates.h) as `looks`. The
`shoreline` location describes the centre of this **surface** footprint.
It can differ from the scene's `anchor`. The result says nothing about
immersion at the query altitude. Footprint distances use the terrain
proxy's `referenceRadiusM` independently of the graph radius.
The default 2 m filter and a 100 m radius match Ray's `site-sample`.
Use `--resolution` to request a filter width from 0.01 to 100000 m.
This static model ignores lakes and local clearing overrides.

On 190 p12 the physical sea fraction is 0.111434. The terrain variant
`1-plates-sea0.11` uses 11% and a 6,371,000 m reference radius. At the
example point the probe returns 1 with 18.68 m of water. Try latitude
27.6936909 and longitude −86.8752053 for a dry point. Both leave the
physical `bodies.sea-covered` and local material properties unresolved.

At radius zero, `ray.terrain.sea-covered` reports a single measurement.
For positive radii up to a quarter circumference, `ray.terrain.wet-share`
counts the fraction of five points at or below sea level. The second
example identifies the supplied catalog as `showcase` revision `one` and
samples a 100 m radius at 43 seconds with a 16 m filter. It returns 0.2
because only the eastern point is wet. Change `site 0 0 0 43 100` to
`site 100 0 0 43 100` to move the centre 100 m east in the scene. The
same filter then finds three wet points and returns 0.6. The area covered
within the circle remains unknown. The identity labels travel with the query. The JSONL
input determines which world is sampled.

The `shoreline` object records the body, epoch, both fractions, filter,
terrain, probe revision, coordinates, heights and depth. For a footprint,
`shoreline.points` lists individual observations in center, east, west,
north and south order. Offsets follow great circles from the anchor.
After discovery, a measurement uses one probe process with a two-second
and 16 KiB limit. Each response must still confirm the requested projection,
version, coordinates and filter. A failed or inconsistent measurement
gives a null value and a reason for the registered property. With
the variable unset there is no probe process, provider or evidence.

## Compare local ground shape across scales

The [landform module](../modules/landform/README.md) registers seven
`bodies.site-*` fields independently of Life. Request a positive radius.
The centre and four cardinal heights share a reference sphere, epoch and
filter. Use `resolutionM` and `validity` on each result. The centre can
be resolved more finely than the shape of its surroundings.

For example, run these queries from the Bodies checkout with the terrain
probe configured as above.

```sh
for radius in 8 128; do
    printf '%s\n' '{"id":"star","seed":5158}' \
      '{"id":"site","kind":"scene","parent":"p3","asset":"survey/reference","latitude":22.6988859,"longitude":-152.00633646514154,"height":0}' |
      build/bin/sample site 0 0 0 0 "$radius" --resolution=2 p3
done
```

The elevation stays near 255.49 m. Across a 16 m diameter the gradient
is 13.26% downhill toward 73.85° and the elevation Laplacian is positive.
Across 256 m it is 7.82% toward 68.70° and the Laplacian is negative.
The small hollow lies on a broader convex slope. Flow paths and horizon
shelter require additional observations.

Dry relief uses the unscaled analytic surface with half-degree source
support. Try `build/bin/sample p5 0 0 1 0 8 p5 < system/kept-190.jsonl`,
then change the radius to 40000 m. The smaller footprint only resolves a
regional centre elevation. The larger footprint can sample shape. These
estimates exclude the local details used for rendered contact. A partial
sea still requires a compatible footprint probe. Continuous seas and deep
atmospheres lack a ground survey. Their phase and envelope properties
remain independently queryable.

### Survey the horizon and potential drainage

Add `--with=landscape` before the frame. A single terrain grid supplies
[drainage](../modules/drainage/README.md), [exposure](../modules/exposure/README.md)
and a local interface for the [liquid survey](../modules/liquid/README.md)
and [loose layer experiment](../modules/regolith/README.md).
Life is optional. The
usual point and five-point queries keep their original cost and shape.

```sh
printf '%s\n' '{"id":"star","seed":5158}' \
  '{"id":"site","kind":"scene","parent":"p3","asset":"survey/reference","latitude":22.6988859,"longitude":-151.99261091238202,"height":0}' |
  build/bin/sample --with=landscape site 0 0 0 33100 960 --resolution=2 p3
```

`bodies.landscape-spacing` reports the step in metres. Its `grid` runs
east then north from the southwest corner. The radius reaches each side
of the square. The corners extend farther. The chart uses great-circle
offsets on the reported sphere. It requires at least two source intervals
per half side, caps the side at 31 samples and limits the radius to 0.15
radians. Partial seas require Ray's batched footprints v1. Dry relief
retains the half-degree limit and has a null sea level.

| Question | Read these fields under `bodies.` |
| --- | --- |
| What meets the observer at the centre? | `interface-material` and `interface-phase` retain the dry or whole-sea estimate. On a [supported rocky shore](../modules/substrate/README.md#rocky-shores-with-a-local-survey), the centre can instead resolve solid mineral support or liquid water. |
| How high does the ground rise without a break? | `bank-rise` gives the greatest [connected rise](../modules/substrate/README.md#how-much-of-the-bank-is-connected) in metres. Read the 17 elevations in `bank-profile` to check where the rise stops. |
| How strongly does gravity pull along a solid slope? | Read `slope-downhill` and `slope-normal` in m/s² at the support of `site-grade`. [Assumptions](../modules/regolith/README.md#gravity-on-a-surveyed-slope) |
| How thick is the available layer? | On a [survey with mass and strength](../modules/regolith/README.md#start-from-mass-and-strength), compare `loose-mass-area`, `loose-bulk-density` and `loose-cohesion` with `loose-depth` in m and `loose-resistance` in m/s². |
| Where does a finite deposit land? | [Declare its mass and radius](../modules/regolith/README.md#measure-a-finite-deposit). Compare centre `loose-mass-area` with the initial and net kg per square in `loose-exchange`. |
| Can loose material start sliding? | [Declare a survey disk](../modules/regolith/README.md#survey-a-loose-layer) and read `slope-excess` in m/s². A positive `loose-active` also requires loose material to be present. |
| What might move downhill? | Compare `regolith-in`, `regolith-out` and `regolith-depth` in metres. Depth revision 2 bounds the [change over integrated mobility 0–8 m²](../modules/regolith/README.md#how-much-can-the-final-depth-change) at fixed heights. The hypothetical `regolith-rooting` fraction is separate from the current soil estimate. |
| Where is the nearest sampled shore? | Pair `liquid-reach` with `liquid-edge` in eight directions. An edge value of 1 marks a lower bound. Read `liquid-depth` in metres and `bed-grade` as rise over run. |
| How much sky can a horizontal surface see? | `sky-view` and `horizon` at 5° bearing intervals out to the radius |
| Does the primary light the slope now? | `slope-incidence` and its `primary` direction and visibility, with slope measured over two grid intervals |
| Where could material drain? | `catchment-area` includes the dry centre. Its `route` has one receiver index per sample, −1 at outlets. Read `catchment-edge`, `drain-length` and `drain-outlet` together. |
| Does the path require overflow? | `drain-fill` covers the whole downstream route. `spill-depth` refers to the centre. `depression-volume` estimates the volume below spill across its connected hollow. |

The bank profile starts with the centre, then the heights four grid
intervals west, east, south and north. Each direction in that order
contributes three more heights at intervals one, two and three from the
centre. A flat or falling step ends the rise in that direction. Both
fields report grid spacing in `resolutionM`. At 2 m spacing the profile
reaches 8 m even if the survey is wider. A grid smaller than 9 by 9 is
unsupported. A submerged centre is inapplicable. Level exposed ground
has zero rise. The profile alone cannot establish a supply of blocks.

An open edge can cut off contributing land. Areas and volumes use the
planar sample spacing. Geometry alone supplies no evidence of precipitation,
liquid, sediment supply or rooting depth. A submerged centre makes both
ground analyses inapplicable. If terrain cannot be sampled, inspect the
status and reason before interpreting any other field. A dry centre with
wet neighbours can have mineral support while the larger cell remains
unsuitable for fragment placement. The `substrate-*` observations keep
their original scope.

## Generated candidates

[offer.cpp](offer.cpp) exercises a test-only module that offers a dust cloud around a star.
A count rule introduces a candidate under the star. Its presence rule checks the star's age before making a seeded draw. An absent candidate carries the reason.
The test compares the existing masses, orbits and positions with the module enabled and disabled, checks query order and preserves the entries of a kept system.
Its age threshold and probabilities exist only in the test.
The program provides no population model for dust clouds or engineered habitats.

Bodies owns the physical model and the transformation to surface coordinates.
Consumers should ask for a frame, surface normal and effective acceleration separately.
A local tangent plane can describe a spherical, oblate or irregular body. The prototype implements the sphere only.
The adapter to Ray can convert the answer to local geometry, materials and lights without exporting a planetary model to the renderer.

## Inspect plant decisions

Pass a caller-owned `land::RegionTrace` as the final argument to
[resolveRegion](region_population.h) for a full region with a halo.
For example, `land::RegionTrace trace{64,64,2.5,128};` selects up to
128 decisions in a disk about the page centre. The same call still
returns the registered population. Its lifetime is independent of the
trace. The [worker format](../looks/README.md#explain-a-bounded-plant-population)
documents coordinates and outcomes.

The trace starts with primary candidates returned by `life::place` and
shoots returned by `life::spread`. Earlier spacing and quota decisions
inside those generators are outside its scope. The sampler records
soil failures before discarding candidates, tests contacts across
the halo and only reports local owners. It keeps the original cover
fraction and growth ceiling where the selected shape is available.
Reusing the trace replaces its contents. The row limit bounds retained
evidence. Each request still resolves a full page. Without a trace the
sampler keeps no rejection list. Run the `region-population` test to
check release and regeneration.

## Inspect the live contract

```sh
build/bin/system --schema
build/bin/sample --schema
build/bin/system - --inspect p4.m1.gravity < system/kept-190.jsonl
```

The first command describes the ordinary star system. The second includes the scene extension, its prerequisites and the point providers. The last one shows the specific facts read to evaluate the moon's gravity. These exports come from Latentverse and require no schema generation step.

## Seasonal communities on land

Build the [optional profile](../system/README.md#search-for-a-scenario-biosphere) and select it on both commands. Supply an absolute path to the terrain probe described above. From the Bodies checkout, run

```sh
export SPLATIVERSE_TERRAIN_PROBE="$(realpath ../ray/build/wind_fetch)"
{
  build/bin/system 17305 --with climate --with biosphere
  echo '{"id":"site","kind":"scene","asset":"survey/reference","parent":"p2","latitude":39.2745271,"longitude":-70.9218431,"height":0}'
} | build/bin/sample --with=biosphere site 0 0 0 0 8 --resolution=2 --reality=demo --revision=1 p2
```

The request retains its own frame, time, radius and filter. The provider projects its centre onto the surveyed ground before sampling any population. Moving the camera vertically leaves the patch fixed. The current plate projection uses a 6,371 km radius and rounds partial sea inventory to the nearest supported percentage. The climate calculation still uses the generated planet's radius and the surveyed height **above sea level**.

```mermaid
flowchart LR
  A[World key and occupancy] --> P[Candidate pool]
  S[Five surveyed heights] --> G[Ground contact and grade]
  G --> C[Seasonal land climate]
  G --> W[Soil storage]
  C --> W
  C --> L[Local community]
  P --> L
  W --> L
  G --> L
```

- `bodies.land-contact` reports Cartesian metres in the body's plate frame. A dry centre and positive radius are required. The five-point wet share approximates how much area cannot support roots. It does not measure an exact boundary.
- `bodies.land-*` supplies seasonal light, temperature, precipitation, liquid fraction and grade. [Soil](../modules/soil/README.md) assumes a half-metre column. The climate grid spans ten degrees in latitude. Its support propagates through the moisture and cover estimates even with a two-metre terrain filter.
- `life.pool` uses the planet's generator key, local identifier and pool revision. `life.cover` gives separate ground and canopy fractions. These layers can overlap. Its members are ordered by projected fraction within their layer. `patchWidthM` describes filtering of the population field independently of environmental certainty.
- On compatible dry land, a sterile world gives two zeros. Incomplete climate, absent terrain and inundated centres retain distinct statuses. Removing the profile omits the providers.
- `life.growth` uses local gravity and gas density with declared hydraulic, wind and anchorage assumptions. Inspect the assumptions alongside the passing stages before interpreting a height. A failed load check limits the forms available to the [surveyed coast](../looks/README.md). Missing inputs leave the growth estimate unresolved.

## Resolve a region of established plants

The optional [region sampler](region_population.h) works on a graph built
with `stars::withBiosphere()`. Supply the planet, stable reality and
generation revision, simulation seconds and 64 measured cells. The sampler
binds land providers for the request. Each dry cell follows the same soil,
climate, community and growth rules as a seasonal site. A wet centre or
a site with no liquid season cannot host the rooted terrestrial forms.
Unresolved soil or growth evidence raises an error.

On a world with an established lineage pool, `resolveRegion` binds
`life.population` after full placement and returns the observed snapshot
in `page.population`. The sample is centred on the addressed square on
the reference sphere. Its footprint radius is half the chart width and
its resolution is the cell pitch, both scaled to the supplied radius.
The provider is scoped to that request. `page.entities()` borrows the
ordered members and `page.population->find(id)` reads the same objects.
The worker uses them for mineral exclusions and delivery. Dropping the
last reference releases the snapshot and index. Repeating a request
regenerates them from its inputs.

A flooded page with an established pool has an available count of zero.
A sterile world has no pool to bind. A canopy survey is partial. Both
leave `page.population` empty.

- A level-zero region occupies 128 nominal metres on one tangent cube
  face. Faces run +X, −X, +Y, −Y, +Z, −Z. Region x and z indices each
  range from 0 to 65535. Rows run along +z, with +x increasing within
  each row. Each cell covers 16 × 16 nominal metres. Supply its centre's
  body-fixed unit direction, ground and sea level above the same radius
  in metres, rise/run and wet area fraction.
- The returned east and north offsets start at the northwest corner and
  run along +x and −z respectively. East lies in [0, 128) and north in
  (−128, 0]. Heights are physical metres. Spacing and footprint scale
  with the supplied radius relative to 6,371 km. This approximation
  omits the local distortion of the tangent projection.
- Each primary root belongs to one cell. Its key includes the host seed
  and ID, reality, generation revision, face, region and cell index.
  Pass a generation revision stable across changes in camera, time and
  unrelated catalogue entries. The epoch belongs to the graph sample.
  Seasonal inputs currently describe a repeating year.
- Tuft establishment samples fine material at each candidate. A shoot
  crossing a cell boundary needs a viable growth stage for its lineage
  at the destination and observes that cell's height limit. The
  returned fine fractions average 16 samples per cell. Organic cover
  integrates deposits from established tufts across cell edges before
  estimating saturation. The worker has only centre measurements, so
  individual contacts on a mixed shoreline need a final terrain check.
- Supply the optional `halo` with 36 measured neighbours for edge
  continuity. Use the same cell format in row order from −1 through 8
  on both axes, skipping the inner 8 × 8. At a cube edge use the actual
  adjacent face's sample. The diagonal beyond a cube vertex is ignored.
  Without a border, interpolation holds the outermost centres and
  spread stops at the region edge.
- Three faces meet at each cube vertex. A root borrowed from one
  neighbour can depend on soil from the other neighbour. The sampler
  unfolds the shared edge of those two faces in the root's own chart.
  It uses the same soil blend as the home page without inventing a
  fourth cell. Set `ownerHalo` to false only to replay older streams.
- A receiving region uses the neighbouring cell's canonical ID and
  rotates root offsets and dispersal into its own axes. The 4 m border
  used for competition includes the 1.65 m spread and 1.5 m organic
  deposit reach on an Earth-size chart. Only the destination emits the
  shoot. For a parent outside this region, look up its ID in
  `page.population->externalParents`. Match the link's `owner` with
  the other page's `key`, which ends in `/face/x/z`. Only that page
  counts the primary and supplies its placement.
  Soil blends across faces. Stand variation uses the destination face.
- After soil establishment, compare primary stems across cell edges in
  each owner's chart. Life excludes contacts closer than 10 cm before
  spread and deposition. Canopy wins over ground, then stable IDs decide
  priority within a layer. A rejected stem still participates in that
  single comparison pass. A neighbour up to 10 cm outside the 4 m strip
  can exclude a parent inside it. Only surviving parents can send shoots.
  Set `rootContact` to false to replay the earlier per-cell rule.
- The single ring bounds the calculation. Unusually small bodies can
  have a cell narrower than the influence distance. Conditions beyond
  that ring and spread diagonally beyond a cube vertex remain unresolved.
- Set `woodyOnly` to request canopy entities alone. Ground candidates
  still participate in primary placement competition. This mode skips
  fine material, ground entities, spread and organic deposits. Ignore
  the zero-initialized grids in this mode.

Run `ctest --test-dir build -R 'region-(population|seams)' -V` with Life
enabled. These tests check release and regeneration, both detail modes, earlier epochs,
neighbouring regions, primary spacing and the parent links and spacing of shoots across
both a flat seam and a rotated cube edge. At all eight vertices on
17305/p2 and 5158/p3, three dry pages surrounded by wet ground check
that every external parent exists on its declared page. The test
supplies the ground measurements independently of terrain generation.
