# What a body looks like in Ray

`looks` adapts the output of [system](../system/README.md) to Ray's current landscape scenes. The generator supplies the body's physical properties. The adapter translates them into scene instructions such as the sun's color, intensity and size and the positions of distant objects. Dry bodies can supply their own large-scale relief. Ray adds local detail. Local authored scenes can play without this adapter.

```sh
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/looks p12 p6 --scenes ../ray/scenes
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/looks --quick --scenes ../ray/scenes   # all bodies: can one go there?
```

It prints one JSON object on a line for each body that was asked about, in that order, or for all of them:

```json
{"id":"p12","ground":"continents","places":["coast","orbit","home"],"scene":"(planet ...)","files":{"body.snow":"..."},"said":["..."]}
{"id":"p4","refused":"p4 is a giant. Ray draws only bodies with ground."}
```

- **`scene`** is the text of a scene file, and **`files`** holds what has to stand beside it, by name. Whoever starts Ray writes them into one folder.
- **`places`** are the names of the viewpoints. `home` is where the scene starts, if that is a place to go to.
- **`ground`** stays the same as long as only light, air or snow changed, so the camera can stay where it is.
- **`said`** holds plain sentences about what the picture does not show, and **`refused`** says why there is none.
- **`--quick`** leaves out scene, files and sentences. More keys may come, and a reader skips those that it does not know.
- **`--quick --epoch SECONDS --preview-only ID`** keeps all requested rows, places, positions, debris and physical light samples. Only `ID` gets renderer bindings (`previewFocus`, `previewLights`, `previewSun`, `previewSky`). Use `-` for browsing without a renderer. This limits the per-tick sphere lists to a single viewpoint. Omit the option for ordinary discovery or an unscoped snapshot. Older providers lack this option, so check `--help` before sending it.
- **`--preview-sheet FOLDER`** adds [atmospheric layers](#preview-a-mapped-focus) for that one mapped focus. It requires `--quick --epoch SECONDS --preview-only ID` and an existing directory.

A timed globe uses the same framing calculation for a scene and a preview.
When several compositions score equally, keep the first. A star on the
equator uses the northern view. That makes a zero-tilt planet stable
under small clock steps. A different moon alignment can still change
the best view. Use the supplied `focusFrame.reference.axes` to compare
directions across scenes. The displayed meridian alone includes the
viewpoint's rotation.

`--scenes` names the folder `scenes` shipped with the selected Ray. The adapter starts from `planet/continents.scene`. When the scene explicitly sets `(ground off)`, the adapter uses `planet/frame.inc` if available to load the same camera and flight settings without reading terrain meshes. When the adapter emits `(bare …)`, it selects `planet/bare.inc` only if the renderer advertises that include and the file exists. This keeps terrain and ground materials while leaving out plant meshes. Vegetated scenes and older resource sets continue to use `planet/plants.inc`.

- **`--ray-forms FORMS`** takes the output of `ray --forms`. Use it with `--schema` to inspect the [registered adapters](../modules/README.md) without loading a system. For a local surface, `said` reports when Ray uses default gravity or cannot apply a stated wind observation. A speed of zero requests calm conditions. An absent observation requests no wind change.
- **`--can sky,bare,air,toward`** is the older alternative. It selects other bodies and stars, ground of one color with a frozen sea, a planet without air, and a sun that stands along the axes of the planet. `ray --forms` tells.
- **`--place NAME`** is where somebody wants to go. `night` has another hour than the other places.
- **`--at LATITUDE,LONGITUDE`** wishes for any place on the ground, or with `,orbit` high above it. The answer then has a **`stand`**: the planet as Ray names it in its addresses, the place, the heading and the pitch in degrees, and the height in meters, or none for on the ground. The scene has a viewpoint `there` near it.
- **`--plate PROGRAM --maps FOLDER`** draws maps of the bodies in the sky into that folder. A map that is there is not drawn again.

**Snow:** the climate of the body is worked out again from the values that were read, and gives the share of the year under snow by latitude and height as a table of plain numbers, `body.snow`. This happens only with a Ray whose own `continents.scene` names such a table. Snow cover and sea phase are separate. The forest gives way where snow lies all year.

- **Color and strength** follow from the temperature of the star after Planck, at three wavelengths, and from the light that reaches the body. A cool star sends much of its light as infrared, so less of it can be seen.
- **Size** follows from the radius of the star and the distance.
- At the Earth's values color, strength and size are those of the sun in `planet/continents.scene`, which is low and a little warm.
- **Where it stands** follows from the orbit, the lean of the axis, and what the orbits tab makes up ([places.h](../system/places.h)). That fixes the latitude over which it stands. No data say how far the body has turned, so the hour is chosen: the morning when the sun stands 10.4 degrees high at the coast, or a little later or earlier, see [below](#one-star-at-every-hour). The view there turns so that the sun is in it. The place in orbit moves along its latitude until the ground below has light. For any other place in the wish (`at`) the hour is the morning there by the same heights, and `stand` says where the camera belongs and where it looks. A scene does not know the height of the ground, so `stand` leaves that to Ray.
- Light below .02 and above 4 times that of the Earth is drawn at these limits, and the disc at most 5 degrees in radius. They are chosen by eye.

With `--can sky`, for a Ray that knows `distant` with a `light` of its own and `far-lights`, [sky.h](sky.h) adds the other bodies of the system, each where the orbits tab has it. By day the view on a moon goes to its planet, with the sun if both fit. There is one more place then, `night`, at the same coast: the sun is at least 16 degrees below the horizon, since the last light in Ray's air is brighter than most planets before that, and of all such hours it is the one with the most bright bodies up. A moon always turns one side to its planet, so its night is another place than its coast.

- **All lengths grow** by the radius of Ray's planet against that of the body. So each angle is as on the true body.
- **Faces.** A body from a third of a degree on gets a map of `plate`, with `--plate`, and its broadest ring a strip. Smaller ones have one color, the mean of the pictures there, as bright as the albedo says. A moon turns longitude 0 to its planet.
- **Light.** Each body says from where its star shines on it and how strongly, against the light on the ground here.
- **Stars** are those of [neighborhood](../neighborhood) down to magnitude 6.5, made up from the seed. They come as a file beside the scene.

Ray's own ground stands in for that of every body, with its own size and air. `said` holds plain sentences about what the picture does not show, such as ice. A body of which nothing says how much light it gets has no scene, and `refused` says why.

## Shared surface relief

In the kept system 190, try `go p8 globe` and orbit with a right drag in
mouse look. These Ray captures use the same view, body and star.

| Colour alone | Colour and relief |
| --- | --- |
| ![p8 with a smooth lighting normal](figures/p8-colour.png) | ![p8 with sunlit rims and shaded crater floors](figures/p8-relief.png) |

```mermaid
flowchart LR
    Body[Seeded body] --> Field[Surface colour and height]
    Field --> Portrait[CPU portrait]
    Field --> Map[Tagged surface map]
    Map --> Globe[Ray lights the globe]
    Field --> Dry[Dry relief in metres]
    Dry --> Grid[Half-degree height map]
    Dry --> Standpoint[Standpoint and site samples]
    Grid --> Local[Ray local terrain and added detail]
```

`plate` samples one height field for the portrait and the globe. The packed
PNG contains the relief in straight alpha, as described in the
[map contract](../plate/README.md). Ray filters the height separately
and uses the viewing angle and incident light to shade each resolved patch.
The map carries no baked sun direction. This example uses a 2048 × 1024
map. Ray reported 4.0 MB for colour and height together, up from 2.7 MB
for colour alone.

The CPU portrait has its own light and framing. The local `orbit` and
`surface` views share the crater locations and roughness of the portrait
when the dry terrain adapter is available. The portrait exaggerates slopes.

## Dry terrain in Ray

When Ray advertises `planet height-map`, supply the usual `--plate` and
`--maps` options with an existing writable map directory. For a dry body,
`looks` evaluates the [metric relief provider](../regions/README.md#dry-terrain)
in process. The first visit streams a complete grid to an atomic file.
Other viewpoints reuse the file after checking its length and header.
`--quick`, `globe` and `moons` skip dry terrain generation.

The JSON reply includes `terrain.id`, the same field identifier as
`regions BODY --terrain`. The scene names the grid in
`(height-map "path" "id" SCALE)`. Its grid and point samples retain the
provider's raw elevations. Ray scales the grid by `terrain.renderScale`,
the lesser of 1 and `6000 / limitM`, to leave 3 km for local detail within
its 9 km height budget. Compare
a provider sample with Ray at a grid center before scaling and added detail.

The scene origin is latitude 0°, longitude 0° on the reference sphere.
The `ground` key and `stand.planet` identify the same projection. Named
`surface`, `night` and `home` visits supply a `stand` without a height.
The host sends this to Ray so it can resolve the ground. The scene's
`there` viewpoint is an approach above the terrain, suitable for startup
while the ground is being resolved. `orbit` retains its orbital viewpoint.

A missing capability, missing input or cache failure preserves the previous
mountain scene and explains the fallback in `said`. Partial seas keep their
existing terrain and coastline rules.

### Applying the physical radius

With `planet radius`, `height-map`, `bare`, `air` and `cover-zero`,
the [radius adapter](../modules/surface/height_map.cpp) can place a
dry, airless planet or moon on its own sphere. Inspect a generated example
at a fixed epoch.

```sh
RAY=../ray/build/ray
maps=$(mktemp -d)
build/bin/system 109 --with climate |
    build/bin/looks p4 --epoch 7500 --at 22,-133.55,orbit \
        --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes \
        --plate build/bin/plate --maps "$maps" |
    jq '{ground,stand,terrain,said}'
```

For 109 p4, `terrain.radiusM` records 4,444,065.566 m from the graph.
The scene requests `(radius 4444066)` in whole metres and reports
`terrain.referenceRadiusM = 4444066` and `terrain.radiusExplicit = true`.
The terrain token is `1-map-<terrain.id>-r4444066`. Neighboring bodies,
rings and tracks retain their physical distances. The named orbit keeps
its 5,000 km altitude and points at the same surface coordinates as the
template. A selected orbit looks down at the requested latitude and longitude.

The supported interval is 100,000 through 20,000,000 m after rounding.
Mapped scenes outside this interval, with retained gas, clouds, additional
geometry or a missing renderer capability keep the Earth-sized projection.
They report `radiusExplicit = false`, `referenceRadiusM = 6371000`, the
original `1-map-<terrain.id>` token and an explanation in `said`. Their
neighboring sky scales by the ratio of applied to physical radius. The
cached relief grid is independent of this choice. Compare
`referenceRadiusM` with Ray's terrain telemetry before transferring a
Cartesian pose. Ray's site report uses `radiusM` for its sample footprint.

### Complete liquid seas

The independent `bodies.surface.sea-radius` adapter uses the same radius
interval for a known surface with `sea = 1` and `sea-phase = liquid`.
It needs the standard plates template and Ray's `planet` fields
`radius-sea-full`, `radius`, `sea-full`, `sea`, `bare`, `air` and
`cover-zero`. No relief grid is needed. The sea level defines zero height.
The ground below it is still an estimate.

This projection requires vacuum or a resolved clear gas. For gas, the
rounded radius must be at least 50 atmospheric scale heights. Unknown
cloud cover allows a clear preview, with an explanation in `said`. A
positive cloud fraction, unsupported atmosphere or missing capability
keeps the previous projection. An out-of-range radius leaves a usable
gas model intact. Partial seas and solid surfaces keep their own rules.

```sh
build/bin/system 66 --with climate |
    build/bin/looks p1 --epoch 0 --at 12,-34,orbit \
        --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes |
    jq '{ground,stand,terrain,said}'
```

For this example `terrain.radiusM` is 10,090,198.67 m. The renderer uses
10,090,199 m with gravity 20.7124 m/s² when it advertises `surface-gravity`.
The terrain token `1-plates-sea1-r10090199` identifies both `ground` and
`stand.planet`. The equatorial origin and local east, up and south axes
stay fixed. The surface camera starts 3 m above sea level.

A renderer advertising `local-solid box` can also receive an authored
placement for this exact token. Both quick discovery and full visits
read `placements/66/1-plates-sea1-r10090199.jsonl` under the configured
resource root. Ray checks the included geometry. A placement saved
for the Earth-sized projection stays attached to that projection.

### Complete frozen seas

For `ground = yes`, `sea = 1` and `sea-phase = solid`, the
`bodies.surface.ice-radius` adapter uses Ray's `planet` fields
`radius-sea-ice`, `radius`, `sea-full`, `sea`, `bare`, `ice`, `air` and
`cover-zero`. The same template, radius range and atmospheric checks
apply as for a [complete liquid sea](#complete-liquid-seas). A renderer
with only `radius-sea-full` keeps the Earth-sized frozen sea. Partial
seas retain their existing coastal projection.

```sh
build/bin/system 10 --with climate |
    build/bin/looks p13 --epoch 0 --at 12,-34,orbit \
        --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes |
    jq '{ground,stand,terrain,said}'
```

For 10/p13 the graph supplies 2,949,804.855 m. Both `ground` and
`stand.planet` identify `1-plates-sea1-r2949805`. The scene keeps its
gas column and uses a clear preview because cloud cover is unknown.
[Ice reflections](#reflections-on-a-solid-sea) are independent of the
radius choice. Without `solid-facets` the same ice surface is diffuse.

For frozen water, the region worker uses the same radius as the scene.
Compare `surfaceStream.referenceRadiusM` in the scene receipt with
`referenceRadiusM` in the worker manifest and `radiusM` in each request.
The worker rejects a mismatch. An older frozen manifest omits the field
and still expects 6,371,000 m. The same 40 m survey spans a larger angle
on the smaller sphere. The fixed survey preserves its fragment identities
and dimensions. Streamed pages cover different physical areas, so compare
their digests only within the same projection.

## The ground

[ground.h](ground.h) says which ground of Ray stands in, by the water of the body. Whoever draws a map of a body has to ask there too.

| The body | Ray's ground | Color, snow and sea |
| --- | --- | --- |
| Liquid water possible, positive sea coverage | Continents of plates | Optional preview plants, snow by the climate, open water |
| A sea, but frozen | The same coasts | Bare rock, snow by the climate or everywhere, a sea of ice |
| Ice, and no sea | Dry relief or fallback mountains | White all year, steep rock shows |
| Only rock, or the water boils away | Dry relief or fallback mountains | Bare rock without snow |

**Preview vegetation** follows the selected [biosphere profile](../system/README.md).
If the body row carries `biosphere` or `biosphere-key`, only `established`
permits Ray's stock coastal plants. The scene notes label this legacy
preview when the view lacks a local placement resource. Sterile,
missing and unresolved occupancy suppress plants with the `bare` form.
If the renderer cannot exclude vegetation, the adapter refuses the view.
A space view with ground disabled is still available on capable renderers.
Catalogues without either property retain their original preview.

**Continuous placement** starts when the launcher supplies a region worker
and the renderer advertises `scatter-v1`, `scatter-layered`,
`scatter-prototypes` and `scatter-stream`. For an established community
run `./splat 17305 --with biosphere --no-session` and enter `go p2 coast`.
The location selects the observer. Other sites on this terrain use the
same population rules. A sterile or unresolved site supplies no plants.

Keep the `kept` header when piping a saved catalogue to `looks`. It tells
the worker to use the saved draws, including the climate inputs that
govern placement. Without a header the worker regenerates draws at full
precision. If an established host fails validation or the build lacks
Life, the stream reports `unavailable` and the scene uses bare terrain.
Renderers unable to disable stock plants receive a refusal instead.

For dry relief and frozen seas the additional capability is
`scatter-solid-stream`. Try `go p5 -7.3377269 -28.3366886` in system 190 or
`go p13 0 0` in system 10. The [substrate sampler](../modules/substrate/README.md)
supplies blocks, chips and area coverage for smaller particles. Each cell
has a budget of six blocks and eighteen chips. Twenty-four reusable shapes
approximate the sampled aspect ratio and thickness while preserving nominal
plan area in the placement records. The illustrative grain diameter is 1.5 mm. Area estimates do
not locate individual grains. Unsupported materials retain bare terrain
and a reason in the scene receipt. Life is optional.

### Native fragment shapes

The `fragmentShape` receipt identifies the provider, revision, sampling
level, form and assumptions. [Lithos](../modules/lithos/README.md) supplies
fresh fracture geometry for supported mineral ground and ice of unknown
composition. Confirmed frozen water uses freezing relief. On mixed shores,
12 mineral shapes share the palette with plants. The same contact rule
used by the [site survey](../sample/README.md#survey-the-horizon-and-potential-drainage)
screens the host. Placement also checks the rest of the cell for water.

Revision 2 keys the broken faces to the body seed and prototype tag
under `fragment-shape/2`. The illustrative joint control ranges from
12 to 100. Dry and frozen bodies have 24 slots. Mixed ground uses 12.
Chips and blocks sharing a slot repeat the mesh at their own size and
rotation. Changing the fracture envelope changes the exported OBJ and
scatter resource ID. The worker still reads the same `surface.json`.
Keep the original OBJ files to replay an archived silhouette.

Each level 2 mesh has 320 faces. The adapter fits thickness and burial to the bin and
limits horizontal extent to the smallest reserved disk in it. The resulting
silhouette can occupy less area than the nominal footprint. Ray receives
standard OBJ triangles and the provider's linear diffuse reflectance.
It computes normals and lighting at the fitted size. The study's baked
colors stay out of the material. Chips currently share scaled block
shapes. Neither regional wear nor individual grain geometry is resolved.

The [worker protocol](#inspecting-a-streamed-surface) carries a host
catalogue, terrain revision or species pool, simulation epoch and reusable
models. Each request uses the same spatial cells whichever direction the
observer approaches from. The [surface sampler](../sample/README.md) owns
ground influence and cross-boundary placement. Static resources remain
readable for historical scenes and compatibility tests.

For living surfaces, `looks` prepares the [Life shapes](https://github.com/splativerse/life#generate-a-rooted-plant)
for the scene. Revision 2 provides 24 tuft meshes and 18 woody meshes,
including pole, compact and branching forms. The material library
distinguishes opaque bark and translucent foliage. A positive trunk
radius gives the renderer a solid contact dimension. Each worker checks
the pool ID and reads a compact `palette` in `surface.json`. Each entry
holds lineage ID, variant, model name and measured height in metres.
At startup each worker checks the height against the matching Life
prototype and discards the geometry. Regional requests reuse the verified
table and need no OBJ files. Older manifests without a palette or
morphology revision use the original tuft names and stock trees.

Revision 3 adds six flexible flowering herbs. The table now has 48
plant models and can share a scene with the 12 mineral shapes. A
lineage can have multiple models with the same variant index. Use
the model name and variant together when resolving geometry. Life
chooses the shape after establishment and supplies the measured top.
The worker preserves the lineage, root ID, parent and supported
height. For an accepted flowering root, inspection adds
`morphology: flowering-herb` to the ordinary tuft properties. The
annotation describes appearance only. Revision 2 manifests still
select their original models.

When a stream renderer also advertises `planet scatter-pieces-v1`,
Looks requests optional face groups from Life. Each herb OBJ keeps
all its faces and appends `# ray-piece-v1 FIRST COUNT` lines. Each
line identifies one interval of a blade or petal by zero-based
triangle index and positive triangle count. Groups are ordered,
disjoint and restricted to one material each. Ungrouped faces keep
their ordinary rendering path.

The optical resource ID in `surface.scatter.json` includes the OBJ
bytes, so it changes when a model gains hints. The placement manifest
in `surface.json`, worker responses, root IDs and parent links stay
identical. Omitting the capability preserves the original OBJ files
and resource ID. Mineral-only streams are unchanged in either mode.

**Sea coverage** in the Ray landscape is a visual approximation. An exact fraction of one uses a continuous ocean when Ray advertises `planet sea-full` and can represent the phase. The `surface` camera starts 3 m above the equator at longitude zero and can settle to walking height. There is no coast. The seabed is a substitute. Partial seas use whole percentages limited to 3–95%. Engines without the capability use that range even for a complete sea and report the approximation. For each share, [shares.h](shares.h) stores a starting point and a coast taken from Ray's seed 1 terrain. An address there names the share too, such as `1-plates-sea0.11`.

When sea coverage is unavailable, Ray can still show fallback mountains. The adapter reports this substitution in `said`. The mountains and any white ice cover in this view give no evidence about conditions at a particular site. An explicit unknown ground reference prevents surface placement. A space view is still possible when the renderer supports it.

Bare ground uses `ground-color` when available, otherwise the color of the distant body. Partial seas offer a `coast` viewpoint. Dry terrain offers a `surface` viewpoint on a summit. When Ray lacks `bare` or `ice`, the scene uses a clearing or open water and reports the substitution in `said`.

### Inspecting a streamed surface

For a scene with a `surfaceStream` receipt, pass its `surface.json` to
`looks --surface-worker surface.json`. The worker accepts one JSON
request per line. A request identifies a cube region in `home` as
`[face,x,z]` and supplies the displayed `radiusM` and 64 `cells`.
Each cell holds a unit direction in three components, ground and sea
heights in metres, grade and wet fraction. See the [region
sampler](../sample/README.md) for neighboring measurements.

On dry mineral and icy ground, `dryGrade: 1` in the resource and
`surfaceStream` receipt selects [cover at the supplied centre
grade](../modules/substrate/README.md#dry-sites-with-a-local-terrain-normal).
Detailed pages and their block-only summaries use the same 64 cell
measurements. The resource hash reflects the choice of grade source.
Candidate IDs and prototype meshes retain their original keys. Dry
resources without this field use the original half-degree relief slope.
A frozen sea still assumes a level interface.

For living surfaces, `placementRevision` in the receipt and resource
selects Life's root placement rules. Revision 3 uses the expected crown
area over supported sizes. The worker reads older resources without that
field as revision 2, which budgets mature crown area. The resource hash
changes when placement rules change. The species pool and stable root
keys use their original revisions.

### Habitat profile for review

Build with the matching Life provider on `feature/habitat-populations`.
Set `SPLATIVERSE_SURFACE_PROFILE=habitat-v1` when producing a **new**
scene. Living surfaces record placement and morphology revisions 4.
Surveyed mineral plates also record `chipSupplyRevision` 1. Leaving the
variable unset preserves the defaults. Workers follow the saved manifest
even when the environment has changed. Revision 4 uses the same palette
budget. Inspection can report `upright-tuft`, `layered-crown`,
`rayed-herb` and `cupped-herb` alongside earlier labels.

Send `"inspectCanopy": true` on a living region request for a row-major
`canopyCells` array. Each resolved plot reports projected `cover`,
expected stems from crown size (`expected`), local `limit`, roots
`admitted` by Life and `established` after regional competition.
A null entry means the plot had no growth report. These counts precede
renderer selection. Omit the flag for ordinary delivery.

### Planted surface boundaries

On planted surfaces, `vertexHalo: 1` in the resource and receipt
selects the [three-face soil calculation](../sample/README.md#resolve-a-region-of-established-plants)
for roots and shoots near cube vertices. The field changes the resource
ID independently of the species pool and placement keys. Resources
without it replay the earlier calculation in the requesting page's
chart. Those pages can name a parent missing from its home at a vertex.

New living resources and their receipts carry `rootContactRevision: 1`.
The worker resolves the 10 cm stem spacing rule before spread. For
level-zero requests include the same 36-cell border for canopy and
full detail. Without that border only internal contacts can be resolved.
Omitting the revision restores the previous per-cell rule. An unknown
revision fails to load. Static coasts report `lifePopulation.rootContactRevision`
and count excluded roots in `lifePopulation.contactRejected`.

For a distant canopy estimate, send `"woodyOnly":true` and
`"surveyLevel":L` without a halo or facts. Levels 1 through 9 index
a tile spanning 2ᴸ regions on each axis. The worker echoes both `home`
and `surveyLevel`. It evaluates the same growth rules in 64 representative
plots using the supplied terrain samples. Record positions identify plots
within a normalized 128 m square. Use their shape and density to estimate
cover. Resolve individual roots and their IDs from detailed pages only.

With `scatter-solid-stream`, rocky plate worlds with a partial liquid
sea can add [mineral fragments](../modules/substrate/README.md#rocky-shores-with-a-local-survey)
on surveyed dry ground. `plateFragments: 1` in the manifest enables
twelve rigid prototypes. An explicitly sterile body such as kept 190/p12
uses only these prototypes on bare ground. A populated world such as
5158/p3 keeps the planted material grid and adds these shapes to the
same stream as the roots. Mixed pages reserve up to 640 records for
blocks and chips. Canopy surveys omit both.

New solid streams and site fragment reports carry `chipSizeRevision: 1`.
The [substrate provider](../modules/substrate/README.md) varies the
equivalent plan diameter continuously from 12 to 24 cm on rock and ice.
The stream scales a shared model by diameter divided by 1.2 m, so
one shape can appear at many sizes. Older manifests without this field
retain the 12 cm diameter. Unknown revisions fail to load. Block and
plant placement keys stay fixed. The new size can change which chips fit.

On mixed pages `basalContactRevision: 1` reserves Life's basal disk for
each established root and shoot before delivery limits. It uses growth
form and resolved height. A change in the visible trunk base alone leaves
stone placement intact. Resources without the field retain the previous
palette measurement for replay. The fragment side still uses a conservative
bound that includes the quantized stone. The test covers contacts within
a region, with no cross-region guarantee.
Older manifests keep their
original palettes. Inspect the replay and wet exclusions with
`ctest --test-dir build -R looks-stream-replay --output-on-failure`.

A new dry or plate resource advertises `reliefStencil: 1`. When Ray
also sends `reliefM`, each of 64 rows supplies four edge elevations in
metres, ordered −X, +X, −Z, +Z. The [mineral rule](../modules/substrate/README.md#where-mineral-blocks-collect)
runs on both delivery levels that include blocks. The measurement
does not change the seven numbers in a cell. Older requests or resources
keep the previous rule. A malformed active stencil fails the request.
Block labels include `placement: relief-1` when the rule applies.
With `blockProfile: 1` and both height arrays, each `profileM` row
adds three heights from centre to edge in each of the four directions,
12 numbers in total. The provider applies the [connected rise](../modules/substrate/README.md#how-much-of-the-bank-is-connected)
to the sampling distribution. The block label also reports
`sizeModel: bank-1`. Older readers and resources retain edge placement.
Frozen water and dry ice retain their earlier placement.

The worker resolves the population and material grid before applying
the 32,768 record limit. Each region can contain at most 8,576 primary
roots. If their shoots exceed the remaining capacity, all primaries
stay and a stable rank of shoot IDs decides which shoots to send.
`omitted` reports how many were left out when this happens. `limited`
counts delivered shapes whose scale reached the display limits of
0.01 to 2 or the 52 m height ceiling. The physical height remains
available in the inspection data.

Add `"facts":true` to inspect accepted placements. The reply gains a
`facts` object while the original records and material grid stay identical.
The consumer joins by **input record index** before dropping unsupported
placements. It can report the nearest accepted item in this region with
its stable ID, local coordinates and provider measurements. Position
comes from the placement record. Dimensions describe the sampled item
before mesh approximation or display limits.

Full rooted pages also report `facts.population` from the
[regional census](../sample/README.md#resolve-a-region-of-established-plants).
The `provider` is `life.population` and `pool` identifies the lineage pool.
`count` includes local primaries and shoots before the delivery limit.
`externalParents` counts distinct primary IDs referenced on other pages.
Neither remote primaries nor mineral fragments contribute to `count`.
A flooded page can report zero. Canopy estimates and solid-only pages
omit this object. Terrain checks at the client can further reduce the
number of accepted placements.

| Provider revision | Shared labels | Measurements in row order |
| --- | --- | --- |
| `land.population/1` | `lineageId`, `form`, `stratum` | `heightM` |
| `land.population/1` on a mineral placement | `material`, `phase`, `layer` | `heightM` above contact |
| `substrate.fragments/1/plates-1` | `material`, `phase`, `layer` | `majorM`, `minorM`, `thicknessM`, `burialM` |
| `substrate.fragments/1/visible-2` | `material`, `phase`, `layer` | `majorM`, `minorM`, `thicknessM`, `burialM` |

In version 1, `facts.revision` identifies the provider rules.
`facts.rows` contains base64 little-endian data with one row per
placement, up to 32,768, without a second count. Each row starts with
a byte indexing `facts.labels` and an unsigned 16-bit parent index
into the placement records. A value of 65535 means no parent. A value
of 65534 introduces a parent from a neighboring region, encoded as a
one-byte length followed by 1–128 ID bytes. The row ends with one
32-bit float per key in `facts.measurements`, up to four.
A chip can be secondary without a parent. The [worker
test](region_facts_test.py) decodes both streams together.

### Explain a bounded plant population

With Life enabled, add the following fields to a full level-zero
`--surface-worker` request with its 36 halo samples.

```json
{"facts":true,"explain":{"x":123.901,"z":125.736,"radius":2.5,"limit":128,"only":true}}
```

The closed disk uses nominal page metres from the northwest corner,
positive east and south. The centre may lie up to one radius outside
the page. Request every intersected owner separately. The radius must
be positive and at most 16. The limit bounds returned decisions to
1–256 per page. Optional `clip` is a half-open rectangle
`[left,top,right,bottom]` within [0,128] on each axis. Clipping affects
inspection only. The surrounding plants still compete.

`only` stops the rooted worker after the registered census and returns
`home` and `explanation`. Omit it to compare against the usual records.
Version 1 reports the pool, revisions, epoch, number considered and
decision rows. A row identifies the candidate, page cell, lineage,
parent for shoots, and the fine-soil test when applied. An established
ID must also occur in `life.population`. Eligible roots include their
flowering draw. The other outcomes are `soil`, `contact`, `no-growth`
and `no-lineage`. The last two concern a shoot's destination.

`complete` covers this page's requested subset after initial placement.
A `truncated` result cannot prove absence. A mineral-only worker can
report `sterile` from explicit host evidence or `unavailable` otherwise.
A missing Life build cannot replay a rooted stream. A canopy estimate
cannot explain individual plants. See the [regional sampler](../sample/README.md#inspect-plant-decisions)
and run the `looks-stream-replay` test for request limits and byte parity.

### Thermal emission

Try a generated airless rock with a renderer that advertises `planet thermal`.

```sh
RAY=../ray/build/ray
build/bin/system 109 --with climate |
    build/bin/looks --ray-forms "$("$RAY" --forms)" --scenes ../ray/scenes --place orbit p4 |
    jq -r '.scene | split("\n")[] | select(startswith("(planet "))'
```

The [adapter](../modules/surface/thermal.h) registers as `bodies.ray.thermal`
when the planet supports thermal emission, bare terrain, ice and atmosphere
control. It checks dry ground and vacuum and translates the two
[thermal fluxes](../system/README.md#thermal-emission-from-dry-ground)
to `(thermal 140.77 1600450)` in W/m². The values represent uniform
emission and additional emission at normal incidence. Ray supplies the
local direction to the primary light. Thermal power leaves the reflected
ground color unchanged even when the renderer lacks this capability.
The optional form applies to local terrain. A distant mapped globe
still shows reflected light only. The display scale for emission and the
existing limit on stellar brightness prevent a direct brightness comparison
between the rendered sky and the physical spectrum.

### Reflections on a solid sea

For a continuous sea with known ground and an explicit solid phase, the
`bodies.surface.solid-facets` adapter reads [two dimensionless values](../system/README.md#sea-material).
It requires Ray to advertise `sea`, `sea-full`, `bare`, `ice` and
`solid-facets` on `planet`. The graph's refractive index must be in
[1, 3] and its per-axis RMS slope in [0.001, 0.5]. An index of 1 matches
the exterior medium. A missing or unsupported coefficient leaves the
existing diffuse ice and adds an explanation to `said`.

System 10's p13 supplies `(solid-facets 1.309 0.015)` alongside its ice
colour. The roughness estimate changes reflections only. The surface has
no liquid waves, floating ice or simulated fracture. For a comparison
with the same phase, use `--set p13.sea-index=1` in `system`.

### Liquid materials

The `bodies.surface.liquid` adapter registers when Ray advertises a sea and all four material fields `liquid density tension ior`. The adapter accepts finite values in supported units and ranges for an accessible surface with positive coverage and a liquid phase. Invalid or incomplete properties leave the default water material in place with a diagnostic. The same material form accepts other numerical coefficients. The name of the liquid never enters shader selection.

Density and surface tension drive the wave spectrum. The refractive index drives reflections. The [body-level estimates](../system/README.md#sea-material) specify reference conditions. Absorption and scattering still use the default optical medium. The preview uses a terrestrial vegetation palette only for partial seas consistent with a liquid water cycle. It supplies no evidence of life.

### Atmosphere and surface ice

Read `air` and `water` separately. At generator revision 4, `p2` in system 847291 has a frozen-out atmosphere and a null pressure with an explanation. In system 685713 the surface water on `p2` is frozen while the atmosphere has a pressure of 3.25251 bar. Keep the system identity alongside the body ID. The two scenes may use the same terrain token.

When `air` is `lost` or `frozen`, a renderer advertising `planet air` gets `(air 0)` for a black sky without clouds. Otherwise the adapter reports a substitute sky. A null pressure alone cannot establish a vacuum.

With `planet gas`, `planet cover-zero` and `sun toward`, the registered
`bodies.ray.gas` adapter passes [molecular optical depths](../system/atmosphere.md)
to the terrain scene. For 16 p3 the scene receives the following fields.

```
(gas (height 5684.93) (scatter 0.219955 0.408884 1.02774) (absorb 0 0 0)) (cover 0)
```

The depths integrate a vertical exponential profile to infinity. Ray
truncates it at 100 km. Zenith transmission in each band is
`exp(−(scatter + absorb) × (1 − exp(−100000 / height)))` with height in
metres. With no absorption data this clear preview reports a zero
absorption assumption. An incomplete spectrum, positive cloud cover,
height outside 1000–20000 m or total optical depth above 8 in any band
selects the legacy sky and reports why. The graph retains the full values.

For the legacy sky, the registered `bodies.surface.air-column` adapter estimates the mass of air above a unit area from surface pressure divided by gravity. Relative to Earth's reference column this is `(pressureBar / 1.01325) × (9.80665 / gravityMps2)`. The adapter only accepts positive values in bar and m/s². Ray keeps an Earth-like vertical profile and scattering coefficients and caps the density at one Earth column. The session reports clipping and missing inputs. This approximation does not model gas-specific colors, aerosols or clouds.

The cloud model separately supplies `cloud`. With `cover-zero` support Ray can skip clouds while keeping the sky. An explicit zero means clear sky. If the model has no coverage value, the adapter omits clouds and reports the unknown value as such. Positive coverage is limited to 0.05–0.95. Older renderers retain the terrain template's fallback when coverage is unknown.

Run `ctest --test-dir build -R '^looks-seeds$'` from the repository root to compare both systems at 23.5° north, 45.5° west, then regenerate the first one. The check also exercises a renderer without the air control.

## Whole bodies and their moons

Start `./splat kinds` and open the places for a body. The [example system](../system/kinds.jsonl) supplies deliberate examples of the [thirteen queries](../system/kinds.txt). The generator reads properties such as iron fraction, air, ice, relief and heating. A body's name does not select its appearance. For example, airless metal-rich ground has darker, greyer patches. Dry basins under air accumulate warm dust. These colours illustrate the inputs and are not a measured spectrum.

![Ray renders of all thirteen examples, followed by the moon system, coast and studio camera guides.](figures/body-views.png)

| Try in the session | What to look for |
| --- | --- |
| `go iron globe` then `go desert globe` | Compare exposed rock and dust-filled basins. |
| `go lakes globe`, `go continents globe`, `go ocean globe` | Compare the amount of water with the land and cloud cover. |
| `go ice-giant orbit` then `go giant orbit` | Compare the atmospheres and the broadest ring around each. |
| `go giant moons` then `ray hud maximum` | See the moon paths, the size of the giant and the width of the view at its centre. |

`globe` adds a whole-body map for solid planets and moons. Wet worlds still use Ray's built-in terrain for `orbit` and ground views. Coastlines can differ from the globe. Hydrogen envelopes and giants have an `orbit` view and no ground. For a parent with moons, `moons` backs the camera out to include the outer paths. The phase angle stays at 60 degrees, with three quarters of the disc illuminated.

- **Provider contract.** With `planet ground` in `ray --forms`, the space scene turns off the stand-in planet. Older engines keep their previous places and may show their own planet behind the camera. Supply `--plate` and `--maps` for texture maps. Without these, bodies have solid colours.
- **Geometry.** Where Ray offers both `distant focus` and `track`, the reference body supplies metres per scene unit. The positions and ellipses come from the same orbital elements used by Navigator. Only the local family supplies paths. Their phase and orientation are illustrative. The renderer projects the supplied ellipses with the live lens.
- **Lengths.** A uniform scale places the reference centre 10,000 km away in scene units. That keeps camera motion practical across body sizes and preserves angular sizes. The HUD reports physical lengths. During free movement Ray keeps the camera just outside each sphere.
- **Lighting.** The adapter limits exposure to make distant and close planets visible. The maps show reflected light, including on molten terrain. Ray draws spherical bodies and one ring per body.

For a focused distant body, `render.<id>` reports the compiled `axis`, `turnDeg`,
`radius` in scene units and `metresPerUnit`. The product of the last two
recovers the physical radius within scene rounding. A mapped body also lists the
`picture` filename. A hydrogen envelope can include Plate's `bandFrequency` and
`approximation`. The base map follows the body's rotation. Its painted
clouds stay fixed in that frame.

### A drifting ice sheet

For a hydrogen planet's `orbit` or a solid body's `globe`, a stated
wind or any ice control requests a separate atmospheric sheet.
The same adapter handles prescribed extinction and particle estimates. Looks queries the same `bodies.column-ice-sheet` provider as
[`sample`](../sample/README.md). It checks the physical radius against the
scaled sphere. Supply `--plate`, `--maps` and a renderer advertising
`distant light picture sheet`. The sheet supplements the base map, so cloud
features painted on that map can remain visible underneath.

Inspect `render.<id>.sheet` for the provider revision, status and actual
representation. A rendered sheet carries peak optical depth, radius ratio,
drift in radians per second and the SHA-256 of its uncompressed RGBA pixels.
For an 8-bit mask the PNG repeats the linear value in each colour channel
with opaque alpha. Regional masks use the two-byte encoding below.
Ray applies the drift at the selected epoch. The albedo
`(0.92 0.95 1)` is illustrative. Zero depth, missing data or missing renderer
support leave the map alone and include a reason. Local terrain, family
views and ordinary quick previews do not generate a sheet.

A planet can use `level-ice-latitude` to request a
[seasonal source](../sample/README.md#a-seasonal-ice-band). Supply wind
and extinction as above. Read `render.<id>.sheet.band` for source latitude,
step and mass per area. Read `width` and `height` for the actual mask size.
Only the supplied global parcel always uses 512 × 256. The horizontal
extent of a seasonal source is independent of the vertical thickness.

For a [regional source](../sample/README.md#regional-ice-layer), read
`render.<id>.sheet.regional` for the supported count, area fraction,
seasonal step and centroid. Peak depth can be hundreds of times the
depth around a pole. The 1,024 × 512 mask uses `sheet-depth16` and
`(precision 16)`. Each PNG pixel encodes the unsigned linear value in
red (high byte) and green (low byte). Blue repeats red and alpha is 255.
Ray unpacks `(256 × red + green) / 65535` before filtering. The digest
covers the decoded RGBA bytes. Compare the [provider's local depth](../modules/weather/README.md)
with the mask at the same phase and body coordinates.
A reader without this capability receives an explicit omission. Existing
single bands, supplied gas and fine detail keep their original encoding.

If `distant` also advertises `sheet-band` and the sample resolves a
width, Looks adds `(thickness RATIO)` inside `sheet`. The record reports
`geometry` as `band` and `thicknessRatio` as the full width in bulk radii.
The slab is centred at `radiusRatio` and uses the same mask and integrated
vertical depth. Older sheet readers, unresolved spreads and faces outside
Ray's radius range or precision retain `geometry` of `thin`. The record
includes a reason and omits the width.

With `sheet-detail` in addition to `sheet-band`, a band also carries
`(detail "file" REPEATS)`. The nested `detail` record gives the filename,
dimensions, horizontal repeat count and RGBA hash. The tile repeats
in both directions. Its [fine structure](../sample/README.md#suspended-ice-and-optical-depth)
drifts with the coarse mask. A band without detail support or with a
failed tile write keeps the original mask and reports `detailReason`.
Thin sheets never request a tile.

With `sheet-profile` and `sheet-band`, Looks uses the
[sampled interval](../sample/README.md#suspended-ice-and-optical-depth)
when its two faces fit Ray's precision. The band carries
`(profile F0 F1 F2 F3)` with shares of vertical optical depth in equal
radial bins, bottom first. The record gives these as `fractions` and
reports the actual midpoint and width in `radiusRatio` and
`thicknessRatio`. The depth, masks, tile pitch and drift stay unchanged.
The profile works with or without a detail map. Without a usable
profile Looks keeps the uniform slab when it fits.

Set `level-ice-taper` to a fraction from 0 to 0.75 to vary both faces
of a four-bin profile with the fine tile. At a raw tile value `d` from
zero to one, Ray moves each bin boundary a fraction
`taper × weight × (1 − d)` of the way toward the optical centroid.
The weight fades with the same pole and footprint limits as the tile.
Each bin keeps its share of the local vertical optical depth. This
illustrative geometry uses one wind. A second wind, ascent slip or
deformation makes the request unsupported.

With `sheet-taper`, Looks adds `(taper K)` only after it has written
both `profile` and `detail`. The record gives the applied value in
`render.<id>.sheet.taper`, including an explicit zero. An absent
control leaves that field out. If the reader lacks support, a face
loses precision or the tile write fails, the sheet keeps its usable
geometry and `taperReason` explains the omission.

With a usable profile and `sheet-shear`, a stated
When [drift comes from ascent](../sample/README.md#drift-from-ascent),
`render.<id>.sheet.ascentWind` records the spin, radii, number of
contributing profiles and signed speed. Ray still receives angular drift.

`level-upper-east-wind` adds `(upper-drift RATE)` in radians per second.
The lower two bins follow `drift` and the upper two follow `upper-drift`,
including an explicit zero. Read `upperDriftRadPerSec` and `upperPhaseRad`
on the sheet record. Both masks keep their original filenames. If the
profile or renderer support is missing, the whole sheet follows the
lower wind and `shearReason` explains why. Without the second input the
scene keeps its single drift. The provider can also derive the second
rate from [ascent](../sample/README.md#upper-drift-from-ascent).
The record retains its `momentum` evidence even when Ray can take
only the lower wind. Ray receives the same angular rates in either case.

When a caller supplies `level-ice-deformation`, Looks negotiates
`sheet-flow` on top of `sheet-shear`. The scene carries the mean drift
and two amplitude and rate pairs. Read `render.<id>.sheet.flowCoefficients`
for these five numbers in scene order, `flow` for the phase and offsets at
the requested epoch or `flowReason` for fallback to independent drift.

An independent `bodies.column-haze` observation can supply a uniform
`veil` even without a picture, wind or ice. Set `level-haze-fraction`
to the suspended mass fraction and `level-haze-extinction` in m²/kg.
Their product times the column mass in kg/m² gives vertical optical
depth. Positive depth also needs `level-haze-base` and `level-haze-top`
in metres above the pressure reference and `level-haze-red`,
`level-haze-green` and `level-haze-blue` for the single-scattering
albedo. Each channel ranges from zero to one. Read `render.<id>.veil`
to distinguish an explicit zero, incomplete inputs, unsupported
geometry and the applied layer. The inner edge must clear the outer
edge of any emitted sheet even at shader precision. Run `looks-haze`
for pressure, clear, vacuum, overlap and capability checks.

Run `ctest --test-dir build -R '^looks-sheet$'` to compare the orbital view
of 5775/p5 and the globe of 276/p1 against independent point queries.
At 276/p1, the supplied water fractions 0.001 and 0.002 leave only one
occupied height in the lesser trial. Raising them to 0.003 and 0.006
gives three occupied heights and a 948 m slab. With Pillow installed the
test also checks the probes against decoded pixels at the seam and poles.

### Preview a mapped focus

During clock motion a caller with a mapped globe or gas envelope can add
`--preview-sheet FOLDER` to the scoped preview. The caller confirms the
base picture is already loaded and supplies a private directory for the
new layer images. Omit `--plate` and `--maps`. Looks resolves the same
focus, physical radius, epoch and renderer forms as a full export.
Only the requested body with a valid `previewFocus` can return these fields.

- `previewSheet` matches `render.<id>.sheet`. For `actual: "sheet"`, use
  `picture` and the optional `detail.picture` relative to the preview folder.
  The `albedo` array gives the three scene channels in RGB order.
- `previewVeil` matches `render.<id>.veil` when haze was requested. Check it
  too, since a new sheet height can change whether the veil clears the ice.
- Only an omitted sheet with `status: "available"` and `depth: 0` confirms
  zero ice opacity. An unsupported supply or a failed image write retains
  its reason. A missing field supplies no update.

The provider evaluates supply at the exact requested second and uses
[verified patterns](../modules/weather/README.md#reuse-regional-patterns)
where possible. It compares decoded pixels before reusing a PNG. Between
343,707 and 343,708 seconds on 704/p2 the regional mask changes and the
fine tile stays fixed. Run `ctest --test-dir build -R '^looks-sheet-preview$'`
to compare both directions with independent full exports, including
fractional epochs, a pressure edit, explicit zero and refused updates.

## Pause the system at a shared epoch

Set `--epoch SECONDS` to evaluate orbits, rotation and illumination together.
For example, 18706.95 seconds is a quarter spin of p12 in kept system 190.

```sh
RAY=../ray/build/ray
build/bin/system - --with climate --with places < system/kept-190.jsonl |
    build/bin/looks --quick --epoch 18706.95 --ray-forms "$("$RAY" --forms)" \
        --scenes ../ray/scenes p12 | jq '{epochSeconds,epochBound,place,illumination}'
build/bin/sample p12 0 0 0 18706.95 0 star < system/kept-190.jsonl |
    jq '.targets[0]["bodies.offset"]'
```

Normalize the sampled offset to compare it with `illumination[0].toward`.
Both use p12's rotating frame. An explicit zero fixes the prime meridian
at noon in the generated snapshot. Omitting the option preserves the
authored lighting, including the usual morning and night compositions.

```mermaid
flowchart LR
    G[Orbital elements and spin] --> P[Kepler orbit and rotating axes]
    E[Paused simulation seconds] --> P
    P --> S[Point sample in requested axes]
    P --> N[Spatial position relative to parent]
    P --> L[Geographic light directions and fluxes]
    L --> V[Local scene or globe]
    E --> R[Ray epoch form when advertised]
```

The [shared motion functions](../system/places.h) advance mean anomaly from
the generated starting angle and rotate the reference meridian by the
sidereal spin. Signed epochs are limited to ±10¹² seconds. Motion needs a
period in days and spin in hours. Manually stated axis, place or orbital
directions are unsupported. A request with such overrides fails explicitly.
Trajectories omit orbital interactions, precession and light delay.

Both `--quick` and full results return `epochSeconds`. For a planet or moon,
`place.value` gives the vector in au relative to its orbital parent.
Each located light supplies its direction in the rotating frame. Available
stellar data add blackbody effective temperature in K, angular radius in
degrees and inverse-square irradiance in W/m² using the
[IAU nominal solar irradiance](https://www.iau.org/common/Uploaded%20files/IAUGA2015-Resolution-B3-recommended-nominal-conversion.pdf)
of 1361 W/m² at one au. The renderer still limits displayed brightness and
angular size. Climate and the vacuum thermal reference use annual means.

`epochBound` indicates that Ray advertised `epoch` in its forms. In that
case full scenes include `(epoch SECONDS)`, including the scene returned
by `--crossing 190 s16-1 --epoch 18706.95` with the same `--ray-forms`.
Without this capability the graph snapshot remains available and local
simulation clocks stay independent. Passage duration is independent of the
paused epoch.

### Follow a rotating globe

At an explicit epoch, a full view with ground off can identify the rotating
frame of its focused sphere. For example, inspect the reference layer of
the third planet in system 334.

```sh
RAY=../ray/build/ray
build/bin/system 334 --with climate --with places |
    build/bin/looks --scenes ../ray/scenes --ray-forms "$("$RAY" --forms)" \
        --epoch=-12345.125 --place orbit p3 |
    jq '.render.p3.focusFrame'
```

The frame identifies the sphere by `id` and the signed snapshot time by
`epochSeconds`. Its `center` and `radius` use Ray world units. Multiply a
length by `metresPerUnit` to recover physical metres. The three vectors in
`axes` are the body's local X, Y and Z expressed in the same world coordinates
as the rendered camera. They form a right-handed orthonormal basis. Y points
north and Z points to the equator at longitude zero. The adapter derives
them from the same rotation as globe lighting, using the rounded `axis`
and `turnDeg` sent to Ray.

To measure a camera offset, subtract `center` from its world position, take
the dot product with each basis vector and multiply by `metresPerUnit`.
Use only the dot products for directions. At a later snapshot of the same
body, expand those components in the new basis. Divide position offsets
by the new scale and add the new center. Check the focus identity, scale
and epoch against the rendered camera before transferring the pose.

The field is absent for authored lighting, ground views, unresolved
orientations and renderers without epoch, ground-off or focus support.

### Relate the globe to the system

Each explicit focus frame also offers a `reference` object. Its
`id` is `system` for a single star and `primary` for an accepted
stellar companion. Both names are scoped to the selected system and
generation revision. The binary model follows the moving primary. Its
origin supports relative translation and cannot anchor an inertial pose.
`originM` is the physical centre of the focus at the enclosing
`epochSeconds`, in metres from the system root. This includes each
parent orbit. For a moon the centre includes the planet's displacement
as well as the moon's parent-relative `place`.

The three columns of `reference.axes` map system directions into Ray
world directions, including the globe's framing rotation. The outer
`axes` still map directions fixed to the spinning body. To project a
physical system point into the current scene, use the following transform
with the columns arranged as a matrix.

~~~text
deltaM = systemPointM - reference.originM
worldPoint = center + (reference.axes * deltaM) / metresPerUnit
systemDirection = transpose(reference.axes) * worldDirection
~~~

Keep the displacement in metres until projection and use double precision
for the physical centre. Ray rounds each distant centre to a whole scene
unit. Recompute the transform for each epoch and framing, including when
switching between a globe and its moon family. A quick `previewFocus`
uses the globe projection. Earlier providers can omit `reference`. In
that case the body frame remains usable and the system transform is
unavailable. The provider leaves camera movement to the client.
The observer host decides whether to follow this frame. Producing the
record leaves the scene and the camera unchanged.

### Preview the primary sun

For a single star over local ground, both `--quick` and a full scene
include `illumination[0].previewSun` when the epoch is explicit and Ray
advertises `epoch` and `sun toward`. Both responses use the exact rounded
numbers from the scene's `sun` form. `towardWorld` follows the rotating
body axes. `color`, `intensity` and `ambient` are scene inputs and
`radiusDeg` is the displayed angular radius in degrees. The sibling
`toward`, `irradianceWm2` and `angularRadiusDeg` retain the physical
snapshot before display limits and rounding.

An absent preview leaves the snapshot available wherever it can be
resolved. Unsupported cases include multiple sources, missing optical
units, envelopes, globes and moon-family views. A host must check
support for live updates separately. Applying this preview changes
only the primary sun. Use a full snapshot to refresh the other bodies
and the rest of the scene at the selected epoch.

### Rotate the surface star field

When the sky adapter sees `far-lights epoch-axes` at an explicit surface
epoch, the same primary entry carries `previewSky`. Its three `axes`
columns rotate catalogue directions into the body's world frame. A quick
offer computes only these axes. The full offer writes the stars in that
orientation. Match both `body` and `catalogue` before using a preview.
For a scene loaded at time L and queried at T, sample the loaded catalogue
with the world direction transformed by **B(L) × transpose(B(T))**.
This remains absolute across reversals.

With `distant epoch-spheres`, both responses also include
`previewSky.spheres` in scene order. Each entry carries the loaded ID
and radius, the new center, pole, turn in degrees, incident light
direction and relative strength. If the scene supports orbit guides,
the same entry carries its track center and two spanning vectors.
The coordinates and rounding match a freshly loaded scene, including
legacy scaled terrain. Texture selections and ring strips stay loaded.
A changed sphere list, radius or track availability requires a reload.
Older capabilities retain their original preview scope.

## Resolve a rotating focus

With an explicit epoch and a renderer advertising `distant ... epoch-focus`,
the `bodies.ray.focus.preview` adapter offers `previewFocus` on quick
queries. This uses the same framing and rounding as the full globe's
`render[id].focusFrame`. No texture or scene file is needed. The centre
and radius are in render units. Multiply offsets by `metresPerUnit` to
get physical lengths. The three `axes` vectors describe the radial
frame's orientation using the pole and `turnDeg` of the rendered sphere.

Only consume this offer when the baseline frame matches the loaded
focus. A family view can use a different scale to fit moons. Playback
keeps the centre, radius and scale fixed. Each tick supplies the axis,
turn, `lightTowardWorld` and `lightStrength` together. A new globe
orientation can change the world axes of the local light. Pause resolves a new full scene, including surrounding objects.

## Compare two stars on a local surface

The [companion profile](../system/README.md#optional-wide-companions) can
supply a second star. For local, bare, airless terrain with a height map,
the `bodies.ray.directional` adapter binds the second source at the selected
epoch. Inspect the exact form requirements with `looks --schema --ray-forms`.
For a controlled comparison, remove just the directional form from the list
of advertised capabilities. The catalog, camera and epoch stay fixed.

```sh
build/bin/system 406 --with companions --with places --with climate > binary.jsonl
mkdir -p maps
forms=$("$RAY" --forms)
render_inputs() {
    build/bin/looks --scenes ../ray/scenes --plate build/bin/plate --maps maps \
        --ray-forms "$1" --epoch 0 --at 0,105,orbit p1.m1 < binary.jsonl
}
render_inputs "$forms" > both.json
render_inputs "$(printf '%s\n' "$forms" | sed '/^directional /d')" > primary.json
jq '{illumination,directionalLights,said}' both.json primary.json
```

`illumination` gives the physical inputs at the body center for both runs.
In full local scene responses for a pair, `directionalLights` gives the
expected scene inputs. Compare each slot with Ray's
`terrain.directionalLights` on the two-light run. Slot 0 is the primary.
Slot 1 is the companion. With only the primary bound, Ray instead reports
`terrain.primaryTowardWorld` and `terrain.primaryEnabled`.

Both colors use the existing 612, 549 and 465 nm blackbody approximation
and scene reference tint. After adjusting the primary for visibility,
the adapter uses the same gain for the companion. This preserves the ratio
of visible strengths. For this example the intensities are 0.072 and
about 0.00159 in scene units. The companion contributes direct light and
local hard shadows. Climate and thermal heating still use only the primary.
Space views, missing capabilities and unsupported surfaces keep the
primary and report the reason in `said`.

When Ray advertises `directional ... epoch-lights`, the adapter can
also supply `previewLights`. Both the quick catalogue and the full offer
use the same calibration. A quick offer is only a candidate. The session
checks the loaded scene's `directionalLights`, both source IDs and the
shadow policy before starting the preview. It accepts a new instant
only when Ray confirms both slots on a completed frame. The graph's
`illumination` entries retain their physical units.

## One star at every hour

Ray reads the color, the strength and the `ambient` of a sun as the light on the ground where the scene starts, at the height that the sun has there, and works out from that what is above the air and elsewhere. The numbers of `continents.scene` hold for a sun 31 degrees high. With the same numbers and a sun 8 degrees high the clouds were lavender from orbit. So [air.h](air.h) carries them to the height of the hour, with the numbers of Ray's own air.

That is exact for the sun. The sky has one number and no color, so below a low sun it would come out much too blue, or a forest much too dark. The hour therefore stays away from those at which the sun stands between 1 and 15 degrees high at the start: it moves to the nearest other one, and the words say how high the sun is then. The night keeps its hour. A Ray whose `--forms` name `toward` for `sun` takes the way to the sun along the axes of its planet, and counts the numbers for a sun 30 degrees high wherever the scene starts. It needs neither, and gets the hour that was meant.

## Best-effort rendering

Keep the full specification on the graph entity. For each requested distant texture, the adapter reports the request and the representation it supplied under the same entity ID. The emitted scene contains only supported forms. A client can log failures by reading entries with a `reason` and can retry from the unchanged graph when a provider becomes available.

For example, if the desert map generator cannot start, `looks` still emits the sphere with its position, radius, orientation, light and applicable guides.

```json
{
  "render": {
    "desert": {
      "requested": "map",
      "width": 2048,
      "actual": "sphere",
      "reason": "generator unavailable"
    }
  },
  "said": ["desert shown as a plain sphere (generator unavailable)."]
}
```

This is an excerpt. The session reports new messages through its existing `said` channel. A generated map has `actual` set to `map` and no reason. A ring has its own ID and requests a `ring strip`. Ray requires a strip to render a ring, so an unavailable strip yields `omitted` and leaves the parent visible. If several rings qualify, only the broadest fits the current form. An object too small for a texture never requests one. The `--quick` place listing performs no texture work.

The adapter uses Qt Gui to decode generated and cached PNGs and verify their dimensions before giving them to Ray. A Core-only build can still produce the scene. When asked for maps it reports the missing decoder and uses plain spheres.

![Same desert globe and camera with the map provider unavailable and with its texture restored.](figures/best-effort.png)

A missing class still permits a globe when placement, light and radius are known. Missing placement or radius prevents a credible projection and the requested view is refused. Diagnostics describe the adapter's output. They cannot detect a later GPU or scene-loading failure.

## Surface illumination

The JSON response includes `illumination` for the scene's orbital positions
and chosen hour. Each entry has a star `id` and a unit vector `toward` from
the body to that star in the body's geographic axes. A point at latitude φ
and east longitude λ has normal (cos φ sin λ, sin φ, cos φ cos λ).
A negative dot product puts that point on the night side for this star.
A second star can still light it. An empty array means no direction was
available. This is a snapshot and excludes terrain, eclipse and cloud shadows.
The directions describe geometry only. The landscape scene still uses
one sun and does not combine the irradiance of multiple stars.

## Anchored places

The launcher points `SPLATIVERSE_RESOURCES` at its trusted resource root.
For each terrain, `looks` reads `placements/<star seed>/<Ray terrain>.jsonl`
if present. These are geographic [scene nodes](../sample/README.md).
The parent must match this body. A terrain-specific file prevents a floor
surveyed for one set of mountains from appearing under another.

`--quick` offers the matching names. With `--place NAME`, the adapter
projects that scene's latitude, longitude and height onto the rendered
body's reference sphere and resolves its asset in `assemblies/catalog.json`.
The include receives `anchor-x`, `anchor-y` and `anchor-z` in metres.
The camera's `eye` and `target` use offsets in the same east, up and south
axes as the local geometry. The planet supplies gravity and daylight.
Other visits omit the assembly so Ray can still move its drawing origin.

This first adapter supports a single active assembly within 50 km of the
scene origin. Its axes stay parallel to that frame. Survey the floor near
the origin because curvature and slope can put ground through a distant
flat floor. The graph sampler uses the generated body's radius. The
rendered substitute uses Ray's radius and relief, so their world XYZ
positions can differ.

## A route to a catalogue neighbor

`looks --crossing 190 s16-1` resolves a star from the same deterministic
neighborhood used by the signposts. Unknown IDs fail. The revision 1
response includes the catalogue, host, system seed, origin, units per
parsec, distance, start and end poses, scene text and the contents of
`passage.lights`. Store both files together. A pose supplies Cartesian
position, forward, up and focal length in millimetres. Subtract the
origin before converting back to parsecs. The rendering origin avoids
the singularity of Ray's moving radial frame.

For this visual approximation the nearest sources along the segment
(up to 96 including the destination) have parallax. Enlarged lit discs
stand in for stars. The remaining directions are fixed with a common
night gain for visibility. Neither apparent radius nor scene intensity
is a physical measurement. Travel ends at 98.8% of the distance to keep
the observer outside the destination marker. A local view of a body in
that system uses its own frame.
