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


# Echo the resolved geographic origin even for an offset query. A nested
# Cartesian scene has its own origin, with no implicit geographic triple.
schema = json.loads(subprocess.check_output([sample, "--schema"]))
anchor, = [e for e in schema["extensions"] if e["name"] == "bodies.sample.geographic-anchor"]
assert {(r["name"], r["unit"]) for r in anchor["requires"]} == {
    ("latitude","degree"), ("longitude","degree"), ("height","m")}
for frame in ("gallery", "workshop", "p12"):
    data = world.replace('"latitude":15,"longitude":-30', '"latitude":27.697865396337683,"longitude":180')
    result = json.loads(subprocess.check_output([sample, frame, "0", "2", "0", "75", "0", "p12"],
                                                input=data, text=True))
    if frame == "gallery":
        assert result["anchor"] == dict(latitudeDeg=27.697865396337683, longitudeDeg=180, heightM=100)
        assert result["metres"] == [0,2,0]
    else:
        assert "anchor" not in result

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
for key, prop in query("gallery", moon, radius=5)[moon].items():
    if key.startswith("bodies.substrate-") or key == "bodies.fragment-area":
        assert prop["status"] == "available", prop
    elif key in ("bodies.shore-fragment-area", "ray.terrain.wet-share"):
        assert prop["status"] == "inapplicable" and prop["value"] is None and "no partial sea" in prop["none"], prop
    elif key.startswith("bodies.site-"):
        assert prop["status"] == ("available" if key == "bodies.site-elevation" else "unsupported"), prop
    elif isinstance(prop, dict):
        reason = "no provider" if key in ("bodies.irradiance","bodies.column-epoch-ice","bodies.column-band-ice") else "point"
        assert prop["value"] is None and reason in prop["none"]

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
assert {p["name"] for p in schema["providers"]} == {"bodies." + k for k in (
    "height", "offset", "gravity", "distance", "irradiance", "sea-covered", "sea-phase", "sea-density", "sea-solid-density", "sea-index", "sea-tension", "sea-rms-slope",
    "thermal-incidence", "thermal-flux", "thermal-temperature",
    "substrate-material", "substrate-phase", "substrate-slope", "substrate-cover", "fragment-area",
    "site-elevation", "site-grade-east", "site-grade-north", "site-grade", "site-aspect", "site-curvature", "site-relief",
    "envelope-level", "envelope-radius", "envelope-rotation", "envelope-wind", "envelope-latitude",
    "envelope-beta", "envelope-jet-spacing",
    "column-pressure", "column-radius", "column-gravity", "column-mass", "column-haze",
    "column-molar-mass", "column-dry-exponent",
    "column-temperature", "column-water-fraction", "column-water-pressure",
    "column-ice-equilibrium", "column-ice-ratio", "column-ice-lift", "column-ice-stock",
    "column-ice-supply", "column-ice-optics", "column-ice-sheet",
    "column-seasonal-ice", "column-epoch-ice", "column-band-ice", "shore-fragment-area")} | {"ray.terrain.wet-share", "ray.terrain.sea-covered"}
season, = [e for e in schema["extensions"] if e["name"] == "bodies.atmosphere.seasonal-ice"]
assert {(r["name"], r["unit"]) for r in season["requires"]} >= {
    ("settled",""), ("gas-column","molecule/m2"), ("climate-pressure","bar"), ("gravity","m/s2")}

def trial(seed, body, lat, seconds=0):
    data = subprocess.check_output([system, str(seed)], text=True)
    direction = (0, math.sin(math.radians(lat)), math.cos(math.radians(lat))) if lat is not None else (0,0,0)
    return query(body, body, t=seconds, xyz=direction, data=data)[body]["bodies.column-seasonal-ice"]

for seed, body, lat, accepted in [(276, "p1", 70, 6), (704, "p2", 80, 24)]:
    result = trial(seed, body, lat)
    assert result == trial(seed, body, lat-5, 36000)
    data = subprocess.check_output([system, str(seed)], text=True)
    anchor = dict(id="site.point", kind="scene", asset="survey/reference", parent=body,
                  latitude=lat, longitude=-72, height=0)
    attached = query("site.point", body, data=data+"\n"+json.dumps(anchor)+"\n")
    assert result == attached[body]["bodies.column-seasonal-ice"]
    assert result["unit"] == "kg/m2" and result["latitudeDeg"] == lat and result["resolutionM"] > 0
    assert len(result["trials"]) == 24 and result["uncertainty"] is None
    valid = [r for r in result["trials"] if not r.get("none")]
    assert len(valid) == accepted and result["value"] == max(r["iceKgM2"] for r in valid)
    assert all(0 <= r["iceKgM2"] <= r["waterKgM2"] and 0 <= r["waterPa"] <= .01*result["pressurePa"]
               for r in valid)
for seed, body, lat, status in [(704,"p2",None,"unsupported"), (704,"p2",0,"unsupported"),
                                (5775,"p5",70,"inapplicable"), (685713,"p2",70,"unknown")]:
    result = trial(seed, body, lat)
    assert result["status"] == status and result["value"] is None and "trials" not in result, result

epoch, = [e for e in schema["extensions"] if e["name"] == "bodies.atmosphere.epoch-ice"]
assert {(r["name"], r["unit"]) for r in epoch["requires"] if r["type"] == "property"} >= {
    ("period","day"), ("eccentricity",""), ("tilt","degree"), ("light","earth"), ("settled","")}
key = "bodies.column-epoch-ice"
def current(data, seconds=0, frame="p2", xyz=None):
    direction = (0,math.sin(math.radians(80)),math.cos(math.radians(80)))
    return query(frame,"p2",t=seconds,xyz=xyz or direction,data=data)["p2"][key]

source = subprocess.check_output([system, "704"], text=True)
origin = current(source)
assert origin["step"] == 9 and math.isclose(origin["solarDeclinationDeg"],7.45439549,abs_tol=1e-7)
assert 0 < origin["value"] < origin["waterKgM2"]
year = origin["yearSeconds"]
assert current(source,year) == current(source,-year) == origin
opposite = current(source,year/2)
assert opposite["step"] == 21 and opposite["solarDeclinationDeg"] < 0 and opposite["value"] < origin["value"]
attached = dict(id="probe",kind="scene",asset="survey/reference",parent="p2",latitude=80,longitude=56,height=400)
assert current(source+"\n"+json.dumps(attached)+"\n",year/2,"probe",(0,0,0)) == opposite
data = list(map(json.loads,source.splitlines()))
next(r for r in data if r["id"]=="p2")["eccentricity"] = .65
assert current("\n".join(map(json.dumps,data)))["status"] == "unsupported"
for field,status in [("period","unknown"),("tilt","unknown"),("eccentricity","unknown"),("axis","unsupported")]:
    data = list(map(json.loads,source.splitlines()))
    host = next(r for r in data if r["id"]=="p2")
    host[field] = {"origin":"stated","value":None,"none":"unresolved measurement"}
    result = current("\n".join(map(json.dumps,data)))
    assert result["status"] == status and result["value"] is None and "step" not in result, result
for seed,body,status in [(5775,"p5","inapplicable"),(10,"p9","inapplicable"),(685713,"p2","unknown")]:
    data = subprocess.check_output([system,str(seed)],text=True)
    result = query(body,body,xyz=(0,1,0),data=data)[body][key]
    assert result["status"] == status and result["value"] is None and "step" not in result, result

assert {e["parent"] for e in schema["edges"] if any(c["child"] == "scene" for c in e["children"])} == {"star", "planet", "moon", "scene"}
for p in schema["providers"]:
    assert p["footprints"] == (p["name"] in ("bodies.fragment-area", "bodies.shore-fragment-area", "ray.terrain.wet-share") or
                               p["name"].startswith(("bodies.substrate-", "bodies.site-")))
scenes, = [module for module in schema["extensions"] if module["name"] == "bodies.scenes"]
assert any(r["type"] == "edge" and r["kind"] == "planet" and r["name"] == "moon" for r in scenes["requires"])

material, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.material"]
assert {(r["kind"], r["name"]) for r in material["requires"]} == {
    (kind, name) for kind in ("planet", "moon") for name in ("ground", "sea", "sea-of", "water")}


def inspect(seed, target, *overrides):
    args = [system, seed, "--with", "climate", "--inspect", target]
    for override in overrides:
        args.extend(["--set", override])
    return json.loads(subprocess.check_output(args, input=kept if seed == "-" else "", text=True))


# A global estimate can be used to prepare a material. It cannot locate a coast.
liquid = inspect("-", "p12.sea-phase")
assert liquid["value"] == "liquid" and "estimate" in liquid["note"]
assert {p["property"] for p in liquid["reads"]} == {"ground", "sea", "sea-of", "water"}
assert inspect("-", "p12.sea-tension")["value"] == .0727361
assert "shoreline" in one["p12"]["bodies.sea-covered"]["none"]
assert value(one, "p12", "sea-density") is None
assert value(one, "p12", "sea-solid-density") is None
solid = inspect("-", "p12.sea-solid-density")
assert solid["value"] == 917 and solid["unit"] == "kg/m3" and "OpenStax" in solid["from"]
assert {r["property"] for r in solid["reads"]} == {"ground", "sea", "sea-of"}
assert inspect("-", "p12.sea-density", "p12.sea-phase=none")["value"] is None
assert inspect("-", "p12.sea-solid-density", "p12.sea-phase=none")["value"] == 917
assert "no ground" in inspect("-", "p4.sea-solid-density")["none"]
assert "no sea" in inspect("10", "p13.sea-solid-density", "p13.sea=0")["none"]
assert "unknown" in inspect("685713", "p2.sea-solid-density")["none"]
assert "no reference" in inspect("10", "p13.sea-solid-density", "p13.sea-of=methane", "p13.sea=1")["none"]
assert "no ground" in inspect("-", "p4.sea-density")["none"]
assert "methane" in inspect("685713", "p2.sea-phase")["none"]
assert "no sea" in inspect("10", "p13.sea-density", "p13.sea=0", "p13.sea-phase=liquid")["none"]
assert inspect("10", "p13.sea-density", "p13.sea-of=methane", "p13.sea-phase=liquid")["value"] is None
ice = query("p13", "p13", xyz=(0, 0, 5e6), data='{"id":"star","seed":10}')
assert value(ice, "p13", "sea-covered") == 1 and value(ice, "p13", "sea-phase") == "solid"
for name, expected, unit in (("sea-density", 917, "kg/m3"), ("sea-solid-density", 917, "kg/m3"),
                             ("sea-index", 1.309, ""), ("sea-tension", None, "N/m")):
    result = ice["p13"]["bodies." + name]
    reference = inspect("10", "p13." + name)
    assert result["value"] == reference["value"] == expected
    assert result["unit"] == reference["unit"] == unit
    assert "none" in result if expected is None else "Reference" in result["note"]
assert ice["p13"]["bodies.sea-tension"]["status"] == "inapplicable"

giant = query("p3", "p3", xyz=(0, 0, 1), data='{"id":"star","seed":334}')["p3"]
for key, field in giant.items():
    if key.startswith("bodies.sea-"):
        assert field["value"] is None and field["status"] == "inapplicable" and field["none"] == "no ground", field

slope = ice["p13"]["bodies.sea-rms-slope"]
assert slope["value"] == .015 and slope["unit"] == "" and "assumption" in slope["note"]
assert inspect("10", "p13.sea-rms-slope", "p13.sea=0.9")["value"] is None
assert inspect("10", "p13.sea-rms-slope", "p13.sea-phase=liquid")["value"] is None
assert inspect("10", "p13.sea-rms-slope", "p13.sea=0", "p13.sea-phase=solid")["none"] == "no sea"

# The same unit and reason strings remain available to older clients.
point = query("gallery", "p12")["p12"]
assert point["bodies.gravity"]["status"] == "available"
assert point["bodies.gravity"]["uncertainty"] is None
assert point["bodies.gravity"]["revision"] == "1"
assert point["bodies.irradiance"]["status"] == "inapplicable"
assert point["bodies.sea-covered"]["status"] == "unknown"
assert point["bodies.sea-tension"]["status"] == "unknown"
assert query("gallery", moon, radius=2)[moon]["bodies.offset"]["status"] == "unsupported"
args = [sample, "gallery", "0", "0", "0", "0", "5", "--resolution=2", "--reality=test", "--revision=one", moon]
tagged = json.loads(subprocess.check_output(args, input=world, text=True))
assert tagged["resolutionM"] == 2 and tagged["radius"] == 5
assert (tagged["reality"], tagged["revision"]) == ("test", "one")
for option in ("--resolution=0", "--reality=unpaired", "--unknown=1"):
    query("gallery", option, moon, error="invalid" if option.startswith("--resolution") else
          "both" if option.startswith("--reality") else "unknown")
