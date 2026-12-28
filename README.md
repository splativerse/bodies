# bodies

Bodies provides optional modules for [Splativerse](https://github.com/splativerse/splativerse). A local [Latentverse](https://github.com/splativerse/latentverse) scene can run without any of them.

- Use [atlas](atlas/README.md) to add selected kinds, references, periodic addresses or formation history to the local graph. It validates named instances. A planet can belong to a system and orbit a separate barycenter.
- Use [system](system/README.md) to generate a physical system from a seed or load one from a file. This configuration starts at a star. The [optional Life profile](system/README.md#search-for-a-scenario-biosphere) supports bounded searches for occupied worlds. The [sampler](sample/README.md) extends the system with local scene placements and point queries.
- Use [debris-ray](modules/debris/README.md#directional-geometric-optical-depth) to measure a line of sight through a stellar belt without rendering it.
- Use [looks](looks/README.md) to translate a generated body into the scene language of the current Ray landscape renderer.

Real catalogs remain separate downloads under their own licenses.

```sh
cmake -B build && cmake --build build && ctest --test-dir build
./build/bin/system 14 --table         # a star, its planets and moons
./build/bin/climate tilt=60           # an Earth that lies on its side
./build/bin/system - < system/kept-190.jsonl | ./build/bin/plate p4 > p4.png
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/looks p12 --scenes ../ray/scenes
./build/bin/system - --with climate < system/kept-190.jsonl | ./build/bin/regions p12
```

| Folder | What it is |
| --- | --- |
| [atlas](atlas/README.md) | Selectable relationships, periodic space and age queries on named frames |
| [system](system/README.md) | Star systems from a seed or a file, as a module of latentverse |
| [climate](climate/README.md) | Warmth, ice and snow of a body from their causes |
| [neighborhood](neighborhood/README.md) | Made-up stars around a star, for its sky |
| [plate](plate/README.md) | A small picture of any body |
| [modules](modules/README.md) | Optional rendering adapters, beginning with local surface gravity |
| [looks](looks/README.md) | Adapter from a physical system to a Ray landscape scene |
| [regions](regions/README.md) | Standpoint profiles for every generated kind, with optional climate and relief maps |
| [sample](sample/README.md) | Prototype for named scenes on bodies and local observations at one instant |

## What it needs

CMake 3.16, a compiler for C++20, and Python 3 for some of the tests. `looks`, `regions`, `sample` and `debris-ray` also need Qt 6 (Core), and are left out without it. [latentverse](https://github.com/splativerse/latentverse) is taken from the folder beside this one, or from `-DLATENTVERSE=FOLDER`. Without either, CMake fetches the version that [CMakeLists.txt](CMakeLists.txt) names.

## License

MIT, see [LICENSE](LICENSE).
