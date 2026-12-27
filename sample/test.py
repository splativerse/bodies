"""Test the public query using a kept system and a circular orbit of known size."""
import json
import math
from pathlib import Path
import subprocess
import sys

sample, system = sys.argv[1:]
here = Path(__file__).parent
kept = (here.parent / "system/kept-190.jsonl").read_text()
world = kept + (here / "examples.jsonl").read_text()


def query(frame, *targets, t=0, xyz=(0, 0, 0), radius=0, data=world, error=None):
    command = [sample, frame, *map(str, xyz), str(t), str(radius), *targets]
    result = subprocess.run(command, input=data, text=True, capture_output=True, timeout=10)
    if error:
        assert result.returncode and error in result.stderr and not result.stdout, result
        return
    assert not result.returncode, result.stderr
    doc = json.loads(result.stdout)
    assert doc["frame"] == frame and doc["seconds"] == t and doc["radius"] == radius
    return {row["id"]: row for row in doc["targets"]}


def value(rows, name, key="offset"):
    return rows[name]["bodies." + key]["value"]


def close(actual, expected, tolerance=1e-6):
    assert math.dist(actual, expected) < tolerance, (actual, expected)


moon = "p4.m1"
start = query("gallery", moon, "workshop", "p4", "studio")
assert abs(value(start, moon, "height") - 100) < 1e-6
close(value(start, "workshop"), (12, 0, -8))
close(value(start, "studio"), (-25, 0, 0))
assert value(start, "studio", "gravity") is None
assert value(start, moon, "gravity")[1] < 0
later = query("gallery", "p4", moon, "workshop", t=5000, xyz=(0, 2, 0))
close(value(later, "workshop"), (12, -2, -8))
assert abs(value(later, moon, "height") - 102) < 1e-6
assert math.dist(value(start, "p4"), value(later, "p4")) > 1000
close(value(query("workshop", "gallery", t=-2000), "gallery"), (-12, 0, 8))
# At zero, match the actual place property, with no display scaling.
raw = subprocess.check_output([system, "-", "--with", "places"], input=kept, text=True)
rows = {row.get("id"): row for row in map(json.loads, raw.splitlines())}
for a, b in [("p4", moon), (moon, "p4")]:
    distance = value(query(a, b), b, "distance")
    assert math.isclose(distance, math.hypot(*rows[moon]["place"]["value"]) * 149597870700, rel_tol=1e-5)
one = query("harbour", "p12")
assert math.isclose(-value(one, "p12", "gravity")[1], rows["p12"]["gravity"]["value"])
assert value(query("p12", "p12"), "p12", "gravity") is None
for prop in query("gallery", moon, radius=5)[moon].values():
    if isinstance(prop, dict):
        assert prop["value"] is None and "point" in prop["none"]

circular = """{"id":"star","candidates":0}
{"id":"example","kind":"planet","orbit":1,"period":1,"eccentricity":0,"mass":1,"radius":1,"tilt":0,"day":24}
"""
a, b = [value(query("star", "example", t=t, data=circular), "example") for t in (0, 43200)]
close(a, [-x for x in b], .001)
assert abs(math.hypot(*a) - 149597870700) < .001
query("gallery", "p4", data=world.replace('"latitude":15', '"x":1,"latitude":15'), error="one coordinate")
query("gallery", "p4", data=world.replace('"latitude":15', '"latitude":95'), error="latitude")
query("gallery", "p4", data=world.replace('"height":100', '"unknown":100'), error="needs height")
query("gallery", "p4", data=world.replace('"asset":"showcase/basic"', '"asset":"showcase/basic","generator":"g"'), error="asset or generator")
query("absent", "p4", error="unknown entry")
query("gallery", "missing", error="unknown entry")
query("gallery", "p4", data=world.replace('"parent":"p4.m1"', '"parent":"studio"'), error="grows out of itself")
query("a", "a", radius=2, data='{"id":"a","kind":"scene"}', error="asset or generator")
query("gallery", "p4", data=world.replace("showcase/basic", "example/../x"), error="invalid source id")
query("jupiter.r1", "star", data=(here.parent / "system/sun.jsonl").read_text(), error="no frame")
assert math.isclose(value(query("p12", "p12", xyz=(0, 1e200, 0)), "p12", "distance"), 1e200)
query("star", "p12", xyz=(1.7e308, 1.7e308, 1.7e308), error="numeric range")
query("p9", "star", data='{"id":"star","seed":190}\n{"id":"p9","kind":"scene","parent":"p4","asset":"showcase/basic","x":1,"y":2,"z":3}', error="reserved generated id")

schema = json.loads(subprocess.check_output([sample, "--schema"]))
assert schema["module"] == "sample" and "scene" in schema["kinds"]
assert {p["name"] for p in schema["providers"]} == {"bodies." + k for k in ("height", "offset", "gravity", "distance")}
assert {e["parent"] for e in schema["edges"] if any(c["child"] == "scene" for c in e["children"])} == {"star", "planet", "moon", "scene"}
assert all(not p["footprints"] for p in schema["providers"])
scenes, = [module for module in schema["extensions"] if module["name"] == "bodies.scenes"]
assert any(r["type"] == "edge" and r["kind"] == "planet" and r["name"] == "moon" for r in scenes["requires"])
