"""looks as a program: what it prints for some bodies, for all of them, and for what is wrong."""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

LOOKS, SCENES, KEPT, PLATE = sys.argv[1], sys.argv[2], Path(sys.argv[3]).read_text(), sys.argv[4]


def looks(*words, given=KEPT, code=0, resources=""):
    env = dict(os.environ, SPLATIVERSE_RESOURCES=resources)
    run = subprocess.run([LOOKS, *words], input=given, capture_output=True, text=True, timeout=60, env=env)
    assert run.returncode == code, (words, run.returncode, run.stderr)
    return [json.loads(line) for line in run.stdout.splitlines()] if not code else run.stderr


one, giant, none = looks("--scenes", SCENES, "p12", "p4", "p99")
assert one["id"] == "p12" and one["places"] == ["coast", "orbit", "home"] and "(viewpoint coast" in one["scene"]
assert "(snow \"body.snow\")" in one["scene"] and one["files"]["body.snow"].count("\n") == 22, one["files"]
assert any("stands in for p12" in said for said in one["said"])
assert giant == {"id": "p4", "refused": "p4 is a giant. This Ray draws only bodies with ground."} and "no p99" in none["refused"]

ids = [json.loads(line)["id"] for line in KEPT.splitlines() if '"id"' in line]
every = looks("--scenes", SCENES, "--quick")
assert [e["id"] for e in every] == ids and all("scene" not in e for e in every)
assert [e["id"] for e in every if "places" in e] == [i for i in ids if i not in ("star", "p4")]

# Whole coverage needs no anchor from the legacy table of coast sites.
for phase in ("frozen", "may be liquid"):
    rows = [json.loads(s) for s in KEPT.splitlines() if s.strip()]
    target = next(b for b in rows if b.get("id") == "p12")
    target["water"]["value"] = phase
    target["sea-phase"] = {"value": "solid" if phase == "frozen" else "liquid"}
    def ocean(fraction, *extra, fields="sea sea-full bare ice"):
        target["sea"]["value"] = fraction
        return looks("--scenes", SCENES, "--ray-forms", "planet " + fields, *extra,
                     "p12", given="\n".join(map(json.dumps, rows)) + "\n")[0]
    full = ocean(1, "--at", "12,-23")
    assert "(sea 1 water)" in full["scene"] and "(camera (at 0 3 0)" in full["scene"]
    assert ("(ice " in full["scene"]) == (phase == "frozen")
    assert full["ground"] == "continuous sea" and "coast" not in full["places"]
    assert "surface" in ocean(1, "--quick")["places"]
    assert "(sea 0.95 water)" in ocean(.999)["scene"]
    assert "(sea 0.95 water)" in ocean(1, fields="sea bare ice")["scene"]

# Register optional adapters from the engine's actual forms. A missing
# capability leaves the old scene intact. A giant never gets a local surface.
forms = "planet bare ice air\nsun toward\ndistant light\nfar-lights"
gravity = forms + "\nsurface-gravity"
without, = looks("--schema", "--ray-forms", forms)
with_surface, = looks("--schema", "--ray-forms", gravity)
assert with_surface["kinds"] == without["kinds"]
assert not any(m["name"] == "bodies.surface.gravity" for m in without["extensions"])
module, = [m for m in with_surface["extensions"] if m["name"] == "bodies.surface.gravity"]
assert {(r["kind"], r["name"], r["unit"]) for r in module["requires"]} == {
    ("planet", "gravity", "m/s2"), ("moon", "gravity", "m/s2"), ("ray", "surface-gravity", "")}
assert "duplicate form" in looks("--schema", "--ray-forms", "camera\ncamera", code=1)
def registered(forms, *ids, given=KEPT):
    return looks("--scenes", SCENES, "--ray-forms", forms, *ids, given=given)

# A surface preview is the exact single lamp written to a snapshot.
timed = forms.replace("planet bare", "planet ground bare").replace("distant light", "distant light track focus") + "\nepoch"
def preview(*args, capabilities=timed, data=KEPT, body="p12"):
    quick, = registered(capabilities, "--quick", *args, body, given=data)
    full, = registered(capabilities, *args, body, given=data)
    assert quick["illumination"] == full["illumination"] and "scene" not in quick
    first, = full["illumination"]
    return first.get("previewSun"), full["scene"]

for seconds in ("0", "18706.95"):
    lamp, text = preview("--epoch", seconds)
    line, = [s for s in text.splitlines() if s.startswith("(sun ")]
    assert set(lamp) == {"towardWorld", "color", "intensity", "ambient", "radiusDeg"}
    for key, value in lamp.items():
        field = {"towardWorld": "toward", "radiusDeg": "radius"}.get(key, key)
        encoded = re.search(r"\(" + field + r" ([^)]+)\)", line)[1]
        assert list(map(float, encoded.split())) == (value if isinstance(value, list) else [value])
    if seconds == "0":
        noon = lamp
    else:
        assert noon["towardWorld"] != lamp["towardWorld"]

# The axes must explain the entire star catalogue in a fresh snapshot.
sky_forms = timed.replace("far-lights", "far-lights epoch-axes")
assert "previewSky" not in registered(timed, "--epoch", "0", "p12")[0]["illumination"][0]
def sky_at(epoch):
    full, = registered(sky_forms, "--epoch", epoch, "p12")
    quick, = registered(sky_forms, "--epoch", epoch, "--quick", "p12")
    assert quick["illumination"] == full["illumination"] and "files" not in quick
    sky = full["illumination"][0]["previewSky"]
    assert sky["body"] == "p12" and sky["catalogue"]["host"] == 190 and "spheres" not in sky
    return sky["axes"], [line.split() for line in full["files"]["sky.lights"].splitlines()[1:]]

axes, initial = sky_at("0")
turned, stars = sky_at("18706.95")
assert len(stars) == len(initial) > 0
for a, b in zip(axes, turned):
    assert max(abs(i-j) for i,j in zip((-a[2], a[1], a[0]), b)) < 1e-6
for a, b in zip(initial, stars):
    assert a[3:] == b[3:]
    x,y,z = map(float,a[:3])
    assert max(abs(i-j) for i,j in zip((-z,y,x), map(float,b[:3]))) < 2e-6

# Each finite sphere and its guide must describe the same instant as
# a reloaded scene, including time reversal. No maps in the quick path.
moving = sky_forms.replace("track focus", "track focus epoch-spheres")

# A playback tick only needs the active renderer's bindings. Keep the
# entire system's places and physical light samples at the same epoch.
scoped = moving.replace("epoch-spheres", "epoch-spheres epoch-focus")
baseline = registered(scoped, "--quick", "--epoch", "18706.95")
assert sum("previewSky" in light for row in baseline for light in row.get("illumination", [])) > 1
for shown in ("p5", "-"):
    tick = registered(scoped, "--quick", "--epoch", "18706.95", "--preview-only", shown)
    assert len(tick) == len(baseline)
    for candidate, expected in zip(tick, baseline):
        if expected["id"] != shown:
            expected = {k:v for k,v in expected.items() if k not in ("previewLights", "previewFocus")}
            if "illumination" in expected:
                expected["illumination"] = [{k:v for k,v in light.items() if k not in ("previewSky", "previewSun")}
                                            for light in expected["illumination"]]
        assert candidate == expected, expected["id"]
for args in (("--quick",), ("--epoch", "0")):
    assert "--preview-only" in looks(*args, "--preview-only", "p5", code=1)

def bodies_at(seconds):
    full, = registered(moving, "--epoch", seconds, "p5")
    quick, = registered(moving, "--epoch", seconds, "--quick", "p5")
    assert quick["illumination"] == full["illumination"] and "files" not in quick
    spheres = full["illumination"][0]["previewSky"]["spheres"]
    lines = full["scene"].split('(distant "')[1:]
    assert len(spheres) == len(lines) > 0
    for sphere, line in zip(spheres, lines):
        assert line.startswith(sphere["id"] + '"')
        def read(name):
            return list(map(float, re.search(r"\(" + name + r" ([^)]+)\)", line)[1].split()))
        for field, name in (("center","at"), ("radius","r"), ("turnDeg","turn"), ("axis","axis"),
                            ("lightTowardWorld","toward"), ("lightStrength","strength")):
            v = sphere[field]
            assert read(name) == (v if isinstance(v, list) else [v])
        assert ("track" in sphere) == ("(track " in line)
        for name, v in sphere.get("track", {}).items():
            assert read(name) == v
    return next(o for o in spheres if o["id"] == "p5.m1")
start = bodies_at("0")
later = bodies_at("18706.95")
assert start == bodies_at("0") and start["radius"] == later["radius"]
assert all(start[k] != later[k] for k in ("center", "track", "axis", "turnDeg", "lightTowardWorld"))

assert preview()[0] is None
for mask in ("\nepoch", " toward"):
    assert preview("--epoch", "0", capabilities=timed.replace(mask, ""))[0] is None
assert preview("--epoch", "0", body="p4")[0] is None
assert preview("--epoch", "0", "--place", "globe")[0] is None
assert preview("--epoch", "0", "--place", "moons", body="p4")[0] is None
rows = [json.loads(row) for row in KEPT.splitlines() if row.strip()]
star = next(r for r in rows if r.get("id") == "star")
star["temperature"]["unit"] = "wrong"
assert preview("--epoch", "0", data="\n".join(map(json.dumps, rows)))[0] is None
star["temperature"]["unit"] = "K"
star["luminosity"]["value"] = 1e307
assert preview("--epoch", "0", data="\n".join(map(json.dumps, rows)))[0] is None

planet, satellite, giant = registered(gravity, "p12", "p4.m1", "p4")
old, old_giant = registered(forms, "p12", "p4")
assert "surface-gravity" not in old["scene"] and "surface-gravity" not in giant["scene"]
for view in (old, one, registered("", "p12")[0]):
    assert sum("default gravity" in note for note in view["said"]) == 1
for view in (planet, satellite, giant, old_giant):
    assert not any("default gravity" in note for note in view["said"])
rows = [json.loads(row) for row in KEPT.splitlines() if row.strip()]
for item in (planet, satellite):
    fact = next(row for row in rows if row.get("id") == item["id"])["gravity"]
    assert f"(surface-gravity {fact['value']})" in item["scene"]
assert planet["scene"].split("(surface-gravity")[0].rstrip() == old["scene"].rstrip()
entry = next(row for row in rows if row.get("id") == "p12")
# A liquid is described by coefficients. Changing the name or the water
# assessment must not substitute the standard material for an authored one.
liquid = gravity.replace("planet bare", "planet sea bare") + "\nmaterial liquid density tension ior"
schema, = looks("--schema", "--ray-forms", liquid)
assert any(m["name"] == "bodies.surface.liquid" for m in schema["extensions"])
def material(overrides, capabilities=liquid):
    sample = [dict(r, **overrides) if r.get("id") == "p12" else r for r in rows]
    return registered(capabilities, "p12", given="\n".join(map(json.dumps, sample)))[0]

active = material({})
assert "(sea 0.11 sea-medium)" in active["scene"]
assert active["scene"].index("(material sea-medium") < active["scene"].index("(planet ")
replacement = material({"sea-of": {"value": "other"}, "water": {"value": "frozen"},
                        "sea-density": {"value": 517, "unit": "kg/m3"},
                        "sea-index": {"value": 1.4}, "sea-tension": {"value": .03, "unit": "N/m"}})
assert "(bare " in replacement["scene"] and "(ice " not in replacement["scene"]
assert "(density 517) (tension 0.03) (ior 1.4)" in replacement["scene"]
assert "sea-medium" not in material({}, liquid.removesuffix(" ior"))["scene"]
for key, value in [("ground", "no"), ("sea", 0), ("sea-phase", "solid"), ("sea-phase", None),
                   ("sea-index", .9), ("sea-tension", 0), ("sea-density", 998)]:
    assert "sea-medium" not in material({key: {"value": value}})["scene"]
assert any("default water" in s for s in material({"sea-index": {"value": None}})["said"])
for invalid in ({"value": 3, "unit": "kg"}, {"value": None}, {"value": 0, "unit": "m/s2"}):
    entry["gravity"] = invalid
    fallback, = registered(gravity, "p12", given="\n".join(map(json.dumps, rows)))
    assert "surface-gravity" not in fallback["scene"] and any("gravity" in note for note in fallback["said"])
    assert "body.snow" not in fallback["files"] and "earth.snow" in fallback["scene"]

# A Ray that can draw more: another giant from space, stars, a night, and any place on a globe.
CAN = ("--scenes", SCENES, "--can", "sky,bare,air,toward")
giant, one = looks(*CAN, "p4", "p12")
assert giant["places"] == ["orbit"] and "(ground off)" not in giant["scene"] and giant["files"]["sky.lights"], giant["places"]
assert "night" in one["places"] and "(distant" in one["scene"] and "(far-lights \"sky.lights\")" in one["scene"] and "stand" not in one
assert looks(*CAN, "--place", "night", "p12")[0]["scene"] != one["scene"], "the night has another hour"
quick = {e["id"]: e.get("places") for e in looks(*CAN, "--quick")}
assert quick["p4"] == ["orbit"] and "night" in quick["p12"] and quick["star"] is None
ground, high = (looks(*CAN, "--at", at, "p12")[0]["stand"] for at in ("31.5,-14", "31.5,-14,orbit"))
assert (ground["latitude"], ground["longitude"]) == (31.5, -14) and "height" not in ground and high["height"] > 1e5, (ground, high)

# The list spans scenes. Each actual scene must contain the requested viewpoint.
spatial = gravity.replace("planet bare", "planet ground bare").replace("distant light", "distant light focus track")
solid, gas = registered(spatial, "--quick", "p12", "p4")
assert "globe" in solid["places"] and gas["places"] == ["orbit", "moons"], (solid, gas)
for body, place in (("p12", "globe"), ("p4", "moons"), ("p4", "orbit")):
    scene, = registered(spatial, "--place", place, body)
    text = scene["scene"]
    assert scene["places"] == [place] and "(ground off)" in text and text.count("(focus ") == 1
    assert "(viewpoint " + place + " " in text and "(surface-gravity " not in text
    if place == "moons":
        assert "(track (center " in text and ") (u " in text and ") (v " in text

# A frame without ground can omit terrain assets when the resource set allows it.
with tempfile.TemporaryDirectory() as folder:
    planet_dir = Path(folder) / "planet"
    planet_dir.mkdir()
    (planet_dir / "continents.scene").write_text((Path(SCENES) / "planet/continents.scene").read_text())
    def resource(body, place, capabilities=spatial):
        result, = looks("--scenes", folder, "--ray-forms", capabilities, "--place", place, body)
        return result["scene"]
    old_scene = resource("p4", "orbit")
    assert "/planet/plants.inc" in old_scene
    (planet_dir / "frame.inc").write_text("(physics off)\n")
    assert resource("p4", "orbit") == old_scene.replace("/plants.inc", "/frame.inc")
    assert "/planet/frame.inc" in resource("p4", "moons")
    assert "/planet/frame.inc" in resource("p12", "globe")
    lean = spatial + "\ninclude planet/bare.inc"
    original = resource("p8", "orbit")
    assert "/planet/plants.inc" in original and "(bare " in original
    assert resource("p8", "orbit", lean) == original  # older resource directory
    (planet_dir / "bare.inc").write_text('(include "frame.inc")\n')
    assert resource("p8", "orbit") == original  # older renderer
    assert resource("p8", "orbit", lean) == original.replace("/plants.inc", "/bare.inc")
    assert "/planet/plants.inc" in resource("p12", "coast", lean)
    assert "/planet/frame.inc" in resource("p4", "orbit", lean)
    assert "/planet/plants.inc" in resource("p4", "orbit", gravity)

    # The presence of an occurrence profile changes the stock preview policy.
    def profiled(properties, capabilities=lean, place="coast"):
        catalog = [json.loads(line) for line in KEPT.splitlines() if line.strip()]
        next(row for row in catalog if row.get("id") == "p12").update(properties)
        return looks("--scenes", folder, "--ray-forms", capabilities, "--place", place,
                     "p12", given="\n".join(map(json.dumps, catalog)))[0]

    original = profiled({})
    inhabited = profiled({"biosphere": {"value": "established"}})
    assert original["scene"] == inhabited["scene"] and "(bare " not in original["scene"]
    assert "legacy preview" in " ".join(inhabited["said"]) and "legacy preview" not in " ".join(original["said"])
    sterile = {"biosphere": {"value": "sterile"}}
    for properties in (sterile, {"biosphere-key": {"value": "42"}}, {"biosphere": {"value": None}},
                       {"biosphere": {"value": "unknown"}}, {"biosphere": {"value": True}}):
        result = profiled(properties)
        assert "(bare " in result["scene"] and "/planet/bare.inc" in result["scene"]
        assert result["ground"] == original["ground"] and result["files"] == original["files"]
        assert ("sterile" if properties == sterile else "unknown") in " ".join(result["said"])
    assert "exclude preview vegetation" in profiled(sterile, "planet sea")["refused"]
    assert "(ground off)" in profiled(sterile, "planet ground\ndistant light\nfar-lights", "globe")["scene"]
    stock = planet_dir / "continents.scene"
    stock.write_text(stock.read_text().replace(' (snow "earth.snow")', ''))
    assert "(bare " in profiled(sterile)["scene"]

def incomplete(field):
    return "\n".join(json.dumps(dict(row, **{field: {"value": None}}) if row.get("id") == "p12" else row) for row in rows)

# A missing class permits a sphere. A missing size prevents physical placement.
data = incomplete("radius")
assert "globe" not in registered(spatial, "--quick", "p12", given=data)[0].get("places", [])
assert "refused" in registered(spatial, "--place", "globe", "p12", given=data)[0]
data = incomplete("class")
assert "globe" in registered(spatial, "--quick", "p12", given=data)[0]["places"]
unknown, = registered(spatial, "--place", "globe", "p12", given=data)
assert unknown["render"]["p12"]["reason"] == "missing body class" and "(focus " in unknown["scene"]
assert "(ground off)" in unknown["scene"] and "inf km" not in str(unknown["said"])
legacy, = registered(forms, "p12", given=data)
assert "placeholder" in str(legacy["said"]) and legacy["render"]["p12"]["actual"] == "sphere"
wide_system = [json.loads(row) for row in KEPT.splitlines() if row.strip()]
for row in wide_system:
    if row.get("kind") == "moon" and row.get("parent") == "p4":
        row["orbit"]["value"] = 1
wide, = registered(spatial, "--place", "moons", "p4", given="\n".join(map(json.dumps, wide_system)))
assert "p4" not in wide.get("render", {})
no_moons = "\n".join(json.dumps(row) for row in rows if row.get("kind") != "moon")
assert "moons" not in registered(spatial, "--quick", "p4", given=no_moons)[0]["places"]
assert "refused" in registered(spatial, "--place", "moons", "p4", given=no_moons)[0]

assert "--scenes" in looks("p12", code=1)
assert "wings" in looks("--scenes", SCENES, "--can", "wings", "p12", code=1)
assert "--at" in looks("--scenes", SCENES, "--at", "95,3", "p12", code=1) and "--maps" in looks("--scenes", SCENES, "--plate", PLATE, "p12", code=1)
assert "Line 2" in looks("--scenes", SCENES, given='{"id":"a"}\n{"id":\n', code=1)
assert "Cannot read" in looks("--scenes", "/nowhere", "p12")[0]["refused"]

# One surveyed site can share its room with another. Only the chosen
# instance pins the scene frame. A plain visit keeps the planet movable.
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    assets = root / "assemblies"
    assets.mkdir()
    (assets / "room.inc").write_text("; test assembly\n")
    (assets / "catalog.json").write_text(json.dumps({
        "room": {"file": "room.inc", "eye": [-2, 1.8, 0], "target": [2, 1, 0], "focalLength": 20}
    }))
    sites = root / "placements" / "190"
    sites.mkdir(parents=True)
    place = dict(kind="scene", parent="p12", asset="room", latitude=30.42337962631,
                 longitude=-21.49019635010, height=628.41295)
    rows = [dict(place, id="room"), dict(place, id="upper", height=place["height"] + 4),
            dict(place, id="missing", asset="../other"), dict(place, id="far", latitude=-20)]
    (sites / "1-plates-sea0.11.jsonl").write_text("\n".join(map(json.dumps, rows)))
    quick, = looks(*CAN, "--quick", "p12", resources=folder)
    assert set(quick["places"]) & {"room", "upper", "missing", "far"} == {"room", "upper"}
    room, = looks(*CAN, "--place", "room", "p12", resources=folder)
    upper, = looks(*CAN, "--place", "upper", "p12", resources=folder)
    plain, = looks(*CAN, "--place", "coast", "p12", resources=folder)
    assert "anchor-x" not in plain["scene"] and "room.inc" not in plain["scene"]
    assert "upper" not in room["places"] and "room" not in upper["places"]
    assert room["ground"] == upper["ground"] == plain["ground"]
    assert "(let anchor-x -90.00000)" in room["scene"] and str(assets / "room.inc") in room["scene"]
    assert "(viewpoint room (at -92.00000 630.21" in room["scene"]
    assert "(viewpoint upper (at -92.00006 634.21" in upper["scene"]

# A renderer with planet height-map consumes dry elevation. Do not draw
# a map while listing places, while inspecting a globe, or for wet terrain.
relief = spatial.replace("planet ground", "planet height-map ground")
schema, = looks("--schema", "--ray-forms", relief)
adapter, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.height-map"]
assert {("ray", "planet", ""), ("star", "planet", ""), ("planet", "moon", ""),
        ("star", "age", "Gyr"), ("moon", "gravity", "m/s2"), ("planet", "radius", "earth")} <= {
    (r["kind"], r["name"], r["unit"]) for r in adapter["requires"]}
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    cache = ("--plate", PLATE, "--maps", folder)
    def visit(*args, capabilities=relief, given=KEPT):
        return registered(capabilities, *cache, "p8", *args, given=given)[0]

    quick = visit("--quick")
    assert "terrain" not in quick and "terrain" not in visit("--place", "globe")
    assert registered(relief, *cache, "p12") == registered(spatial, *cache, "p12")
    old = visit(capabilities=spatial)
    assert "height-map" not in old["scene"] and "terrain" not in old
    assert "terrain" not in registered(relief, "p8")[0]
    assert not list(root.iterdir())

    day = visit("--place", "surface")
    meta = day["terrain"]
    terrain = meta["id"]
    assert terrain.startswith("dry-v1-") and meta["material"] == "ice"
    assert abs(meta["renderScale"] * meta["limitM"] - 6000) < 1e-6
    path, = root.glob("height-*.map")
    stamp, data = path.stat().st_mtime_ns, path.read_bytes()
    assert data.startswith(b"ray-map 1\n") and terrain.encode() in data[:160]
    assert f'(height-map "{path}" "{terrain}" {meta["renderScale"]:.12f})' in day["scene"]
    assert day["places"] == [p for p in quick["places"] if p not in ("globe", "moons")]
    home = visit("--place", "home")
    for view in (day, visit("--place", "night"), home, visit("--at=40,55")):
        assert view["ground"] == view["stand"]["planet"] == "1-map-" + terrain
        assert "height" not in view["stand"] and "(viewpoint there " in view["scene"]
    assert home["stand"]["latitude"] == home["stand"]["longitude"] == 0
    orbit = visit("--place", "orbit")
    assert "(viewpoint orbit " in orbit["scene"] and "stand" not in orbit
    assert visit("--at=40,55,orbit")["stand"]["height"] == 5000000
    assert orbit["terrain"] == meta and path.stat().st_mtime_ns == stamp
    path.write_bytes(data[:100])
    assert visit()["terrain"] == meta and path.read_bytes() == data
    missing = [json.loads(line) for line in KEPT.splitlines()]
    next(b for b in missing if b.get("id") == "p8").pop("gravity")
    fallback = visit(given="\n".join(map(json.dumps, missing)))
    assert "terrain" not in fallback and "height-map" not in fallback["scene"]
    assert "gravity" in " ".join(fallback["said"])

# A failed map changes only the representation. Projection and graph identity survive.
maps_supported = spatial.replace("distant light", "distant picture rings light")
with tempfile.TemporaryDirectory() as folder:
    def globe(*flags, given=KEPT, capabilities=maps_supported):
        return registered(capabilities, "--place", "globe", "p12", *flags, given=given)[0]

    failed = globe("--plate", "/no/such/plate", "--maps", folder)
    if sys.argv[5:] == ["0"]:
        assert failed["render"]["p12"]["reason"] == "PNG decoder unavailable"
        sys.exit(0)
    failed_record = failed["render"]["p12"]
    assert {k: failed_record[k] for k in ("requested","width","actual","reason")} == {
        "requested": "map", "width": 2048, "actual": "sphere", "reason": "generator unavailable"}
    assert any("p12" in s and "sphere" in s for s in failed["said"])
    assert not any("uses a generated map" in s for s in failed["said"])
    plain = globe(capabilities=spatial)
    assert plain["render"]["p12"]["reason"] == "unsupported picture"
    detailed = globe("--plate", PLATE, "--maps", folder)
    assert detailed["render"]["p12"]["actual"] == "map" and "reason" not in detailed["render"]["p12"]
    def geometry(scene):
        return scene["scene"].split('(distant "p12"')[1].split("(focus ")[0]
    assert geometry(detailed) == geometry(failed) and "(focus " in failed["scene"]
    for key in ("axis","turnDeg","radius","metresPerUnit"):
        assert detailed["render"]["p12"][key] == failed_record[key]
    assert "render" not in registered(maps_supported, "--quick", "p12")[0]
    invalid = b"\x89PNG\r\n\x1a\nIEND\xaeB\x60\x82"
    broken = next(Path(folder).glob("map-*.png"))
    broken.write_bytes(invalid)
    globe("--plate", PLATE, "--maps", folder)
    assert broken.stat().st_size > len(invalid)
    bad = Path(folder) / "bad-plate"
    bad.write_text("#!/usr/bin/env python3\nimport sys\nsys.stdout.buffer.write(" + repr(invalid) + ")\n")
    bad.chmod(0o700)
    assert globe("--plate", str(bad), "--maps", folder)["render"]["p12"]["reason"] == "invalid PNG"

# The maps of the bodies in the sky are files, and a second run draws none of them again.
with tempfile.TemporaryDirectory() as folder:
    maps = [looks(*CAN, "--plate", PLATE, "--maps", folder, "p4")[0]["scene"]]
    files = {f: f.stat().st_mtime_ns for f in Path(folder).iterdir()}
    assert any(f.name.startswith("map-") and str(f) in maps[0] for f in files), files
    assert all(f.read_bytes()[:4] == b"\x89PNG" for f in files if f.name.startswith("map-"))
    maps.append(looks(*CAN, "--plate", PLATE, "--maps", folder, "p4")[0]["scene"])
    assert maps[0] == maps[1] and files == {f: f.stat().st_mtime_ns for f in Path(folder).iterdir()}


print("The program answers for each body that it was asked about.")

# The same catalogue supplies both signposts and the crossing. Regeneration
# must reproduce even the sky files or a saved pose cannot be reopened.
import math
trip, = looks("--crossing", "190", "s16-1")
assert trip["host"] == "s16-1" and trip["systemSeed"] == "1128071985829132"
assert trip["moving"] == trip["scene"].count("(distant ") == 96
assert trip["scene"].count("(distant s16-1 ") == 1 and trip["lights"]
assert trip["start"]["position"] == trip["origin"]
assert math.isclose(math.dist(trip["origin"], trip["end"]["position"]),
                    .988 * trip["distancePc"] * trip["unitsPerPc"])
assert [trip] == looks("--crossing", "190", "s16-1")
assert "Unknown" in looks("--crossing", "190", "missing", code=1)
