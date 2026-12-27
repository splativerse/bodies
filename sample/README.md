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
- `x`, `y`, `z` use metres in the parent axes. A nested scene inherits those axes. A star is the system origin. A body's north pole is +Y and its zero meridian points along +Z at the equator.
- Named instances keep their own identity when they share an asset. A generator ID describes the intended source only. The sample program does not make towns, vehicles or other geometry.

## Request and result

```text
sample FRAME X Y Z SECONDS RADIUS TARGET... < world.jsonl
```

The point is a local displacement from FRAME in metres. Time is signed simulation seconds since the generated snapshot. RADIUS is the nonnegative footprint radius in metres.
One JSON object echoes the request, identifies the frame's source for a scene, and lists targets in the requested order.
Every property reports a unit and a value. When unavailable it reports a null value and a reason under `none`.
All four providers currently require radius zero. Unknown entries and malformed requests fail on stderr with nonzero status.

| Property | Meaning |
| --- | --- |
| `bodies.offset` | Vector from the query point to the target origin in FRAME axes, metres |
| `bodies.distance` | Length of that vector, metres |
| `bodies.height` | Signed distance above a body's reference sphere, metres |
| `bodies.gravity` | Gravitational acceleration toward this body alone in FRAME axes, m/s², from its surface gravity and the inverse square of distance. Unavailable inside the sphere. |

The final two properties apply only to bodies. Gravity excludes rotation, other targets and acceleration of the frame.
[frames.cpp](frames.cpp) uses the same name-derived paths and noon meridian as the snapshot in [looks](../looks/sky.cpp).
It advances independent ellipses using the graph periods, with eccentricity capped at 0.99, and rotates each body around its own pole using its sidereal day.
These are illustrative trajectories. The graph describes a generated epoch, with no measured ephemeris or interaction between orbits.
The observer and target share a clock. Only translations below their nearest common ancestor enter the difference. Local coordinates use doubles throughout. The physical metre here is independent of the scale `looks` uses for Ray's ground.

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
