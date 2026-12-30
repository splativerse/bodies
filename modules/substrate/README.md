# Place fragments on a solid surface

The [sample providers](../../sample/README.md#sample-the-surface-material-and-cover)
resolve the constituent, phase, broad grade and projected area shares.
The optional [placement library](placement.h) consumes these observations
without a renderer, terrain probe or Life. Link `bodies_substrate` and
use the same registered sample as the survey.

```cpp
#include <substrate/placement.h>

// A body-fixed disk of radius 8 m and filter width 1 m at a cell centre.
const auto site = substrate::estimate(sample, hostId);
const auto patch = substrate::place({"grid-16/face-z/0/0", 16.}, site,
                                    substrate::exampleScenario(), {6,13,0});
```

Check `patch.count.status` before using the result. A known count of zero
can mean zero loose cover, a budget of zero, or no whole fragments that fit.
An unavailable result has no residual estimate or instances. The host
retains the original `site` for provenance and uncertainty.

| Reference at body-fixed +Z | Support | Limits |
| --- | --- | --- |
| Kept 190, p5 | Mineral ground | Broad dry relief grade |
| Kept 190, p4.m1 | Icy ground | Ice chemistry unresolved |
| Generated 10, p13 | Frozen water interface | Level assumed for area estimates, grade unknown |
| Kept 190, p12 | Unknown | Partial sea requires a local contact |
| Kept 190, p4 | Inapplicable | Gas envelope |

Liquid water has no solid support. A missing dry slope leaves placement
unresolved. The frozen sea estimate assumes level support. It leaves the
height and the local slope to the surface implementation. Ice grain sizes
and mineral fragment sizes are illustrative in both cases.

### Projected fragment area

Register `substrate::registerFragmentArea(module, providers)` after
`substrate::registerProviders` to install `bodies.sample.fragment-area`.
For a disk of radius *r*, `bodies.fragment-area` reports the estimated
square metres of **blocks, chips and fines**, in that order. Each value
is the corresponding `bodies.substrate-cover` fraction multiplied by
π*r*² on the local tangent plane. Base and outcrop area account for the
remainder. The source filter width stays in `resolutionM`.

The estimate includes unresolved grains and precedes any display budget.
It applies to the disk. The placement cell below uses a square.
For a point with known cover the area calculation is inapplicable.
Missing cover retains its original status and reason. These areas give
no thickness, mass, resistance or evidence of movement.

### Dry sites with a local terrain normal

For a surveyed dry mineral or icy site, call
`substrate::estimateAtGrade(world, providers, point, grade)` from
[providers.h](providers.h) with the host as the point frame. The
query registers `bodies.terrain-grade` for that one cell. Supply rise over
run at its centre. Level ground gives a grade of zero.
The independent `bodies.substrate-slope` observation retains its broad
half-degree baseline. A local normal cannot supply missing material,
phase or relief evidence.

After those checks, `bodies.substrate-cover` evaluates the existing
partition at the local grade. At fixed location and filter width, changing
grade from 0 to 1 halves the area shares of blocks, chips and fines.
Exposed base and outcrops take up the difference. Counts also depend on
the area of each trial fragment and the cell budget. This is an
illustrative exposure model. It cannot establish sediment transport,
rounding or how much material accumulated downslope.

### Rocky shores with a local survey

On a rocky host with a partial liquid sea, `substrate::estimate` stays
unknown without a local contact. Use [shore.h](shore.h) for a surveyed
centre. The graph overload reads `class`, `rock`, `sea`, `sea-of` and
`sea-phase` from one host. The pure overload accepts those five
`graph::Value` inputs in the same order.

```cpp
const auto host = substrate::shoreHost(world, body);
const auto centre = substrate::shoreContact(host, groundM, seaLevelM);
```

Check the status of both `centre.material` and `centre.phase`. The model
requires a rock-class host with a positive rock fraction and partial
liquid water coverage. Heights must be in metres on the same datum.
Above sea level the model assumes mineral support in the solid phase.
At or below sea level it reports the liquid water interface. Missing
or invalid inputs give `unknown`. A host outside the model, including a
frozen sea, gives `unsupported`. The observation leaves local rock type,
coatings, buried material and habitability unresolved.

The [regional adapter](../../looks/mineral_regions.cpp) additionally
supplies grade, centre elevation, sea level and wet fraction to
`substrate::exposedMineral`. A dry centre can have wet neighbours.
Placement skips the entire cell if any sample is wet. A wholly dry
cell uses the existing dry cover partition. The assumed exposed fraction is
`(0.025 + 0.25 × min(1, 3 × grade)) × (1 − fine cover) × (1 − organic cover)`.
The rest stays in the underlying surface. On sterile ground the two soil
layers are absent. This approximates greater exposure on slopes. Local
rock type, transport, snow depth and age of deposits remain unknown.

The `plates-1` scenario uses a nominal 1.2 m block diameter, a 12 cm
chip reference diameter and 1.5 mm fines. Each 16 m cell admits up to two blocks and eight chips.
The adapter drops a fragment if its footprint would cross the cell edge
or intersect a stem base in the region. A minimum 4 cm exclusion around
a tuft protects its root. Leaf tips and roots across a region boundary
can still overlap a fragment. An omitted fragment stays unresolved.

## Where mineral blocks collect

A surveyed `Cell` can carry `Relief`, the centre and four edge midpoint
elevations in metres on a common datum. The edges follow the chart
axes in −X, +X, −Y, +Y order. For a stream these are X and Z, with
positive Z towards increasing row numbers. On smaller dry worlds use
half the **physical** cell width as the nominal run. The calculation
uses differences, so a dry basin below the datum remains eligible.

[Placement](placement.cpp) first applies the usual support and projected
area checks. Divide each edge rise by the run. The largest positive grade
suggests a nearby source. The mean signed grade cancels a planar tilt
and measures whether the slope steepens or eases around the centre.
A hollow has positive mean, a convex crest negative.

For the first mineral scenario, source opportunity increases linearly
from 0.04 on flat ground to 1 at an uphill grade of 0.14. Multiply by
`clamp(0.45 + mean / 0.04, 0, 1)` for retention. The candidate's chart
position biases this probability towards the higher bank. Take the
difference between opposing uphill grades on each axis and divide by
the sum of all uphill grades with a 0.04 floor. Multiply the dot product
with the candidate position in half widths by 0.8, add one, multiply
by the probability and clamp to [0, 1]. Equal banks have no directional
bias.

These coefficients are illustrative. The trial keeps a proposed block
using a separate deterministic draw before the collision and delivery
limits. Rejected area remains unresolved. A later candidate can now fit,
so neither block IDs nor chip counts are guaranteed to be a subset of
the old result. The cover budget, grain model and original candidate
coordinates stay fixed. Ice and cells without edge evidence use the
original placement rule.

This approximates exposed blocks at a slope break. It cannot identify a
fault, fold or formation age. It advances no sediment, infers no water
and does not require a climate history. See the [paired survey](https://github.com/splativerse/splativerse/blob/main/docs/reference/milestone-6.md#where-do-boulders-collect).

## How much of the bank is connected?

A `Relief` with `profileM` adds three interior heights on each spoke.
Start at the centre, read towards the edge and stop at the first flat
or descending interval. A high ridge across a dip cannot supply this
cell. Use those four connected rises for the uphill opportunity and
directional bias. The original four edge heights still measure
curvature and retention. This is a local approximation.

The largest connected rise bounds the thickness of a hypothetical
detached piece. For an aspect ratio *a* and thickness ratio *b* the
corresponding long axis is at most rise / (*a* × *b*). A thin slab can
extend farther than a thick one at the same rise. Apply this cap before
sampling size, alongside any supplied source limit. Preserve the recipe
minimum. A bank too low to supply a complete block leaves its block area
unresolved. Chips and grains can still fit. With the profile absent, keep
the edge-only rule. Dry ice and frozen water ignore the mineral profile.

The ordinary profile reaches the edge of one cell. This does not
measure joint spacing, trace distant sources or establish ice transport.
The constraint applies to the sampled physical axes before Looks
selects and fits an approximate display mesh. See the [live comparison](https://github.com/splativerse/splativerse/blob/main/docs/reference/milestone-6.md#what-fits-below-a-bank).

### Query the bank and the proposed fragments

Two callers supply `bodies.bank-profile` in metres. The landscape survey
uses its chart grid. The placement worker reuses heights from the cell.
Both supply the centre, four endpoints and three interior heights per
direction, ordered from the centre out. `resolutionM` is one interval.
`registerBankRise` checks the provider contract and registers
`bodies.bank-rise`. Its scalar is the greatest of the four connected
rises. A zero means none of the four first steps went uphill.
Compare rises only at matching centres, axes, spacing and filters.

Register the worker once with `registerFragmentPlacement(module, providers)`
after `registerProviders`. For each measured cell use the same substrate
estimate, scenario and limits that will drive placement.

```cpp
const auto scoped = substrate::bindCell(providers, cell, site, rules, limits);
graph::Sample query(world, scoped, site.point);
const auto& count = query.inspect(site.host, "bodies.fragment-count");
if (count.status == graph::Status::Available) {
    const auto placement = substrate::placedFragments(query);
    // Read placement->fragments from this same cached observation.
}
```

The provider returns proposals before contact and drawing exclusions.
An unbound registry reports a missing cell. A different host, epoch or
position makes the binding inapplicable. Retiring the page releases the
records once consumers release their references. Regeneration uses the
same candidate identities. A landscape query alone supplies no scenario
or placement budget, so it offers the rise without a fragment count.

## How large a block can a source supply?

Use `placeFromSource` for a supplied mineral source. Keep ordinary
`place` when the origin is unknown. A local bank suggests relief but
does not establish a cliff, its fracture pattern or the path to this cell.

```cpp
auto sizes = substrate::exampleScenario();
sizes.revision = "source-study-1";
sizes.blockAreaSpread = .70;
const substrate::BlockSource bank{20., .1, 1.6};
auto pieces = substrate::placeFromSource(cell, site, sizes, {6,13,16}, bank);
```

The first input is the span of the contributing feature in metres.
The second is the largest fraction that could detach together. The
third bounds the longest intact piece in metres. Take the smaller of
the detachable span and intact limit. This independent limit reflects
the distinction between [detachment and fragmentation](https://georisk.upc.edu/es/shared/articles_pdf/Corominas_et_al_Rocexs2017.pdf#page=2).
The fraction is a scenario assumption. No universal proportionality
to cliff height is known here.

For each sampled aspect *a*, a block with nominal plan diameter *d*
and area multiplier *s* has length *d* × √(*s* / *a*). Restrict the
upper end of *s* to *a* × (limit / *d*)² before sampling. This avoids
assigning every oversized piece the same length. The existing lower
bound stays fixed. If no block fits, the area stays unresolved. Chips
and grains retain their own size laws and respect the new clearance.
The source cannot enlarge the underlying recipe or supply more cover.

Run `ctest --test-dir build -R substrate-fragments -V`. The matched
comparison uses 128 independent cell IDs at one mineral observation
with six visible blocks each, a release fraction of 0.1 and a 1.6 m
intact limit.

| Feature span | Upper bound | 95th percentile of visible lengths |
| --- | ---: | ---: |
| 9 m | 0.9 m | 0.894 m |
| 12 m | 1.2 m | 1.183 m |
| 20 m | 1.6 m | 1.567 m |
| 200 m | 1.6 m | 1.567 m |

At 200 m a tighter intact limit of 0.9 m reproduced the 9 m case
exactly. A 2 m feature left only smaller layers visible. The matched
test deliberately holds candidate keys fixed. Version a new source
model in the scenario revision before adopting it. No live provider
currently assigns these parameters. [Wear](../lithos/README.md#fresh-fracture-and-mechanical-abrasion)
is independent of this size limit.

## Identity and area

Use a stable reality and generation revision in the sample. Give each
square its own ID including grid revision, frame and indices. The square
takes the mean cover of its inscribed disk as a local approximation.
Each candidate uses the body seed, host, reality, revision, cell,
scenario revision, material, layer and slot. The static distribution
excludes the observer, epoch, evaluation order and display limits.
Record the chip size revision separately so changing chip diameters
keeps the same block proposals. Change the scenario revision for
changes to the shared proposal keys.

The example uses circular-equivalent plan diameters of 1.2 m for blocks,
80 mm for chips and 1.5 mm for grains. A scenario can set
`blockAreaSpread` to vary plan area uniformly around its nominal value.
For example, 0.7 gives 30% to 170% of the nominal area, multiplying each
horizontal extent by the square root of that factor. Even the smallest
block must exceed the largest possible chip diameter.

Set `chipSizing = substrate::chipSizeRevision` to vary chips independently
of their axis ratios. Revision 1 draws a uniform *u* from the candidate's
size channel and multiplies its diameter by `1 + u²`. This favours small
pieces. The adapter's 12 cm reference gives 12–24 cm with a 15 cm
median before exclusions. The projected area charge uses the square of
the multiplier. Larger pieces can exhaust the available share earlier
or fail clearance. Zero preserves fixed diameters.

Each trial draws an ellipse with
a minor-to-major ratio from 0.6 to 1 and a
thickness from 35% to 75% of the minor axis. A quarter of this thickness
sits below the local support. These are uncalibrated assumptions. The
provider's material and grade influence cover. No model of weathering,
sublimation or aerodynamic transport is implied.

Each layer spends its covered area one trial ellipse at a time, up to
128 trials. Stop when the next ellipse would exceed the remaining area.
Rejected trials stay in the unresolved cover. Larger fragments reserve
their enclosing disks first. Reducing the emitted count preserves a
prefix in each layer, including when another layer becomes hidden.
The check is local to a cell. Adjacent cells may overlap.
`residualCover` holds the original five fractions less the projected
area of emitted fragments in each layer. Base and outcrop shares are
untouched. Use the remaining area for filtered detail, including all
grains when their limit is zero. If a downstream contact check rejects
an instance, that area belongs back in the residual.

Offsets are in metres from the cell centre along its two tangent axes.
`axesM` gives full dimensions along those axes and up before rotation.
`turnDeg` is the spin about local up. Anchor the bottom `burialM` below
the actual contact, using the solid interface on frozen water. Surface
height, material reflectance, geometry and visibility remain separate
inputs.

Run the [centre contact checks](shore_test.cpp) and
[fragment checks](test.cpp) from a configured Bodies checkout. The
fragment test queries the registered providers on the reference bodies,
checks area conservation and collision spacing, and compares time
reversal and reduced budgets.

```sh
cmake --build build --target shore_contact_test fragment_test
ctest --test-dir build -R 'substrate-(shore|fragments)' --output-on-failure
```

### Surveyed chip supply

To try variable debris density set both `chipSizing = chipSizeRevision` and
`chipSupply = chipSupplyRevision` in the fragment scenario. On a surveyed
mineral cell the placement provider uses the same bank exposure as blocks,
the chip share after surface cover, and space left by block support disks.
Illustrative full exposure ranges from four proposals on a level patch to
sixteen at a retentive bank per 256 m². The available area and delivery cap
can reduce that count further. The upper diameter ranges from 1.45 to two
nominal diameters. Counts use deterministic rounding per owner cell.

Rejected trials leave unresolved area in the substrate. Changing the block
display limit does not release space. Without a relief survey, or on ice,
the earlier size and placement rules still apply. This estimates a snapshot.
It does not simulate fracture or transport over time.
