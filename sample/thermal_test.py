"""A selected point and the independently generated dry surface scene agree."""
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys

sample, system, looks = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE="")
incidence, flux, temperature = fields = ["bodies.thermal-" + name for name in ("incidence","flux","temperature")]


def run(*command, data=None):
    return subprocess.check_output(command, env=env, input=data, timeout=5)


schema = json.loads(run(sample, "--schema"))
extension, = [m for m in schema["extensions"] if m["name"] == "bodies.sample.thermal"]
needs = {(r["kind"], r["name"], r["unit"]) for r in extension["requires"]}
for kind in ("planet", "moon"):
    for key in ("thermal-model", "thermal-base", "thermal-solar"):
        assert (kind, key, "" if key == "thermal-model" else "W/m2") in needs
for name, unit in zip(fields, ("", "W/m2", "K")):
    row, = [p for p in schema["providers"] if p["name"] == name]
    assert row["unit"] == unit and row["revision"] == "1" and row["method"]
    assert not row["footprints"] and not row["acceptsResolution"]


def system109(*edits):
    return run(system, "109", "--with", "places", "--with", "climate",
               *(arg for edit in edits for arg in ("--set", "p4."+edit)))


def at(data, lat=0, lon=0, t=0, body="p4", target=None, radius=0, options=(), xyz=(0,0,0)):
    site = dict(id="site", parent=body, kind="scene", latitude=lat, longitude=lon,
                height=0, asset="survey/reference")
    world = data + b"\n" + json.dumps(site).encode()
    return json.loads(run(sample, "site", *map(str,xyz), str(t), str(radius), *options,
                          target or body, data=world))["targets"][0]


def missing(row, status):
    for key in fields:
        assert row[key]["value"] is None and row[key]["status"] == status and row[key]["none"], row[key]


data = system109()
world = next(row for row in map(json.loads, data.splitlines()) if row.get("id") == "p4")
noon = at(data)
for key in fields:
    row = noon[key]
    assert row["status"] == "available" and row["validity"] and row["provider"] == key
    assert row["uncertainty"] is None and row["resolutionM"] is None
assert noon[incidence]["value"] == 1
assert math.isclose(noon[temperature]["value"], world["thermal-peak"]["value"], rel_tol=1e-5)
night = at(data, lon=180)
assert night[incidence]["value"] == 0 and night[flux]["value"] == world["thermal-base"]["value"] > 0

# Use the scene coefficients and primary's actual orientation, never the
# illustrative strength of the light or a topocentric ray to the star.
def view(catalog, seconds=0):
    return json.loads(run(looks, "--scenes", root / "looks/scenes", "--ray-forms",
                          "planet bare air ice thermal ground\nsun toward\ndistant light\nfar-lights\nepoch",
                          "--epoch", str(seconds), "--at", "17,-55", "p4", data=catalog))


scene = view(data, 21600)["scene"]
base, solar = map(float, re.search(r"\(thermal ([^)]*)\)", scene)[1].split())
sun = list(map(float, re.search(r"\(sun \(toward ([^)]*)\)", scene)[1].split()))
a, b = map(math.radians, (17,-55))
up = [math.cos(a)*math.sin(b),math.sin(a),math.cos(a)*math.cos(b)]
cosine = sum(x*y for x,y in zip(sun,up))
point = at(data, 17, -55, 21600)
assert 0 < cosine < 1 and abs(point[incidence]["value"] - cosine) < 1e-8
assert math.isclose(point[flux]["value"], base + solar*cosine, rel_tol=1e-7)
assert math.isclose(point[temperature]["value"] / noon[temperature]["value"],
                    (point[flux]["value"] / noon[flux]["value"]) ** .25)
assert not math.isclose(point[incidence]["value"], at(data, 17, -55)[incidence]["value"])
assert not math.isclose(point[incidence]["value"], at(data, 17, -55, 21600, xyz=(1000,0,0))[incidence]["value"])
cartesian = json.loads(run(sample,"p4",*map(str,up),"21600","0","p4",data=data))["targets"][0]
for key in fields:
    assert math.isclose(point[key]["value"], cartesian[key]["value"], rel_tol=1e-10)

# Missing orientation is independent of a supplied uniform temperature.
missing(at(system109("day=none"), t=43), "unknown")
for k in (0,1500):
    uniform = at(system109("day=none", f"surface-temperature={k} K"), t=43)
    assert uniform[incidence]["status"] == "unknown"
    assert math.isclose(uniform[temperature]["value"], k, rel_tol=1e-5)
    assert uniform[flux]["status"] == "available" and (uniform[flux]["value"] == 0) == (k == 0)

missing(at(data, target="star"), "inapplicable")
missing(at(data, target="p3"), "inapplicable")
missing(at(data, radius=100), "unsupported")
missing(at(data, options=("--resolution=2",)), "unsupported")
missing(at(system109("sea=1")), "inapplicable")
# A label or flux supplied directly cannot bypass the reference model,
# even when the entire tuple would be numerically consistent.
for edits in (("thermal-model=uniform-temperature",), ("thermal-base=1234",), ("thermal-solar=0",),
              ("thermal-model=uniform-temperature", "thermal-base=1234", "thermal-solar=0")):
    catalog = system109(*edits)
    body = next(row for row in map(json.loads, catalog.splitlines()) if row.get("id") == "p4")
    assert body["thermal-peak"]["value"] is None and body["thermal-spectrum"]["value"] is None
    missing(at(catalog,17,-55), "unsupported")
    refused = view(catalog)
    assert "(thermal " not in refused["scene"] and any("Thermal emission" in note for note in refused["said"])

for edit, expected in (("surface-temperature=1500 K", 287063), ("surface-temperature=0 K", 0),
                       ("heat-below=1234", 1234)):
    catalog = system109(edit)
    assert at(catalog,lon=180)[flux]["value"] == expected
    assert f"(thermal {expected} " in view(catalog)["scene"]
missing(json.loads(run(sample,"p4","0","0","0","0","0","p4",data=data))["targets"][0], "unsupported")

# A companion above the horizon is outside the primary-only heating model.
binary = run(system,"406","--with","companions","--with","climate")
moon = at(binary, lon=110, body="p1.m1")
assert moon[incidence]["value"] == 0 and moon[flux]["status"] == "available"
