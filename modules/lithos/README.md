# Lithos formation and wear in Bodies

Use the same 450 mm piece of water ice to compare a methane channel with a
volatile mantle. In the reference study, both start at mean sphericity
0.854. At full exposure the Titan samples reach 0.969 and the Pluto
samples fall to 0.783. The channel rounds the ice while surface loss
opens pits on the mantle. These are illustrative generator results.

## Native recipe evaluation

Link the optional C++17 target `bodies_lithos`. The [library](lithos.h)
resolves the material, origin, grain grade, nominal density, optical
coefficients and twelve shape and wear values. It keeps the seed, form
and fabric for a later geometry stage. Native geometry, deposit placement,
graph registration and scene integration remain open.

```cpp
#include <lithos/lithos.h>

lithos::Controls p;
p.sizeMm = 450;
p.exposure = 100;
auto rounded = lithos::express(lithos::referenceSite("Titan"), p);
auto pitted = lithos::express(lithos::referenceSite("Pluto"), p);
```

Pass a resolved `lithos::Site` directly for an authored setting. Its
weights are independent of the recipe controls. `liquid` drives transport,
`solvent` enables chemical attack and `volatileLoss` drives surface loss.
The `volatileMantle` flag enables the full volatile response on non-ice
material. Keep unresolved sites outside the evaluator. Invalid categories
and out-of-range inputs throw `std::invalid_argument`.

Build independently from the Bodies checkout. The native controls test
runs without Python, Qt, Life, Latentverse or the original study.

```sh
cmake -S modules/lithos -B build-lithos
cmake --build build-lithos --target lithos_test
ctest --test-dir build-lithos -V
```

With Python 3.9+, `lithos-recipe` compares the native defaults and 137
specimens. Labels and seeds must agree exactly. The absolute tolerance
of 1e−12 permits small differences in floating-point operation order.
The [exporter](recipe.py) also writes v1 JSON and checks the fixtures.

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
