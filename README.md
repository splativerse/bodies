# bodies

Domain modules for [Splativerse](https://github.com/splativerse/splativerse): stars, planets, moons and rings, from dust to galaxies.

- One seed gives one star system. Each value is drawn from odds or follows from other values, and names the source of its rule.
- It reads the graph of [latentverse](https://github.com/splativerse/latentverse) and adds to it under its own name.
- Catalogs of real stars and planets are fetched by whoever uses them, with the license of their makers. They are not part of this repository.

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
| [looks](looks/README.md) | What the engine gets to know of a body. Only this folder knows both sides |
| [regions](regions/README.md) | Climates, coasts and snow of a body as lines, for whoever draws a globe or a map |
| [sample](sample/README.md) | Prototype for named scenes on bodies and local observations at one instant |

## What it needs

CMake 3.16, a compiler for C++20, and Python 3 for some of the tests. `looks`, `regions` and `sample` also need Qt 6 (Core), and are left out without it. [latentverse](https://github.com/splativerse/latentverse) is taken from the folder beside this one, or from `-DLATENTVERSE=FOLDER`. Without either, CMake fetches the version that [CMakeLists.txt](CMakeLists.txt) names.

## License

MIT, see [LICENSE](LICENSE).
