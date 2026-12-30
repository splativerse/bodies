# Lithos formation and wear in Bodies

Use the same 450 mm piece of water ice to compare a methane channel with a
volatile mantle. In the reference study, both start at mean sphericity
0.854. At full exposure the Titan samples reach 0.969 and the Pluto
samples fall to 0.783. The channel rounds the ice while surface loss
opens pits on the mantle. These are illustrative generator results.

## Native recipes and geometry

Link the optional C++17 target `bodies_lithos`. The [library](lithos.h)
resolves the material, origin, grain grade, nominal density, optical
coefficients and twelve shape and wear values. Use `express` to inspect
these values without allocating a mesh. Use `specimen` to sample a
[formation](geometry.cpp) with the same inputs at detail levels 1–6.

```cpp
#include <lithos/lithos.h>

lithos::Controls p;
p.sizeMm = 450;
p.exposure = 100;
auto rounded = lithos::express(lithos::referenceSite("Titan"), p);
auto pitted = lithos::express(lithos::referenceSite("Pluto"), p);
auto stone = lithos::specimen(lithos::referenceSite("Titan"), p, 5);
double sphericity = stone.sphericity;
```

For a jointed shape with unresolved chemistry use
`lithos::freshFracture(seed, axisM, joints, level)`. The span is in metres.
It uses the fresh joint planes and relief with v1 default form and fabric,
without layers, initial pores, wear or an origin-specific deformation.
This is an illustrative intact fragment. Actual exposure remains unknown.
For a resolved material, `lithos::geometry(site, controls, level)` samples
the full recipe. Both return positions, triangle indices, spans and seed
only. An adapter can supply independently observed reflectance.

Both position-only functions accept a final `Fracture::BrokenFaces`
argument. A separate seeded stream chooses three to seven side planes,
taper, a basal plane and the angle of the top break. A quarter of seed
values keep a broad slab cap. The others allow up to three more cuts
to leave ridges and shoulders. Positive plane offsets keep the sampling
origin inside the envelope. This is an illustrative distribution of fresh
shapes. It supplies no observation of transport or age. The default
`Fracture::Reference` and the coloured specimens retain the study recipe.

Pass a resolved `lithos::Site` directly for an authored setting. Its
weights are independent of the recipe controls. `liquid` drives transport,
`solvent` enables chemical attack and `volatileLoss` drives surface loss.
The `volatileMantle` flag enables the full volatile response on non-ice
material. Optional `tint` sets the coating color in packed sRGB, defaulting
to the base material. `Frost::Cavities` and `Frost::Mantle` add the
study's two frost color responses independently of physical surface loss.
Keep unresolved sites outside the evaluator. Invalid categories
and out-of-range inputs throw `std::invalid_argument`.

The mesh contains the resolved expression, local vertices with area-weighted
unit normals and linear RGB, and outward-facing indexed triangles. Use
`sizeM`, `areaM2`, `volumeM3` and `massKg` for measurements. Mass assumes
uniform nominal density. Colors include the study's directional and
cavity shading. The model has no external light or renderer dependency.

The seed fixes the joint planes, fragments, seams, impact rims and noise
before sampling. Level L uses 20 × 4ᴸ triangles, from 80 to 81,920.
The library caches the welded sampling grid for each requested level.
V1 fits each sampled mesh to the requested longest span, centered in XZ
with Y up and its lowest point at zero. A different level can shift
extrema, local vertex coordinates, area and volume. Keep physical
placement and coverage independent of these measurements. The
[streamed fragment adapter](../../looks/README.md#native-fragment-shapes)
uses geometry from this library. It currently models fresh jointing and
freezing. Regional deposition and wear histories remain unresolved.

Build independently from the Bodies checkout. The native controls and
geometry tests run without Python, Qt, Life, Latentverse or the original
study. The sampling order, simplex noise and color conversion follow
[Three.js](THREE-LICENSE.txt).

```sh
cmake -S modules/lithos -B build-lithos
cmake --build build-lithos --target lithos_test
ctest --test-dir build-lithos -V
```

### Fresh fracture and mechanical abrasion

Run `ctest --test-dir build-lithos -R lithos-abrasion -V` to compare
16 jointed boulders (seeds 0–15, span 1.4 m, joints 74). The test supplies
basalt, gas expansion, liquid weight 1 and exposure 100. It disables
initial pores, bedding and all other wear. Zero transport, zero liquid
or zero exposure each reproduce every vertex of `freshFracture`.

At each shared edge measure the turn between outward face normals,
positive on ridges and negative in grooves. The table averages the 95th
percentile of those angles per mesh. Every seed shows both reductions.

| Detail | Transport 0 | Transport 50 | Transport 100 |
| --- | ---: | ---: | ---: |
| 2 | 44.45° | 29.03° | 18.12° |
| 4 | 21.26° | 13.29° | 5.56° |

Compare within a row because tessellation affects the angles. These
dimensionless inputs illustrate rolling abrasion at fixed final span.
They establish no age, travel distance or wear history for live talus.

### Reference fixtures

With Python 3.9+, `lithos-recipe` compares the native defaults and 137
specimens. Labels and seeds must agree exactly. The absolute tolerance
of 1e−12 permits small differences in floating-point operation order.
`lithos-surfaces` compares the 137 mesh records, including all three
vertex probes, and 192 wear samples. Counts must match exactly. The
1e−6 tolerance applies to relative errors for area, volume and mass,
fractions of longest span for dimensions and positions, and absolute
errors for sphericity, normals and colors. The [exporter](recipe.py)
also writes v1 JSON and checks the fixtures.

```sh
python3 modules/lithos/recipe.py --check
python3 modules/lithos/recipe.py 'Europa fissures' --seed 0 > ice.json
python3 modules/lithos/recipe.py 'World survey' -n 4 > worlds.json
python3 modules/lithos/recipe.py 'World survey' --patch '{"world":"Titan","exposure":67}' --sorting 50 > titan.json
python3 modules/lithos/recipe.py 'Shape & wear' -n 3 --axes world material origin fabric form size > array.json
```

## Reconstruct a case

[The catalog](catalog.json) records 24 studies, 15 controls, 16 settings,
13 materials and 16 origins. Merge defaults, study overrides and explicit
edits in that order. Use an unsigned 32-bit seed. `Local` takes the site's
native material. `Typical` takes the site's native origin for that material
and the material's typical origin otherwise. Explicit choices permit
counterfactual tests. Use `--sorting` from 0 to 100 for a deposit ranging
from mixed sizes to a tighter distribution.

Arrays sweep 2, 3, 6 or 8 distinct controls, leaving other inputs fixed.
World survey and Birth & erosion at `-n 4` cover every world or origin.
Explicit `--axes` selects ordinary sampling and skips automatic choices.
Size spans 0.0625 to 64,000 mm logarithmically. The other numeric controls
run from 0 to 100. The exporter writes inputs only.

## What to compare

For records with a `patch`, apply it directly over catalog defaults.
Match the seed and detail level before comparing shapes. Report numeric
error separately from changes in identity, material or origin.

- [Specimens](specimens.jsonl) cover the default, every study, every
  categorical value and each numeric endpoint in the first 96 rows.
  Further cases cover grain boundaries, seed limits, fresh formations,
  six zero-wind settings and mesh levels 1–6. `resolved.size` is normalized.
  `sizeM` gives full XYZ spans in metres with Y up and the bottom at zero.
  Area is in m², volume in m³ and nominal density in kg/m³. Probes give
  position, unit normal and linear RGB at vertex indices 0, floor(N/2)
  and N−1. They assume the reference vertex ordering.
- [Wear](wear.jsonl) records level 5 sphericity for three seeds at four
  exposures per world. Compare equal-volume sphere area divided by mesh
  area. Each specimen is resized to its final span, so this test cannot
  measure mass lost. A closed radial surface cannot reproduce undercuts.
- [Deposits](deposits.jsonl) retain all 45 placements at each of three
  sorting values. Compare the central specimen, member seeds, size in mm,
  form, offsets in metres, yaw in radians and enclosing disk clearance.
- [Arrays](arrays.jsonl) capture 28 layouts and 2,710 populated cells.
  The check compares SHA-256 of compact JSON lists of row, column and
  ordered axis values in row-major order. It also checks specimen,
  wear and deposit invariants independently of the original generator.

For an optional byte comparison, use Node.js 22+ and a separate reference
checkout with its pinned Three.js dependency installed. Run
`node modules/lithos/capture.mjs "$LITHOS_ROOT" --check`. The catalog
includes source fingerprints. Review changes before using `--write` to
replace a baseline. To compare the native evaluator against all 2,710
array cells and 3,808 combinations of setting, material and origin, run
`python3 modules/lithos/test.py build-lithos/lithos_test --reference "$LITHOS_ROOT"`.
Neither Node.js nor the reference is needed by Bodies.

## From a graph sample to a fragment

Treat the named settings as test inputs. For generated sites, register
the host and solid contact requirements and resolve independent facts
through the [sample providers](../../sample/README.md). Carry body-fixed
frame, epoch, footprint, source resolution, units, validity, uncertainty
and any assumptions. Keep unknown evidence distinct from a measured zero.

| Evidence to resolve | Lithos response to compare |
| --- | --- |
| Parent composition, phase, density and formation history | Material, origin, fabric, proportions, jointing, bedding and initial pores |
| Exposure history, fluid composition, flow and entrained grains | Rolling and transport. The Titan case allows liquid transport of ice while suppressing solvent attack. |
| Gas pressure, wind and mobile grains | Directional abrasion. Vacuum suppresses this term. |
| Temperature cycles, freezing and tidal strain | Cracks and joint relief |
| Solvent compatibility, volatile inventory, temperature and pressure | Dissolution and sublimation, including a volatile veneer over a different solid |
| Impact history, deposited dust or frost | Scars and independent coating coverage and tint |

Process weights are dimensionless. A local slope alone establishes neither
transport history nor mineral chemistry. Preserve unsupported combinations
for inspection. Keep the [substrate](../substrate/README.md) cell, slot,
contact and burial when expressing a block, chip or grain. Count each
accepted footprint once and return rejected or unresolved area to residual
cover. Geology must remain available without Life. Looks can serialize
bounds, materials and geometry while Ray changes detail without changing
the parent formation or fragment identity.
