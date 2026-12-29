# Potential drainage in a surveyed patch

Call `drainage::analyze(n, spacingM, elevationM, seaLevelM)` from
[drainage.h](drainage.h). Use an odd square of at least 3 × 3 sample
centres at uniform horizontal spacing in metres. Index both elevations
and the returned `cells` by `y*n+x`, increasing east and north. Heights
and sea level share a datum in metres. Supply a level only where that
threshold represents the surveyed sea. Every sample at or below it,
including an isolated low, is a sea outlet. For explicitly dry ground
pass negative infinity. Leave unknown water support unresolved upstream.
Invalid dimensions, spacing or heights throw `std::invalid_argument`.

| Cell field | Meaning |
| --- | --- |
| `areaM2` | Contributing dry area inside the patch. Each dry sample contributes spacing squared, including edge samples. Sea samples only collect incoming area. |
| `truncated` | This sample or an upstream sample touches the edge. Additional inflow may lie outside the patch. |
| `inflows` | Number of immediate contributing neighbours, from 0 to 8. A count above one indicates local convergence at this spacing. |
| `receiver` | Next sample index, or −1 at an outlet. |
| `pathM` | Horizontal distance along the routed segments to the terminal sample centre. |
| `sea`, `reachesSea` | This sample, or the terminal sample, respectively, meets the sea threshold. Otherwise the route ends at a dry edge. |
| `fillM`, `crossesFill` | Potential depth to spill at this dry sample, and whether any sample on the route needs filling. Sea has zero fill. |
| `spillLevelM` | Flood surface height on the survey datum. On land this equals ground height plus fill depth. |

A priority flood finds the lowest spill height to a boundary or sea
sample through eight neighbours. On that surface each cell drains down
the steepest slope, accounting for diagonal length. An edge with a
downhill route can feed the interior. Flats follow a shortest path to a
descent or edge. Row-major order breaks remaining ties, so ambiguous
routes can depend on grid orientation. Changing the survey extent can
change both spill heights and routes.

These are geometric potentials. A closed basin can retain water indefinitely
if it never fills to its spill height. The model assumes overflow for routing
and estimates no actual water, runoff rate, infiltration or erosion.

## Verify one route with a sample budget

Use [descent.h](descent.h) when each height is costly and only one route
matters. Supply the same grid, datum and sea convention as for `analyze`.
Uniform spacing cancels when comparing slopes.

```cpp
auto route = drainage::descent(n, start, seaLevelM, budget,
    [&](int i) { return elevationM.at(i); });
```

The reader supplies a finite ground elevation in metres at a row-major
index. Keep the terrain fixed during the call. The verifier caches each
requested index once. `samples` counts distinct reads up to the budget.
Zero budget makes no reads. Invalid grid size, start index, sea level,
negative budget or invalid sampled heights throw `std::invalid_argument`.
Unvisited heights remain unchecked.

When `certified` is true, `path` includes the start and the final sea cell
or dry edge. A sea start takes one sample. A high edge can drain inland.
Budget exhaustion, interior pits and flats with no strict descent leave
`certified` false and `path` empty. Use the full survey to resolve these
cases or to obtain contributing areas, fill depths and tributaries.

At each step the verifier raises submerged heights to sea level and
selects the steepest downhill neighbour with the same diagonal weight
and tie order as `analyze`. A sea outlet or a dry edge with no downward
step retains its height and ends the route during flooding. Working
backwards, each preceding cell already has a lower outlet via that
suffix, so its own height also holds. Other neighbours can only rise.
The selected downhill step therefore remains the full survey's choice.

## Space below the spill surface

`drainage::depressionVolumeM3(result, index)` sums fill depth times the
square of the original spacing across the eight-connected depression
containing the selected dry sample. All members must have positive fill
and the same spill level. A sill exactly at that level separates the
interiors. A lower saddle joins them. For example, adjacent cells needing
3 m and 2 m of fill at 5 m spacing give (3 + 2) × 25 = 125 m³.

An unfilled sample returns zero even when its downstream route crosses
a depression. A sea sample is inapplicable and throws `std::invalid_argument`.
This geometric volume depends on grid spacing and the open survey boundary.
It supplies no evidence of sediment delivery, retained mass or soil depth.

Run the independent C++17 checks from the Bodies checkout.

```sh
cmake -S modules/drainage -B build/drainage
cmake --build build/drainage
ctest --test-dir build/drainage --output-on-failure
```
