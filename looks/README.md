# What a body looks like in Ray

`looks` reads the bodies as `system` prints them and says what Ray needs to show some of them. It is the only place that knows both sides. Ray gets a sun with a color, a strength and a size, and never a word about stars or orbits.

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
- **`places`** are the names of the viewpoints. `home` is where the scene starts.
- **`ground`** stays the same as long as only light, air or snow changed, so the camera can stay where it is.
- **`said`** holds plain sentences about what the picture does not show, and **`refused`** says why there is none.
- **`--quick`** leaves out scene, files and sentences. More keys may come, and a reader skips those that it does not know.

`--scenes` names the folder `scenes` of Ray, since the scene is made from its `planet/continents.scene`.

**Snow:** the climate of the body is worked out again from the values that were read, and gives the share of the year under snow by latitude and height as a table of plain numbers, `body.snow`. This happens only with a Ray whose own `continents.scene` names such a table. The sea stays open, and the forest gives way only where snow lies all year.

- **Color and strength** follow from the temperature of the star after Planck, at three wavelengths, and from the light that reaches the body. A cool star sends much of its light as infrared, so less of it can be seen.
- **Size** follows from the radius of the star and the distance.
- At the Earth's values the sun is the one of `planet/continents.scene`, which is low and a little warm.
- Light below .02 and above 4 times that of the Earth is drawn at these limits, and the disc at most 5 degrees in radius. They are chosen by eye.

Ray's own planet stands in for every body with ground, with its own size, coasts, plants and air. A body without ground gets no scene.
