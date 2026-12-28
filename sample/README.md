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
sample FRAME X Y Z SECONDS RADIUS TARGET... < world.jsonl
```

The point is a local displacement from FRAME in metres. Time is signed simulation seconds since the generated snapshot. RADIUS is the nonnegative footprint radius in metres.
One JSON object echoes the request, identifies the frame's source for a scene, and lists targets in the requested order.
Every property reports a unit and a value. When unavailable it reports a null value and a reason under `none`.
The built-in providers require radius zero. Unknown entries and malformed requests fail on stderr with nonzero status.

| Property | Meaning |
| --- | --- |
| `bodies.offset` | Vector from the query point to the target origin in FRAME axes, metres |
| `bodies.distance` | Length of that vector, metres |
| `bodies.height` | Signed distance above a body's reference sphere, metres |
| `bodies.gravity` | Gravitational acceleration toward this body alone in FRAME axes, m/s², from its surface gravity and the inverse square of distance. Unavailable inside the sphere. |
| `bodies.irradiance` | Unattenuated flux from a target star on a plane facing it, W/m². Uses 1361 W/m² per solar luminosity at 1 au and inverse-square dilution. Unavailable at or inside the photosphere. |

Height and gravity apply only to bodies. Gravity excludes rotation, other targets and acceleration of the frame.
For [wide companions](../system/README.md#optional-wide-companions), request both stars as targets.
The sampler restores the optional generator profile from the exported primary and
uses the same nonrotating axes for either stellar frame.
[frames.cpp](frames.cpp) and [paused views](../looks/README.md#pause-the-system-at-a-shared-epoch)
share [the orbital and sidereal motion functions](../system/places.h).
It advances independent ellipses using the graph periods, with eccentricity capped at 0.99, and rotates each body around its own pole using its sidereal day.
These are illustrative trajectories. The graph describes a generated epoch, with no measured ephemeris or interaction between orbits.
The observer and target share a clock. Only translations below their nearest common ancestor enter the difference. Local coordinates use doubles throughout. The physical metre here is independent of the scale `looks` uses for Ray's ground. Queries that need an orbit with manually stated frame vectors fail explicitly.

## Surface at a point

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
report ice reference values. `bodies.sea-tension` is unavailable for a solid.
The second body has partial coverage. A scene named `harbour` gives no evidence
of a shoreline. All five values remain null with an explanation. For a known
dry body the sampler returns 0 for coverage and null material properties.

A host can supply its own point coverage before calling
[`registerSea`](sea.h). The provider must cover planets and moons and return
a dimensionless 0, 1 or a missing value. It receives the same frame,
displacement, time and footprint as the material query. Reference values at
covered points retain the limitations in `note`. They cannot establish a
local melt, salinity, temperature or wave field.

## Compare a shoreline with Ray's terrain

When Ray is available, build its CPU probe and configure the sampler with
the executable's absolute path. The world file has no control over the
choice of executable. Run these commands from the Bodies checkout with
Ray beside it.

```sh
cmake --build ../ray/build --target wind_fetch
export SPLATIVERSE_TERRAIN_PROBE="$(realpath ../ray/build/wind_fetch)"
build/bin/sample --schema | jq '.providers[] | select(.name=="ray.terrain.sea-covered")'
{
  cat system/kept-190.jsonl
  echo '{"id":"site","kind":"scene","parent":"p12","asset":"survey/reference","latitude":27.697865396337683,"longitude":-86.86737370363295,"height":0}'
} | build/bin/sample site 0 0 0 0 0 p12 |
    jq '{shoreline, prior:.targets[0]["bodies.sea-covered"], rendered:.targets[0]["ray.terrain.sea-covered"]}'
unset SPLATIVERSE_TERRAIN_PROBE
```

The [optional shoreline adapter](../modules/surface/shoreline.cpp) registers
`bodies.surface.shoreline` with the `ray.terrain` point protocol. It accepts a
geographic scene on the queried body, zero displacement, zero footprint and
known partial sea coverage with a compatible phase. It projects radially
onto the same [plate terrain variant](../modules/surface/plates.h) as
`looks`. The 2 m filter matches the centre of Ray's `site-sample`. The
static model ignores lakes and local clearing overrides.

On 190 p12 the physical sea fraction is 0.111434. The terrain variant
`1-plates-sea0.11` uses 11% and a 6,371,000 m reference radius. At the
example point the probe returns 1 with 18.68 m of water. Try latitude
27.6936909 and longitude −86.8752053 for a dry point. Both leave the
physical `bodies.sea-covered` and local material properties unresolved.

The `shoreline` object records the body, epoch, both fractions, filter,
terrain, probe revision, coordinates, heights and depth. An unavailable
probe, a mismatch or an unsupported point gives a null value with a
reason. The adapter accepts at most 16 KiB within two seconds. With the
variable unset there is no process, provider or additional output.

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

## Inspect the live contract

```sh
build/bin/system --schema
build/bin/sample --schema
build/bin/system - --inspect p4.m1.gravity < system/kept-190.jsonl
```

The first command describes the ordinary star system. The second includes the scene extension, its prerequisites and the point providers. The last one shows the specific facts read to evaluate the moon's gravity. These exports come from Latentverse and require no schema generation step.
