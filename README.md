# Bodies

Bodies generates stars, planets, moons, rings, and debris belts for [Splativerse](https://github.com/splativerse/splativerse). You can inspect a system in the terminal, sample conditions at a site, or turn a planet into a scene for Ray. Each module is optional. A local [Latentverse](https://github.com/splativerse/latentverse) scene can run on its own.

- Use [atlas](atlas/README.md) to add selected kinds, references, periodic addresses or formation history to the local graph. It validates named instances. A planet can belong to a system and orbit a separate barycenter.
- Use [system](system/README.md) to generate a physical system from a seed or load one from a file. This configuration starts at a star. The [optional Life profile](system/README.md#search-for-a-scenario-biosphere) supports bounded searches for occupied worlds. The [sampler](sample/README.md) extends the system with local scene placements and point queries.
- Use the [module guide](modules/README.md) to see which providers answer a query and which adapters can send the results to Ray.
- Use [debris-ray](modules/debris/README.md#directional-geometric-optical-depth) to measure a line of sight through a stellar belt without rendering it.
- Use [looks](looks/README.md) to translate a generated body into the scene language of the current Ray landscape renderer.

Download observational catalogs separately. Each catalog has its own license.

## Run the examples

```sh
cmake -B build && cmake --build build && ctest --test-dir build
./build/bin/system 14 --table         # a star, its planets and moons
./build/bin/climate tilt=60           # Earth with a 60° axial tilt
./build/bin/system - < system/kept-190.jsonl | ./build/bin/plate p4 > p4.png
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/looks p12 --scenes ../ray/scenes
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/regions p12
```

## Which latitudes can supply ice?

Query planet `p2` in system 704 at 36,000 seconds. The sampler can inspect all
19 climate latitudes from the body centre. This example uses `jq` to show
two rows and runs without Ray or Life.

```sh
build/bin/system 704 --with climate |
  build/bin/sample --with=regional-ice p2 0 0 0 36000 0 p2 |
  jq '.targets[0]["bodies.column-regional-ice"] |
      {status, step, value, north: .zones[17], equator: .zones[9]}'
```

At step 9 (the tenth of 24), `value` counts 12 supported latitudes.
At 80° N the model estimates 0.331 kg/m² of retained ice. The equatorial
parcel exceeds the model's water limit, so its row gives a reason and
leaves the mass unknown. Follow the [weather example](modules/weather/README.md)
to see how a stated wind and extinction coefficient turn these estimates
into optical depth.

## Repository guide

| Folder | What it is |
| --- | --- |
| [atlas](atlas/README.md) | Selectable relationships, periodic space and age queries on named frames |
| [system](system/README.md) | Generate a star system from a seed or read one from a file |
| [climate](climate/README.md) | Estimate surface temperature, ice, and snow |
| [neighborhood](neighborhood/README.md) | Generate nearby stars for the night sky |
| [plate](plate/README.md) | Render a thumbnail of a body |
| [modules](modules/README.md) | Physical models, sample providers and rendering adapters |
| [looks](looks/README.md) | Adapter from a physical system to a Ray landscape scene |
| [regions](regions/README.md) | Standpoint profiles for every generated kind, with optional climate and relief maps |
| [sample](sample/README.md) | Named scenes, point and footprint observations, and regional climate queries |

## What it needs

Use CMake 3.16 or later and a C++20 compiler. Some tests also require Python 3. Install Qt 6 Core to build `looks`, `regions`, `sample`, and `debris-ray`. CMake skips these targets if Qt is unavailable.
Qt 6 Gui enables PNG output for atmospheric masks in Looks.

Place [Latentverse](https://github.com/splativerse/latentverse) next to this checkout or pass `-DLATENTVERSE=FOLDER`. Otherwise CMake fetches the revision pinned in [CMakeLists.txt](CMakeLists.txt).

For the [optional biosphere](system/README.md#search-for-a-scenario-biosphere),
configure with `-DLIFE=../life` and select `system --with biosphere`.
For [local communities](sample/README.md#seasonal-communities-on-land),
also select `sample --with=biosphere`. A neighbouring Life checkout alone
leaves the ordinary build unchanged.

## License

MIT, see [LICENSE](LICENSE).
