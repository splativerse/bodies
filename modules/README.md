# Rendering adapters

The [system module](../system/README.md) evaluates the facts about each body. [Navigator](https://github.com/splativerse/navigator) passes the selected engine's forms to [looks](../looks/README.md). At startup `looks` registers them with Latentverse and selects compatible adapters. Each adapter reads a resolved entry and adds local scene instructions. Ray can then use those values without consulting the graph during rendering.

## Inspect the assembled schema

Build `looks` and `system` with Qt 6 Core. From the Bodies checkout, point `RAY` at a Ray build and compare these exports.

```sh
RAY=../ray/build/ray
build/bin/looks --schema | python3 ../latentverse/schema.py > system.html
build/bin/looks --ray-forms "$("$RAY" --forms)" --schema | python3 ../latentverse/schema.py > adapters.html
```

Compare **Required fields** with **Advertised fields**. A renderer may
understand a form but omit a field the adapter writes. For example, a
wind adapter needs a complete wind observation, including speed. If the
renderer omits that field, the adapter stays out of the assembled
schema and a scene with stated wind explains the omission. An eligible
adapter still has to satisfy every graph property and unit requirement.

The second export includes the engine capabilities. Look under **Requirements** for each registered extension. The kinds in both exports should match. The local scene graph and the optional atlas are separate configurations.

## Follow one value from system 190

```sh
build/bin/system - --inspect p12.gravity < system/kept-190.jsonl
build/bin/system - --with climate --with places < system/kept-190.jsonl |
    build/bin/looks --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes --place coast p12 |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["scene"])'
```

The [surface adapter](surface/surface.cpp) registers as `bodies.surface.gravity`. It requires the `gravity` property in `m/s2` on the system's planet and moon kinds and the `surface-gravity` form on Ray. For p12 the graph derives 9.9974 m/s² from mass and radius. The adapter emits `(surface-gravity 9.9974)`. The result applies to walking, falling objects and wave dispersion. It approximates gravity as constant with height.

The host skips the adapter when the form is absent. A missing, incorrectly dimensioned or out-of-range value on a particular body leaves Ray's defaults in place and adds a diagnostic to `said`. Views of gas giants have no local ground and skip surface adapters.

## Add an adapter

1. Give the adapter its own directory and build target. Declare graph requirements with `Module::extend`. Register capabilities before dependent adapters and add the callback only after registration succeeds.
2. Read resolved facts, validate units and supported ranges, then append the required scene forms. Keep the generation rules in the domain module and the simulation algorithm in the engine.
3. Add the selection rule in [looks/main.cpp](../looks/main.cpp). Exercise the export, one real system and an unsupported engine in [the program test](../looks/test.py).

The [dry terrain adapter](surface/height_map.cpp) registers
`bodies.surface.height-map` only when the selected renderer advertises
`planet height-map`. It requires a host star, the planet and moon
relationships and the physical inputs listed in the
[terrain contract](../regions/README.md#dry-terrain).
The [scene adapter](../looks/README.md#dry-terrain-in-ray) supplies the
map, its field ID and the renderer's relief scale. Ray retains control of
local detail, collision, weather and plants. Wet bodies still use Ray's
existing ground.

`bodies.surface.radius` registers separately when Ray can accept the
radius of an airless, dry height map. It checks the body's declared
radius and the map metadata. [Projection and terrain identity](../looks/README.md#applying-the-physical-radius)
change together across named views, selected points and the neighboring sky.

`bodies.surface.sea-radius` independently binds a [complete liquid sea](../looks/README.md#complete-liquid-seas)
on a bare sphere. It requires explicit support for a radius on a complete
sea and checks the resolved atmosphere. Gravity, material coefficients
and wind remain independent bindings.

## Anchor a local wind observation

The optional `bodies.wind.observation` extension accepts a steady wind on
a planet or moon. The chart centre is body-fixed. Positive offsets point
east and north. The bearing is where the air moves, clockwise from north.
Missing wind leaves the scene unchanged. Stating zero requests calm.

```sh
build/bin/system 23 --with climate \
  --set p4.wind-latitude=42.054345 --set p4.wind-longitude=131.4098924 \
  --set p4.wind-east=900 --set p4.wind-north=0 \
  --set p4.wind-toward=65 --set p4.wind-speed=9 |
  build/bin/looks --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes --place coast p4
```

The `bodies.surface.sea-wind` adapter requires a liquid sea and Ray's
`sea-wind` form. Both offsets can be omitted to sample the chart centre.
Incomplete coordinates or out-of-range speeds leave a diagnostic. Ray
checks wetness and reports whether the terrain grid bounds the fetch.
A single observation cannot reconstruct a global or time-varying wind field.
