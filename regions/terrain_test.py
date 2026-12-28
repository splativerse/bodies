"""Check the optional dry relief contract across point, grid, portrait and standpoint."""
import json
import math
import struct
import subprocess
import sys
import zlib

regions, plate = sys.argv[1:]
star = {"kind": "star", "id": "star", "seed": 9007199254740993, "age": {"value": 4.5, "unit": "Gyr"}}
body = {"kind": "planet", "id": "p2", "parent": "star", "class": {"value": "rock"}, "air": {"value": "lost"},
        "ice": {"value": .01}, "sea": {"value": 0}, "radius": {"value": 1, "unit": "earth"},
        "balance": {"value": 230, "unit": "K"}, "gravity": {"value": 10, "unit": "m/s2"}}


def lines(*entries):
    return "\n".join(map(json.dumps, entries)).encode()


def run(*args, data=lines(star, body), name="p2", fails=False):
    p = subprocess.run([regions, name, *map(str, args)], input=data, capture_output=True)
    if fails:
        assert p.returncode and p.stderr and not p.stdout
        return
    assert p.returncode == 0, p.stderr
    return p.stdout if args and args[0] == "--terrain-map" else json.loads(p.stdout)


def sample(lat=3.25, lon=-100.75, **options):
    return run("--terrain-at", lat, lon, **options)


site = sample()
meta = site["terrain"]
assert meta["seed"] == str(star["seed"]) and meta["unit"] == "m"
assert math.isclose(meta["limitM"], 150e6 / (3300 * 10))
automatic = run()
assert automatic["terrain"] == meta and automatic == run("--terrain")
assert "there is no air" in " ".join(automatic["says"])
assert [c["letters"] for c in automatic["classes"]] == ["land"]
relief = automatic["relief"]
assert relief["layer"] == "relief" and relief["terrain"] == meta and relief["unit"] == "m"
assert "there is no air" in " ".join(relief["says"])
bands = relief["classes"]
assert len(bands) == len({b["color"] for b in bands}) == 5
assert all("warmth" not in b and b["words"].endswith(" m") for b in bands)
assert all(a["maxM"] == b["minM"] for a, b in zip(bands, bands[1:]))
for detail in ("coarse", "fine"):
    assert relief["outlines"][detail] and not relief["coasts"][detail] and not relief["snow"][detail]
    ids = {b["letters"] for b in bands}
    assert set(relief["poles"][detail].values()) <= ids
    assert all({edge["left"], edge["right"]} <= ids for edge in relief["outlines"][detail])
unknown = run(data=lines(star, dict(body, air={"value": "can stay"})))
assert "no positive air pressure" in " ".join(unknown["says"])
sample(data=lines(star, dict(body, ground={"value": None})), fails=True)
fallback = run(data=lines(star, {k: v for k, v in body.items() if k != "gravity"}))
assert "terrain" not in fallback and "gravity" in " ".join(fallback["says"])
assert sample(data=lines(body, star)) == site
assert sample(45, -180)["heightM"] == sample(45, 180)["heightM"]
for pole in [-90, 90]:
    assert sample(pole, 131)["heightM"] == sample(pole, -13)["heightM"]

# The host seed and attachment both participate in the identity. Display
# changes do not alter it. Doubling the load halves unconstrained relief.
for changed in [sample(data=lines(dict(star, seed=star["seed"] - 1), body)),
                sample(data=lines(star, dict(body, id="other")), name="other")]:
    assert changed["terrain"]["id"] != meta["id"] and changed["heightM"] != site["heightM"]
assert sample(data=lines(star, dict(body, albedo={"value": .7}))) == site
heavy = sample(data=lines(star, dict(body, gravity={"value": 20, "unit": "m/s2"})))
assert heavy["terrain"]["id"] != meta["id"] and heavy["heightM"] == site["heightM"] / 2
moon = dict(body, id="m", kind="moon", parent="p2", ice={"value": .1}, balance={"value": 110, "unit": "K"},
            radius={"value": .01, "unit": "earth"})
cold = sample(name="m", data=lines(moon, star, body))
assert cold["terrain"]["material"] == "ice" and math.isclose(cold["terrain"]["limitM"], .02 * 63710)

header, raw = run("--terrain-map").split(b"\ndata\n", 1)
assert header.splitlines() == [b"ray-map 1", b"size 720 360", b"from -180 -90", b"step 0.5",
                               b"fields height", b"note terrain " + meta["id"].encode()]
grid = struct.unpack("<259200f", raw)
assert automatic["heightRangeM"] == [min(grid), max(grid)] == [bands[0]["minM"], bands[-1]["maxM"]]
# Sum spherical cell areas from the independent binary grid, before outline simplification.
area = [0.] * len(bands)
for j in range(360):
    weight = (math.cos(math.radians(j / 2)) - math.cos(math.radians((j + 1) / 2))) / 1440
    for elevation in grid[j*720:(j+1)*720]:
        i = 0
        while i + 1 < len(bands) and elevation >= bands[i]["maxM"]:
            i += 1
        area[i] += weight
assert all(abs(value - band["share"]) <= .000005 for value, band in zip(area, bands))
assert -meta["limitM"] <= min(grid) < 0 < max(grid) <= meta["limitM"]
for i, j in [(0, 0), (719, 359), (158, 186), (719, 143), (0, 143)]:
    assert grid[720 * j + i] == sample(j / 2 - 89.75, i / 2 - 179.75)["heightM"]

# Compare relative relief only. Every ninth cell coincides with the center
# of a texel in this north-up portrait. The map runs south to north.
png = subprocess.check_output([plate, "--surface-map", "p2", "80"], input=lines(star, body))
at = png.index(b"IDAT")
image = zlib.decompress(png[at+4:at+4+int.from_bytes(png[at-4:at], "big")])
pairs = sorted((grid[720 * (355 - 9*y) + 9*x + 4], image[321*y + 4*x + 4]) for y in range(40) for x in range(80))
values = [alpha for _, alpha in pairs]
assert min(values) == 0 and max(values) == 255 and values == sorted(values)

for key in ("radius", "gravity", "sea", "balance", "air", "class", "ice"):
    run("--terrain-map", data=lines(star, {k: v for k, v in body.items() if k != key}), fails=True)
for patch in [{"class": {"value": "giant"}}, {"sea": {"value": .01}}, {"gravity": {"value": 10, "unit": "g"}}]:
    run("--terrain-map", data=lines(star, {**body, **patch}), fails=True)
run("--terrain-map", data=lines(body), fails=True)
run("--terrain", "--heights", "other", fails=True)
sample("nan", 0, fails=True)
sample(91, 0, fails=True)
