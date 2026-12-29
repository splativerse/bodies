# Local ground shape

[landform.h](landform.h) derives terrain observations from five ground
heights. The header uses Latentverse alone. Register the providers with
`landform::registerProviders(providers, kinds, surveyAt)`. The callback
receives the current `graph::Sample` and target `graph::Entry`. It returns
a `landform::Survey` for that target, position, footprint and epoch.
All seven observations share one call per request and target.

Supply centre elevation in metres relative to the survey reference sphere,
with the source in `validity` and actual filter width in `resolutionM`.
Supply east, west, north and south heights on the same datum and filter
at distance `point.radius` along each axis. Direction follows the local
survey frame, including its chosen meridian at a pole.
Use `minimumRadiusM` when the source cannot resolve shorter baselines.

| Field after `bodies.site-` | Meaning |
| --- | --- |
| `elevation` | Centre ground height in metres, including submerged ground |
| `grade-east`, `grade-north` | Signed rise divided by run across the diameter, positive uphill |
| `grade` | Magnitude of the two grade components |
| `aspect` | Downhill bearing clockwise from survey north in degrees, inapplicable at zero gradient |
| `curvature` | Sum of the four neighbour heights relative to the centre, divided by radius squared, in inverse metres |
| `relief` | Highest minus lowest ground height among the five points in metres |

Elevation keeps the source filter width. Other fields report the larger of
the diameter and filter width. If the cardinal samples or filter width are
missing, those fields stay unresolved. Zero radius makes the whole survey
inapplicable. An absent centre propagates its reason and status.

The curvature estimate is a discrete elevation Laplacian. A hollow gives a
positive value and a crest gives a negative value. Opposing bends on a
saddle can cancel. Five heights alone cannot establish a drainage path,
catchment area, horizon or the highest point within the footprint.

## Terrain sources

The [sampler](../../sample/README.md) registers `bodies.surface.landform`
independently of the optional [shoreline probe](../surface/shoreline.cpp).
On partial seas it reuses the five validated plate heights from the
footprint protocol. Without a compatible probe those fields remain missing.
A continuous sea or a body without ground has no applicable survey.

On a dry body the [regional relief model](../../regions/README.md#dry-terrain)
provides analytic elevations on the body's reference sphere. The estimate
uses the half-degree map spacing, `radiusM × π / 360`, as its support. At
smaller footprint radii the centre still has a broad elevation estimate.
The remaining fields report `unsupported` with the minimum supported radius.
A requested filter wider than that spacing is unsupported because this model
does no spatial averaging. The estimate excludes Ray's height scaling, map
interpolation, local detail and collision surface.

Run `ctest --test-dir build -R 'landform|shoreline'` from the Bodies checkout
after building with tests enabled. The dry checks compare cardinal heights
with `regions --terrain-at` on a rocky planet, an icy moon and another system,
then repeat with the probe enabled at a different epoch.
