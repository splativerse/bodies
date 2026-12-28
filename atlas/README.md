# The atlas

The atlas adds optional vocabulary to the local scene graph. It accepts named instances and validates their relationships. It links Latentverse alone. The physical [system generator](../system/README.md) and [sampler](../sample/README.md) remain separate programs with their existing star root and saved addresses.

From the Bodies checkout, try the following.

```sh
cmake -B build && cmake --build build --target atlas
build/bin/atlas --schema
build/bin/atlas --with planets --schema
build/bin/atlas --path studio < atlas/example.jsonl
build/bin/atlas --inspect home.orbits < atlas/example.jsonl
```

Use one or more `--with NAME` options before the query to choose extensions. The atlas defaults to all seven. The local Latentverse command loads none. Inspect the registry with `--schema` to see which relationships are available in a combination. The [declarations](main.cpp) are the source of truth. Numeric kind bits are local to a composition.

- `galaxies`, `systems`, `stars`, `planets` and `debris` supply named frames. A galaxy can sit directly in the world. A planet can belong to a system without a star. The [example](example.jsonl) deliberately takes a long path to the studio and a short one to a wandering planet.
- `parent` gives the placement hierarchy. `orbits` names a separate centre. In the example two stars and a planet orbit the same barycenter. Queries check the target's kind and existence. Physical compatibility, generation, membership of overlapping populations and orbital motion are outside this structural example.
- `space` supplies periodic address arithmetic. `history` supplies a clock and formation properties. Each works independently of the astronomical kinds.

## Position

[Space](space.h) is a flat three-torus with a period of 2^90 metres per axis, about 131 billion light-years. The example uses a repeat distance larger than [NASA's estimate for the observable diameter](https://www.nasa.gov/science-research/astrophysics/how-big-is-space-we-asked-a-nasa-expert-episode-61/). Both the period and topology are simulation choices.

Each axis is a signed integer cell index and a local offset in metres, written as `CELL:METRES`. Bare offsets imply cell zero. One cell spans 2^30 metres. Keep the offset within one cell on input. Output normalizes it around the nearest cell centre. Integer cell indices stay in text to preserve bits in JSON readers.

```sh
build/bin/atlas --move 576460752303423488:-0.25 0 0 0.5 0 0
build/bin/atlas --delta 576460752303423488:-0.25 0 0 -576460752303423488:0.25 0 0
```

The first command crosses a seam. The second gives the shortest signed displacement along each axis, here half a metre on X. A half-period tie goes in the negative direction. An axis-aligned trip one period long returns to its start. An arbitrary straight heading need not close exactly. The commands operate on addresses only. They do not relocate a live camera or assign galaxy positions.

## Time

[History](history.h) uses billions of years since the chosen time origin. The default epoch of 13.8 Gyr is a rounded example inspired by [Webb observations](https://science.nasa.gov/missions/webb/nasa-webb-pushes-boundaries-of-observable-universe-closer-to-big-bang/). Motion never advances it. Supply a lookback for the source being inspected. The clock returns its emission time as epoch minus lookback. An object's age starts at `began`. Its phase changes from forming to formed after `duration`. An optional `ended` closes the interval.

```sh
build/bin/atlas --inspect spiral.age < atlas/example.jsonl
(echo '{"id":"world","lookback":13.52}' && cat atlas/example.jsonl) | build/bin/atlas --inspect spiral.age
```

The fictional galaxy is 13.6 Gyr old in the first query. The second sees it only 0.08 Gyr into a two-billion-year formation process. Missing dates stay unknown. A time before formation or after the end yields a reason. These coarse queries use the graph's six significant digits. They do not integrate cosmological expansion, derive lookback from distance or change the appearance or visibility of authored scenes.

## Browse a reference frame

```sh
build/bin/atlas --near any 0 0 0 < atlas/example.jsonl
build/bin/atlas --browse spiral < atlas/example.jsonl
build/bin/atlas --inspect spiral.morphology < atlas/example.jsonl
```

The galaxies module registers morphology and optional regions with a component role. Space supplies a viewing width (`span`) and local offsets in metres (`dx`, `dy`, `dz`, or the existing scene coordinates). These are illustrative placements in the example. A frame can contain a moon, so its width can exceed the body's diameter. The atlas evaluates properties through the selected graph modules, including age and phase when history is present.

A browse result gives the placement path, the corresponding widths in the same order, the focus and up to 128 children and 128 siblings with full counts. Offsets use each item's parent frame. A missing offset means the placement is unknown. Nearest accepts a kind or `any` and three universal axes in the same format as `--delta`. It scans this finite graph, skips incomplete placements and minimizes distance to the spherical viewing extent, then width and identifier. A placed item without a width is a point. This is a reference implementation for small authored worlds.

Try `build/bin/atlas --browse binary < atlas/example.jsonl`. The two
stars orbit `centre`, so the snapshot supplies that measured node as
`reference`. Each placed child retains its parent-frame `offset` and
adds `relative`, the shortest displacement from the reference in metres.
Moving the reference changes these displacements without moving the
children. This uses the declared orbital centre. Stellar masses and
evolution of the orbit remain outside this example.

A single star with no declared orbit supplies its own measured position.
When the stars disagree or the common centre lacks a local placement,
the snapshot omits `reference` and `relative`. Use the system frame then.
A standalone scene follows the local graph convention. Omitting all three
coordinates inherits the parent origin. A partial translation cannot
supply a placement. A standalone asset still needs an authored width or
measured children for a view with a scale.

## Sampling a galaxy

Browse `spiral` and `veil` in the example. The galaxies provider sends
one bounded 3D sample to both Navigator views. The graph still owns the
core and arm identities. Choosing an arm in the sample selects that region.
A smooth background point has no address.

```mermaid
flowchart LR
    G[Galaxy and component offsets] --> S[Sample local density]
    K[Seed, model version and index] --> S
    S --> B[Browse result]
    B --> D[System projection]
    B --> P[Spatial projection]
    D --> R[Pick an existing region]
    P --> R
```

The optional `density` field identifies the model, unit and focus frame.
Each row of `points` contains x, y and z in metres followed by an index
into `components`. An empty component name means unassigned. The sample
contains 2,048 points within half the frame width. `sampleMedianRadius`
is the upper middle radial distance of those points. It measures the
concentration of this sample. It carries no luminosity or stellar count.

[The sampler](galaxy.h) draws each point independently from the reality
seed, galaxy ID, model revision and index. An increased budget can keep
the existing prefix. `galaxy/v1` uses the following illustrative models.

- **Barred spiral** combines a central bulge, a bar, an exponential disc
  and logarithmic arms with a 20-degree pitch. Each measured arm anchors
  its angular phase and height. The bar follows the first arm by ID.
  Missing arm directions or an unknown width suppress the sample.
- **Diffuse** draws an oblate Gaussian clipped to the same bounding
  sphere. Unrecognized morphologies keep the ordinary child diagram.

[Galaxia](https://arxiv.org/pdf/1101.3561) describes sampling component
densities to generate a stellar survey. [SKIRT's spiral example](https://skirt.ugent.be/root/_tutorial_grids_tree_voro.html)
models arm structure on a disc and treats dust separately.
[Gaia Sky](https://gaia.ari.uni-heidelberg.de/gaiasky/docs/3.7.3/Procedural-galaxies.html)
illustrates independent particle populations. The proportions, widths and
pitch here are design choices for browsing. To render this in Ray we
still need persistent stellar populations, spectra and dust, and a way to
preserve flux when distant sources are combined.
