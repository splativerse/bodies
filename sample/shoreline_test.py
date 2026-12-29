"""An optional static terrain probe supplements the sample without rewriting it."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sample, system, looks = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
kept = (root / "system/kept-190.jsonl").read_bytes()
key = "ray.terrain.sea-covered"
area = "ray.terrain.wet-share"
fragments = "bodies.shore-fragment-area"
landform = {"bodies.site-" + name: value for name, value in {
    "elevation": -15, "grade-east": -.08, "grade-north": -.08,
    "grade": math.hypot(.08, .08), "aspect": 45, "curvature": .0032, "relief": 16,
}.items()}
frame = dict(id="site", kind="scene", parent="p12", asset="survey/reference",
             latitude=27.697865396337683, longitude=-86.86737370363295, height=0)


def read(command, data=b"", probe="", mode=""):
    env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE=str(probe), PROBE_RESULT=mode, SPLATIVERSE_RESOURCES="")
    return json.loads(subprocess.check_output(command, input=data, env=env, timeout=5))


def query(probe="", mode="", world=kept, offset=0, radius=0, resolution=None):
    options = [] if resolution is None else [f"--resolution={resolution}"]
    site = dict(frame, latitude=0, longitude=179.9999) if radius else frame
    return read([sample, "site", str(offset), "0", "0", "43", str(radius), *options, "p12", "p4"],
                world + b"\n" + json.dumps(site).encode(), probe, mode)


with TemporaryDirectory() as folder:
    probe = Path(folder) / "point probe"
    probe.write_bytes(Path(__file__).with_name("terrain_fixture.py").read_bytes())
    probe.chmod(0o700)
    baseline = read([sample, "--schema"])
    original = query()
    baseline_names = {p["name"] for p in baseline["providers"]}
    assert {key, area}.isdisjoint(baseline_names) and landform.keys() <= baseline_names
    unmeasured = query(radius=100)["targets"][0]
    assert all(unmeasured[field]["status"] == "missing" for field in landform)
    assert read([sample, "--schema"], probe=probe.parent / "absent") == baseline
    assert query(probe.parent / "absent") == original
    for mode in ("no-forms", "oversize", "timeout", "forms:garbage", 'forms:{"ray.terrain":{"footprint":["1"]}}',
                 'forms:{"ray.terrain":{"point":["2"],"footprint":["1"]}}',
                 'forms:{"ray.terrain":{"point":[1]}}', 'forms:{"ray.terrain":{"point":["1",false]}}'):
        assert read([sample, "--schema"], probe=probe, mode=mode) == baseline, mode
        assert query(probe, mode) == original, mode

    for extra in ({}, {"footprint": ["2"]}, {"footprint": "1"}):
        mode = "forms:" + json.dumps({"ray.terrain": {"point": ["2", "1"], **extra}})
        partial = read([sample, "--schema"], probe=probe, mode=mode)
        names = {p["name"] for p in partial["providers"]}
        assert key in names and area not in names and fragments not in names
        assert landform.keys() <= names
        assert "bodies.surface.footprint" not in {m["name"] for m in partial["extensions"]}
        assert query(probe, mode)["targets"][0][key]["value"] == 1
        result = query(probe, mode, radius=100)
        assert area not in result["targets"][0] and "shoreline" not in result
        assert all(result["targets"][0][field] == unmeasured[field] for field in landform)
        assert not Path(str(probe) + ".unexpected").exists()

    # The host and site move together. Unknown spin prevents a stellar
    # transform, and unknown gravity prevents acceleration, independently.
    for missing in ("day", "gravity"):
        catalog = list(map(json.loads, kept.splitlines()))
        row = next(row for row in catalog if row.get("id") == "p12")
        # Gravity also affects generated ocean coverage. Hold the observed
        # inventory and phase fixed to isolate the local transform.
        row.update({missing:"none", "sea":.11, "sea-phase":"liquid"})
        data = "\n".join(map(json.dumps, [*catalog,frame])).encode()
        selected = read([sample, "site","0","0","0","43","0","--sources=irradiance","p12","star"],
                        data, probe)
        host, star = selected["targets"]
        assert host[key]["value"] == 1 and abs(host["bodies.height"]["value"]) < 1e-5
        assert host["bodies.gravity"]["status"] == ("unknown" if missing == "gravity" else "available")
        flux = star["bodies.irradiance"]
        assert selected["sources"][0]["bodies.irradiance"] == flux
        assert flux["status"] == ("unknown" if missing == "day" else "available")
        unavailable = flux if missing == "day" else host["bodies.gravity"]
        assert unavailable["value"] is None and missing in unavailable["none"]

    schema = read([sample, "--schema"], probe=probe)
    providers = {p["name"]: p for p in schema["providers"]}
    for name in (key, area):
        assert providers[name]["revision"] == "1" and providers[name]["method"]
        assert providers[name]["acceptsResolution"] and providers[name]["footprints"] == (name == area)
    extension, = [m for m in schema["extensions"] if m["name"] == "bodies.surface.shoreline"]
    assert any(r["kind"] == "ray.terrain" and r["name"] == "point" for r in extension["requires"])
    extension, = [m for m in schema["extensions"] if m["name"] == "bodies.surface.footprint"]
    assert any(r["kind"] == "ray.terrain" and r["name"] == "footprint" for r in extension["requires"])
    shape, = [m for m in schema["extensions"] if m["name"] == "bodies.surface.landform"]
    assert shape in baseline["extensions"]
    wet = query(probe)
    measurement = wet.pop("shoreline")
    assert measurement["body"] == "p12" and measurement["seconds"] == 43
    assert measurement["latitudeDeg"] == frame["latitude"] and measurement["longitudeDeg"] == frame["longitude"]
    assert measurement["cellM"] == wet["targets"][0][key]["resolutionM"] == 2
    for target in wet["targets"]:
        assert target.pop(area)["status"] == "inapplicable"
        assert target.pop(fragments)["status"] == "inapplicable"
        for field in landform:
            assert target[field]["status"] == "inapplicable"
    assert wet["targets"][0].pop(key)["value"] == 1 and wet["targets"][1].pop(key)["value"] is None
    assert wet == original and wet["targets"][0]["bodies.sea-covered"]["value"] is None
    dry = query(probe, '{"groundM":2,"depthM":0,"seaCovered":false}')
    assert dry["targets"][0][key]["value"] == 0
    assert query(probe, resolution=16)["shoreline"]["cellM"] == 16
    result = query(probe, radius=100, resolution=3.25)
    evidence, target = result["shoreline"], result["targets"][0]
    assert evidence["body"] == "p12" and evidence["seconds"] == 43 and evidence["referenceRadiusM"] == 6371000
    assert evidence["radiusM"] == 100 and evidence["cellM"] == target[area]["resolutionM"] == 3.25
    assert target[area]["value"] == .6 and target[area]["status"] == "available"
    assert target[area]["uncertainty"] is None and target[area]["validity"]
    for field, expected in landform.items():
        observation = target[field]
        assert observation["status"] == "available" and observation["validity"], field
        assert math.isclose(observation["value"], expected), field
        assert observation["resolutionM"] == (3.25 if field == "bodies.site-elevation" else 200)
        assert result["targets"][1][field]["status"] == "inapplicable"
    assert target[key]["status"] == "unsupported" and result["targets"][1][area]["status"] == "inapplicable"
    assert [p["name"] for p in evidence["points"]] == ["center","east","west","north","south"]
    assert evidence["points"][1]["longitudeDeg"] < -179 and "seaCovered" not in evidence
    assert all(p["cellM"] == 3.25 and p["radiusM"] == 0 for p in evidence["points"])

    assert target[fragments]["status"] == "inapplicable"
    dry_centre = query(probe,"dry",radius=32)["targets"][0]
    assert dry_centre[area]["value"] == .4 and dry_centre[fragments]["status"] == "unknown"
    dry_disk = query(probe,"exposed",radius=32,resolution=2)["targets"][0]
    exposed = dry_disk[fragments]
    assert dry_disk[area]["value"] == 0 and exposed["status"] == "available", exposed
    assert exposed["unit"] == "m2" and exposed["resolutionM"] == 2
    assert len(exposed["value"]) == 3 and min(exposed["value"]) > 0
    assert sum(exposed["value"]) <= math.pi*32**2*.025  # level terrain exposure limit
    assert dry_disk["bodies.substrate-cover"]["status"] == "unknown"
    assert query(probe,"exposed",radius=129)["targets"][0][fragments]["status"] == "unsupported"
    assert query(probe,"exposed",radius=8,resolution=129)["targets"][0][fragments]["status"] == "unsupported"
    assert query(probe,"short",radius=8)["targets"][0][fragments]["value"] is None

    for share in (.001, .71, .999):
        world = subprocess.check_output([system, "-", "--with", "climate", "--set", f"p12.sea={share}"], input=kept)
        view = read([looks, "--scenes", root / "looks/scenes", "--ray-forms", "planet bare ice air",
                     "--at", "12,18", "p12"], world)
        assert query(probe, world=world)["shoreline"]["terrain"] == view["stand"]["planet"]

    def unavailable(answer, field=key):
        assert "shoreline" not in answer
        local = answer["targets"][0][field]
        assert local["value"] is None and local["none"]
        assert local["resolutionM"] is None and local["uncertainty"] is None
        return local["status"]

    def at(origin, xyz, *scenes, radius=0, seconds=43):
        catalog = kept + b"".join(b"\n" + json.dumps(scene).encode() for scene in scenes)
        options = ["--resolution=3.25"] if radius else []
        return read([sample, origin, *map(str, xyz), str(seconds), str(radius), *options, "p12", "p4"],
                    catalog, probe)

    # Compare one point at a nonzero epoch in three frames. Ask the graph for
    # the body's Cartesian coordinates of a nested scene, independently of the probe.
    displacement = (7800, 90, -3600)
    cabin = dict(id="cabin", kind="scene", parent="site", asset="survey/reference",
                 x=displacement[0], y=displacement[1], z=displacement[2])
    catalog = kept + b"\n" + json.dumps(frame).encode() + b"\n" + json.dumps(cabin).encode()
    locate = read([sample, "p12", "0", "0", "0", "43", "0", "cabin"], catalog)
    xyz = locate["targets"][0]["bodies.offset"]["value"]
    moved = at("site", displacement, frame)
    assert moved["anchor"] == original["anchor"]
    assert moved["shoreline"]["latitudeDeg"] > frame["latitude"]
    assert moved["shoreline"]["longitudeDeg"] > frame["longitude"]
    assert "Radial surface" in moved["targets"][0][key]["validity"]
    for equivalent in (at("p12", xyz), at("cabin", (0,0,0), frame, cabin)):
        assert equivalent["targets"][1][key]["status"] == "inapplicable"
        assert equivalent["shoreline"]["seconds"] == moved["shoreline"]["seconds"] == 43
        for field in ("latitudeDeg", "longitudeDeg"):
            assert abs(equivalent["shoreline"][field] - moved["shoreline"][field]) < 1e-12

    # Translate on the physical graph sphere, then measure the footprint on
    # the proxy sphere. The two radii differ by over 200 km on this body.
    equator = dict(frame, latitude=0, longitude=0, height=125)
    origin = at("site", (0,0,0), equator)
    distance = origin["targets"][0]["bodies.distance"]["value"]
    assert abs(distance - origin["shoreline"]["referenceRadiusM"]) > 200000
    east = at("site", (12500,200,0), equator, radius=100)
    body = at("p12", (12500,0,distance+200), radius=100)
    for projected in (east, body):
        assert projected["targets"][0][area]["value"] == .6
        assert projected["shoreline"]["cellM"] == 3.25
        assert abs(projected["shoreline"]["longitudeDeg"] - math.degrees(math.atan2(12500,distance+200))) < 1e-12

    for latitude, longitude in ((90, 143.12345678901234), (-90, -180), (0, 180)):
        pole = dict(frame, latitude=latitude, longitude=longitude)
        for up in (0, 100):
            point = at("site", (0,up,0), pole)["shoreline"]
            assert point["latitudeDeg"] == latitude and point["longitudeDeg"] == longitude
    assert at("p12", (0,7e6,0))["shoreline"]["longitudeDeg"] == 0
    assert unavailable(at("p12", (0,0,0))) == "unsupported"
    assert unavailable(at("site", (0,-distance,0), equator, radius=100), area) == "unsupported"
    assert unavailable(at("p12", (0,1e-7,0))) == "unsupported"
    assert unavailable(at("p4", (0,0,1))) == "inapplicable"
    assert unavailable(query(probe, resolution=.001)) == "unsupported"
    assert unavailable(query(probe, radius=11000000), area) == "unsupported"
    assert unavailable(query(probe, "old", radius=100), area) == "unsupported"
    inconsistent = query(probe, "level", radius=100)
    for field in (area, *landform):
        assert unavailable(inconsistent, field) == "unknown"
    assert unavailable(query(probe, 'point:{"depthM":1}', radius=100), area) == "unknown"
    for mode in ("short", "extra", "reordered", '{"radiusM":30}', 'point:{"latitudeDeg":0}',
                 'point:{"cellM":5}', 'point:{"radiusM":100}', 'point:{"revision":2}'):
        assert unavailable(query(probe, mode, radius=100), area) == "unsupported"
    for mode in ('{"latitudeDeg":0}', '{"referenceRadiusM":1}', '{"revision":2}', '{"terrain":"1"}',
                 '{"seaCovered":false}', '{"cellM":16}', "flood", "hang"):
        unavailable(query(probe, mode))
