# A loose layer on a rocky shore

The landscape survey asks how much material a single downhill exchange
could move. This scenario helps distinguish crests and hollows with
similar elevation and grade. Established plants, streamed placements,
terrain heights and the [soil budget](../soil/README.md) keep their
existing inputs.

## Inspect a site

Build [sample](../../sample/README.md#survey-the-horizon-and-potential-drainage)
with a compatible terrain probe. Enable `--with=landscape` and request a
positive radius. The `bodies.surface.regolith` extension requires the
surveyed surface interface, including the terrain grid and substrate
observations. The current scenario requires a confirmed rocky host with
some exposed ground and a partial liquid water sea. The host check
excludes frozen seas, gas envelopes and dry bodies. Missing evidence
stays unavailable. Life is optional.

| Field under `bodies.` | Meaning |
| --- | --- |
| `regolith-in`, `regolith-out` | Incoming and outgoing thickness summed over four edges, in metres. Both can be positive at one site. |
| `regolith-depth` | Mobile thickness in metres after one step. A submerged centre starts with zero mobile supply. The underlying bed is outside the calculation. |
| `regolith-rooting` | Potential rootable fraction using the soil module's depth response and exposed fraction of the five terrain samples. Inapplicable underwater. |

## Assumptions

The centre and four cardinal endpoints lie one survey radius apart
along each arm. The full support spans two radii. Each sample represents
an equal area. Starting thickness on dry ground is 0.5 m. At an edge,
use the difference in height above sea level, clamping submerged heights
to sea level. Transfer from higher to lower, in metres, is

```text
min(starting dry thickness / 4, 8 m² × absolute height difference / radius²)
```

The coefficient represents diffusivity integrated over an unspecified
interval. It is an uncalibrated input. All four edges use the starting
surface. The cap prevents a donor spending more than its inventory.
Opposite sides of a shared edge on the same stencil agree. Water
receives material and never supplies it. Conservation holds on a closed
equal-area grid. Independent spherical site surveys can have different
bearings and boundary samples.

Changing the radius changes the experiment. No age, source rock
production rate, observed deposit, subsurface chemistry or successful
germination can be inferred. A placement model needs stable physical
sampling distances across region boundaries and detail levels.

## How much can the final depth change?

Revision 2 of `bodies.regolith-depth` reports an absolute `uncertainty` in
metres. Let D(K) be the final depth with integrated mobility K in m². The
reported value remains D(8). The bound is the largest absolute difference
between D(K) and D(8) for 0 ≤ K ≤ 8. The interval runs from immobile
material to the nominal scenario. It holds the starting stock, equal
areas, sea level, five heights and wet classification fixed for one step.
The observation's `resolutionM` is the full diameter of that stencil.

Each edge transfer grows linearly until it reaches the 0.125 m cap. For
a nonzero absolute difference in clamped heights H, the transition occurs
at K = 0.125 m × radius² / H. The signed sum is linear between transitions.
Checking both endpoints and every transition inside the interval therefore
captures the maximum, even when incoming and outgoing material cancel at
both endpoints. Compute the change in net transfer directly so a small
exchange is retained when adding it to 0.5 m would round it away.

For example, the sampler test fixes a dry centre at 5 m, neighbours at
8, 4, 5 and 5 m and sea level at 0 m. At a 4 m radius, D(0) and D(8)
both equal 0.5 m. The higher neighbour reaches its cap at K = 2/3 m²,
where the depth is 1/12 m above nominal. At 16 m radius no edge reaches
the cap. The nominal depth is 0.5625 m and the bound is 0.0625 m.

Zero means the depth is constant over this mobility interval. A missing
depth has null uncertainty. The incoming, outgoing and rooting fields
retain their own null uncertainties, including inapplicable rooting under
water. This conditional bound excludes errors in terrain, initial stock
and the model itself. It supplies no confidence level or geological
accuracy guarantee.

## Checks

```sh
cmake --build build --target sample soil_test regolith_test
ctest --test-dir build -R '^(regolith|soil|landscape)$' --output-on-failure
```

The isolated test covers a closed grid, wet receivers, a shifted sea
datum, zero supply and mobility, opposing transfers and the edge limit.
The sampler tests check schema and result agreement at two radii, a
zero bound, missing batches and unsupported hosts.

## Gravity on a surveyed slope

The independent `bodies.surface.slope-load` extension needs the surveyed
interface phase, footprint grade and a reference gravity for both planet
and moon kinds. It can operate on exposed ice or mineral terrain without
a sea, atmosphere, assumed layer or Life provider.

For grade *s* and reference gravity *g*, the magnitudes in m/s² are

- `bodies.slope-normal` = *g* / hypot(1, *s*), directed into the plane.
- `bodies.slope-downhill` = *g* × *s* / hypot(1, *s*), along the plane.
  A level surface has zero downhill pull even when its aspect is undefined.

Each result uses the grade's support across the footprint diameter.
A solid centre is necessary. Water, a continuous frozen sea with no
ground profile, an unresolved surface phase and a footprint too small for
the terrain source retain their separate reasons for absence. Reusing the
body's reference gravity neglects local mass anomalies, altitude, rotation
and tides. These components do not establish surface strength or movement.
The [controlled slope comparison](https://github.com/splativerse/splativerse/blob/main/tests/terrain_guide/README.md#hold-the-slope-fixed-and-vary-gravity)
uses them independently of the loose layer scenario.

## Survey a loose layer

Use [the optional survey inputs](../../system/README.md) to ask what would
happen if a particular loose material covered a region. Each planet or moon
can have one circular survey fixed in its own frame. Its centre and radius
use the terrain reference sphere. Values stay fixed as the clock advances.

The `bodies.surface.loose-material` provider checks for solid ground at the
centre and requires the entire footprint to fit inside the disk. Each
available observation carries the disk diameter in `resolutionM` and a
`survey` record with centre coordinates, radius and arc distance to the
query centre. Missing stated inputs are unknown. An incomplete overlap
is unsupported. A submerged centre makes the calculation inapplicable.

The independent `bodies.surface.mobility` provider accepts compatible
observations from other sources. Its two results use the terrain footprint
diameter. Gravity components must match this diameter, and the material
inputs must cover at least that much ground.

- `bodies.slope-excess` = max(0, downhill − friction × normal − resistance).
  Friction is dimensionless. Both gravity components, the additional
  resisting acceleration and the result are in m/s².
- `bodies.loose-active` is 1 when depth in metres and excess are both
  positive. A stated zero depth rules out onset even with unknown friction.
  Missing depth leaves onset unknown even with positive excess.

This static test assumes a uniform material and a planar slope. It omits
fluid forces. The separate coastal exchange experiment's initial
`regolith-depth` supplies no evidence for these inputs. Predicting
transport or changing placement would require a time evolution model.

## Start from mass and strength

Try a hypothetical layer on the icy moon 1/p5.m1. The point at latitude
and longitude zero lies on the positive Z axis. Run from the Bodies
checkout with the `system` and `sample` targets built.

```sh
./build/bin/system 1 --set 'p5.m1.loose-latitude=0 degree' \
  --set 'p5.m1.loose-longitude=0 degree' --set 'p5.m1.loose-radius=26582 m' \
  --set 'p5.m1.loose-mass-area=120 kg/m2' --set 'p5.m1.loose-bulk-density=600 kg/m3' \
  --set 'p5.m1.loose-cohesion=1 Pa' --set 'p5.m1.loose-friction=0' |
  ./build/bin/sample --with=landscape p5.m1 0 0 1 0 26582 --resolution=2 p5.m1
```

Read the fields under `bodies.` in the first target. The
`bodies.surface.loose-inventory` extension uses a uniform layer in this
example. Its inputs must cover the full query with the same survey width.

- Divide mass per slope area by bulk density to obtain `loose-depth`
  normal to the slope. Here 120 kg/m² divided by 600 kg/m³ gives 0.2 m.
- Divide basal cohesion by mass per slope area to obtain
  `loose-resistance`. Here 1 Pa gives about 0.00833 m/s², more than
  the 0.000796 m/s² downhill component. Change the cohesion to 0 Pa
  and `loose-active` changes from 0 to 1 at the same depth.

For a mineral example use system 190, host `p5`, and 240000 m for both
radii at the same coordinates. With 240 kg/m², 1200 kg/m³, 3 Pa and
zero friction, the depth is again 0.2 m. Doubling the available mass
doubles the depth and halves the cohesive resistance per unit mass.
The downhill component stays fixed. Both examples use broad relief
and explicit scenario inputs. The disk only describes where the inputs
apply. It supplies no estimate of the total slope area.

Missing density leaves depth unknown. Missing cohesion leaves resistance
unknown. A stated zero mass gives zero depth and rules out onset even
without friction or density. Resisting acceleration is then inapplicable.
For a [direct survey](../../system/README.md#a-local-survey-of-loose-material),
omit all inventory and deposit fields and state depth and resistance directly.
Inspect `validity` and `survey` for the calculation and its spatial support.

Neither projected cover nor a displayed fragment count measures the mass
available to move. A [Lithos specimen](../lithos/README.md#native-recipes-and-geometry)
has a nominal mass at a specified mesh resolution. Deriving mass per
area from specimens would require a complete inventory of loose pieces
and the corresponding slope area. Bulk density also requires the space
between pieces. Cohesion and friction remain independent inputs.

```sh
cmake --build build --target system sample mobility_test
ctest --test-dir build -R '^(system-loose-survey|sampled-loose|slope-mobility)$' --output-on-failure
```

## Measure a finite deposit

Replace the uniform loading above with a total mass and deposit radius
in a fresh survey. For the same icy moon, choose a 60 km survey disk,
a 12 km deposit and a 26,582 m sampling radius.

```sh
./build/bin/system 1 --set 'p5.m1.loose-latitude=0 degree' \
  --set 'p5.m1.loose-longitude=0 degree' --set 'p5.m1.loose-radius=60000 m' \
  --set 'p5.m1.loose-deposit-mass=1000000000 kg' --set 'p5.m1.loose-deposit-radius=12000 m' \
  --set 'p5.m1.loose-bulk-density=1200 kg/m3' --set 'p5.m1.loose-cohesion=0 Pa' \
  --set 'p5.m1.loose-friction=0' |
  ./build/bin/sample --with=landscape p5.m1 0 0 1 0 26582 --resolution=2 p5.m1
```

The [deposit](deposit.h) supplies a fixed initial condition on a reference
sphere of radius R. At arc distance d from the declared centre let
`A(d) = 4πR² sin²(d/(2R))`. For mass M and deposit radius a, assign
`6 M max(0, 1 − A(d)/A(a))⁵ / A(a)` kg per reference square metre.
The integral over the cap is M. This smooth taper is a chosen test
distribution. It makes no prediction about an actual impact or deposit age.

Integrate the density over each included square of the survey's
azimuthal equidistant grid. The spherical area factor is sin(θ)/θ
at angular distance θ from the **sample**, distinct from d/R.
Use six Gauss points per axis, splitting squares down to side a/16
and to a/128 at the rim. Divide each mass by its local slope area.
The centre value appears in `bodies.loose-mass-area`. The disk diameter
in `resolutionM` is the extent of the supplied observations. Use
`deposit.cellM` for the side of the centre square.

The deposit must fit inside the stated disk and span at least two grid
intervals in radius. The sampled footprint must fit the disk too.
Partial declarations are unknown. Conflicting sources and unresolved
spatial scales are unsupported. A square beyond the deposit within a
valid survey can have zero mass and receive material from its neighbours.
If any included square has material, the exchange requires density,
friction and cohesion. The reported `exchange.initialKg` shares the order
and null mask of `netKg`. Keep the mass outside participating squares
out of the trial. Scaling a cropped cap back up would invent mass.

## Follow a shared edge

After [declaring a material inventory](#start-from-mass-and-strength),
read `bodies.loose-exchange` from the same landscape observation. The
value in kg is the change in the centre square for one hypothetical
pass. A positive value means a gain. `exchange.netKg` follows the
terrain grid order with nulls at excluded locations. `stockKg` is
initial mass and `movedKg` counts each crossing once. The latter may
exceed the sum of all positive changes since one square can send and
receive in the same pass.

The optional `bodies.surface.loose-exchange` provider requires a
landscape, a complete inventory and positive reference gravity.
A direct depth estimate does not establish the mass. An explicitly
empty layer can report zero without strength data. Only whole squares
inside the survey disk with exposed centres participate. Sea and
survey edges are closed. Coordinates approximate the local surface by
a tangent plane. Density, friction and cohesive strength are uniform within the disk.
Each edge uses the uphill donor’s own initial mass per slope area.

Each square owns its north and east faces. Compute the gradient across
the face and the mean transverse gradient on its two sides. Use both
to test friction and cohesion. For grade s, friction coefficient μ,
cohesion c, stock per slope area σ and gravity g, the positive part of
`(s − μ) / hypot(1, s) − c / (σ g)` gives a dimensionless excess.
Project downhill onto the face normal. Multiply by one quarter of the
uphill cell's starting mass using the local slope area. At most the
full stock can cross four edges. A shared face credits and debits the
same mass. One pass requires two cells beyond a work partition for
the gradients. Read all heights before applying any change.

The trial has no elapsed time, calibrated speed, material mixing or
changes to geometry. It does not connect independent survey disks.
Run `ctest --test-dir build -R 'loose-exchange|sampled-loose'` for
page order, turns, closure, mineral and ice cases and missing inputs.
