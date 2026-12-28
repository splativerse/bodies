# Standpoint profiles and maps

`regions` says where the climates of a planet or moon meet, where its coasts are, and where the snow that lasts begins: as lines of longitude and latitude, for whoever draws a globe or a map. It needs no graphics card and takes about .15 s for a body.

```sh
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/regions p12
```

It reads the bodies as [system](../system/README.md) prints them with their climate, and writes one JSON object.

| Key | What it holds |
| --- | --- |
| `body` | The name of the body |
| `outlines` | Borders between two classes on land |
| `coasts` | Borders between a class and the `sea` |
| `snow` | The edge of the snow that stays all year, on land, between `snow` and `bare` |
| `poles` | For `coarse` and `fine`, the class at the `south` and at the `north` pole |
| `classes` | `letters`, `words`, `color` and the `share` of the whole surface, from 0 to 1. The sea is one of them and comes first, the others follow from cold to warm. `warmth` says where a class stands between the coldest at -1 and the warmest at 1, the same for all bodies |
| `says` | Short sentences for a figure: what stands in for what, what is not known, and why the poles are warm if the axis leans by more than 54 degrees |
| `reasons` | The same at more length |

`outlines`, `coasts` and `snow` each have a `coarse` and a `fine` set of lines. A line has the class on its `left` and on its `right` as one goes along it with north above, `closed`, and `points` as pairs of degrees east and north. Every border is there once. Lines end where three classes meet and at the date line, and the last point of a closed line is its first. Two points are at most 5 degrees apart, so a globe may join them by straight lines.

To fill a region, note that a line around a pole is not closed: it runs from one side of the map to the other. `poles` says what lies beyond it.

## Standpoint profile

Every `regions BODY` reply includes `standpoint`, even when there are
no map boundaries. It uses the [system profile](../system/README.md#standpoint)
and preserves the top-level climate and optional relief maps. Inspect
the provider's summary, facts and limitations together.

```sh
build/bin/system 3 --with climate | build/bin/regions p4 | jq .standpoint
```

| `profile` | Reference | Examples of available facts |
| --- | --- | --- |
| `ground` | Planetary or lunar ground, including seabeds | Gravity, pressure, gas fractions, possible liquids, sea coverage, subsurface heat |
| `envelope` | Hydrogen envelope with no accessible ground | Reference radius, gravity, rotation, irradiation, equilibrium temperature |
| `photosphere` | Stellar emitting surface | Temperature, luminosity, radius, mass, age |
| `annulus` | Ring or belt as an aggregate | Inner and outer radii, mass, bulk ice fraction, largest particle size |

`summary` describes the reference in one line. Insufficient or inconsistent
facts can yield a null profile. A missing target in empty space requires
no body query. `surface` reports whether the model supplies continuous
ground (`present`, `absent` or `unknown`). It makes no promise about
landing at a specific site. `atmosphere` reports retention separately
(`retained`, `lost`, `frozen`, `hydrogen`, `unknown` or `not-applicable`).

`facts` preserves the generator's values, units, origins and null reasons.
Omitted rows remain omitted. For instance, `sea.value = 0` is a dry
result. A null sea fraction can mean the methane inventory is unknown.
A giant has no pressure at a ground surface, even though it has air.
`balance` describes radiative equilibrium. `sea-of` describes a possible
condensate. Local phase, abundance and temperature require separate
measurements. `buried-water` concerns a possible subsurface reservoir.
`sea-solid-density` is the [reference density](../system/README.md#sea-material)
for a sample of the sea material in its solid phase. It can appear alongside
a liquid `sea-phase` without implying any local ice cover.

In the default map, missing or null sea coverage leaves `classes`
empty. For example, system 685713's `p2` has frozen water but unknown
methane coverage. A sea fraction of 1 yields one sea class and no
coastlines. On system 10's `p13`, this is a frozen sea. The class
retains `letters = sea` for boundary matching, carries the label
`phase = solid`, `words = frozen sea` and uses an ice color. The profile is independent of the selected renderer.
The scene adapter reports any substitute terrain on older engines.

An explicit unknown ground reference suppresses ground layers. A
temperature missing its value or expressed outside kelvin, or a pressure
expressed outside bar, suppresses atmospheric climate zones. Valid
coasts and dry relief remain available independently.

`layers` lists available outputs from this request, including `terrain`,
`relief`, `climate`, `coasts` or `snow`. `limitations` identifies missing
models and unexpected units. This version has no vertical model for gas
giants or spatial model for stars. The separate point and binary map
commands keep their existing formats.

## Dry terrain

`regions BODY` automatically selects the dry relief model for eligible
rocky or icy bodies with a known zero sea fraction. If a required input
is unavailable, the response explains why and omits `terrain`. Where a
climate is available, the existing height grid supplies a fallback.
`--heights FILE` overrides automatic selection.

The following commands use the same resolved system from the Bodies checkout.

```sh
build/bin/system - --with climate < system/kept-190.jsonl > /tmp/terrain-system.jsonl
build/bin/regions p8 < /tmp/terrain-system.jsonl
build/bin/regions p8 --terrain-at 3.25 -100.75 < /tmp/terrain-system.jsonl
build/bin/regions p8 --terrain-map < /tmp/terrain-system.jsonl > /tmp/p8.map
```

* The default standpoint uses estimated elevations at cell centers.
  `heightRangeM` gives the lowest and highest samples on this grid.
  A missing climate yields `land` and a reason. An airless world still
  has relief. The climate table clamps elevations outside its range to the
  nearest modeled height. Add `--terrain` to require dry relief explicitly.
* `--terrain-at LAT LON` evaluates one point directly. Angles are degrees
  north and east in the body frame, with north along +Y and longitude zero
  along +Z. `heightM` is signed elevation relative to the reference sphere.
  Negative values represent basins even on an airless body.
* `--terrain-map` streams Ray's `ray-map 1` format. The single `height`
  field contains 720 × 360 little-endian float32 values in metres, one row
  at a time. The southwest corner is (180° W, 90° S). Centers begin at
  (179.75° W, 89.75° S), moving east then north in 0.5° steps. At cell
  centers the map and the point query agree exactly. Between centers Ray
  interpolates the grid and can add local detail.

Both JSON replies carry `terrain.id`. The same identifier appears after
`note terrain` in the map. It includes the model revision, host seed, body
ID, age, effective material and air retention, gravity and radius. Cache
a map by this ID **and** its grid and format. A new terrain algorithm or
parameter convention requires a new model revision. The field is static
at the supplied host age. Changing the camera or the albedo leaves it alone.

The [shared model](../modules/surface/relief.h) supplies seeded noise,
craters and ice relief to [plate](../plate/README.md) and to these queries.
The portrait exaggerates slopes. For the metric estimate, a load of
`density × gravity × height` limits relief to the lesser of 2% of radius
and `strength / (density × gravity)`. The assumed strength and density are
150 MPa and 3300 kg/m³ for rock, 15 MPa and 920 kg/m³ for ice. The model
multiplies this limit by `tanh(relief / 0.05)`, preserving the order of
rims and floors. This is an approximate relief scale for comparison. It
does not model crustal thickness, relaxation over time or local collisions.

The input must identify a host star with a nonnegative signed 64-bit
integer seed and age in Gyr, a planet or moon with class `rock` or
`ice and rock`, radius in Earth radii, gravity in m/s², balance temperature
in K, ice fraction, air retention and zero sea fraction. For an explicit
`--terrain`, `--terrain-at` or `--terrain-map` request, missing values,
wrong units and unsupported surfaces give a diagnostic and nonzero exit.
Only one of these modes or `--heights` can be used at once. Compare
`terrain.id` with the [generated Ray scene](../looks/README.md#dry-terrain-in-ray)
before combining views. The reported range excludes Ray's relief scaling
and added local detail.

### Optional elevation bands

The top-level map always retains the climate result. If that result
has at most one class and the body has measurable dry relief, the
response also contains a `relief` object. A viewer can opt in by passing
that object to its usual map reader. Use the top-level result to report
climate, even when showing an elevation map.

* `relief.layer` is `"relief"`. The layer repeats `body` and `terrain`,
  including the field ID. `unit` is `"m"` relative to the reference sphere.
* Each class has `letters` from H1 (low) to H5 (high), a compact range in
  `words`, hexadecimal RGB `color`, surface `share`, `minM` and `maxM`.
  Intervals include the lower edge. Only the highest band includes its
  upper edge. The palette runs from dark to light in cool grays for ice
  and russet for rock. There is no `warmth` in this layer.
* `outlines` and `poles` follow the climate map format. `coasts` and
  `snow` are empty. `says` identifies the displayed quantity and explains
  the climate result.

The bands adapt to the body's elevation distribution. The outer cuts
lie one standard deviation above and below the mean. The inner cuts
lie a third of a standard deviation from the mean. Each threshold is
rounded to a readable metre interval. Each grid cell contributes according to its spherical area.
The same band label can span different elevations on different bodies.
Use `--terrain-at` for measurements near a simplified contour. A field
with less than one metre of standard deviation has no relief layer.

## Wet worlds, fallback terrain and climate

- **Heights and coasts** come from saved samples of Ray's seed 1 terrain. The current landscape adapter and the map choose the ground and sea fraction with [ground.h](../looks/ground.h). The map uses the nearest available percentage from 0, 5, 10, 20, 30, 40, 50, 60, 71, 80, 90 and 95. When the fractions differ, `says` gives both and the mapped coast may differ from the rendered one. A body without a sea uses terrain without plates. Each grid, such as [ground-71.heights](ground-71.heights), records the source Ray revision and stores heights in whole metres at half-degree intervals. Use `--heights FILE` to supply another grid.
- **The climate** is that of the body, by latitude and height, from [climate](../climate/README.md).
- **The classes** are those of Köppen and Geiger by warmth alone, as if enough rain fell everywhere. The climate has no rain by place, so there are no deserts and steppes, and no dry seasons. `Da` is cold land with a hot summer, where the full rule has `Dfa`, `Dsa` and `Dwa`. All tropical land is `A`. The limits, the words and the colors are the same as in Ray, which has the full rule.

Airless bodies can have relief and a thermal table without atmospheric
climate zones. A giant or a star has no ground map. With a mapped
partial sea and unavailable climate, the classes are `sea` and `land`.

`ctest` compares the areas that the lines enclose with those of the cells. They differ by less than 1 % of the globe for each class, and that is the limit.
