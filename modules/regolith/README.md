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
