"""Public, headless queries on dry cratered hosts and a continuous frozen sea."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys

sample, system = sys.argv[1:]
env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE="")
kept = (Path(__file__).resolve().parents[1] / "system/kept-190.jsonl").read_bytes()
material, phase, slope, cover = substrate_fields = [
    "bodies.substrate-" + key for key in ("material", "phase", "slope", "cover")]
area = "bodies.fragment-area"
fields = [*substrate_fields, area]


def run(*args, data=None):
    return subprocess.check_output(args, input=data, env=env, timeout=5)


schema = json.loads(run(sample, "--schema"))
module, = [e for e in schema["extensions"] if e["name"] == "bodies.sample.substrate"]
projection, = [e for e in schema["extensions"] if e["name"] == "bodies.sample.fragment-area"]
assert projection["requires"] == module["requires"]
needs = {(r["kind"], r["name"], r["unit"]) for r in module["requires"]}
assert ("star", "age", "Gyr") in needs
for host in ("planet", "moon"):
    for key, unit in (("balance", "K"), ("radius", "earth"), ("gravity", "m/s2"),
                      ("sea-phase", ""), ("rock", ""), ("ice", ""), ("water",""),
                      ("thermal-peak", "K"), ("surface-temperature", "K")):
        assert (host, key, unit) in needs
for key in fields:
    rule, = [r for r in schema["providers"] if r["name"] == key]
    assert rule["footprints"] and rule["acceptsResolution"] and rule["revision"] == "1"
    assert rule["unit"] == ("m2" if key == area else "") and rule["method"]


def at(body, data=kept, seconds=0, radius=0, width=1, xyz=(0,0,1), frame=None):
    doc = json.loads(run(sample, frame or body, *map(str,xyz), str(seconds), str(radius),
                         "--resolution="+str(width), "--reality=catalog", "--revision=one", body, data=data))
    assert doc["metres"] == list(xyz) and doc["frame"] == (frame or body)
    assert doc["seconds"] == seconds and doc["radius"] == radius and doc["resolutionM"] == width
    assert doc["reality"] == "catalog" and doc["revision"] == "one"
    row, = doc["targets"]
    estimate, source = row[area], row[cover]
    assert estimate["unit"] == "m2" and estimate["provider"] == area
    if source["status"] != "available":
        assert estimate["status"] == source["status"] and estimate["none"] == source["none"]
        assert estimate["value"] is None
    elif not radius:
        assert estimate["status"] == "inapplicable" and estimate["value"] is None
    else:
        assert estimate["status"] == "available" and source["validity"] in estimate["validity"]
        assert estimate["resolutionM"] == source["resolutionM"]
        assert estimate["uncertainty"] is None
        disk = math.pi * radius**2
        projected = estimate["value"]
        assert len(projected) == 3 and all(
            math.isclose(a, disk*f) for a, f in zip(projected, source["value"][2:]))
        assert math.isclose(sum(projected) + disk*sum(source["value"][:2]), disk)
    return {key: row[key] for key in fields}


def absent(result, status, keys=fields):
    for key in keys:
        row = result[key]
        assert row["status"] == status and row["value"] is None and row["none"], row


def solid(result, expected):
    assert result[material]["value"] == expected and result[phase]["value"] == "solid"
    for key in (material, phase, cover):
        row = result[key]
        assert row["provider"] == key and row["status"] == "available" and row["validity"]
        assert row["uncertainty"] is None
    shares = result[cover]["value"]
    assert len(shares) == 5 and min(shares) >= 0 and math.isclose(sum(shares),1)


for host, expected in (("p5","mineral"), ("p4.m1","ice")):
    centre = at(host)
    solid(centre, expected)
    assert 0 < centre[slope]["value"] and centre[slope]["resolutionM"] > 1
    disk = at(host,radius=8)
    solid(disk, expected)
    assert disk == at(host,radius=8,seconds=-43200)
    wide = at(host,radius=8,width=4)
    assert wide[cover]["resolutionM"] == 4 and disk[cover]["resolutionM"] == 1
    assert centre[cover]["value"] != disk[cover]["value"] != wide[cover]["value"]
    assert centre[slope] == disk[slope] == wide[slope]
    scene = dict(id="site",kind="scene",parent=host,latitude=0,longitude=0,height=5,asset="survey/reference")
    attached = kept + b"\n" + json.dumps(scene).encode()
    assert at(host,attached,frame="site",xyz=(0,2,0)) == centre
    assert at(host,attached,frame="site",xyz=(10,2,0))[cover]["value"] != centre[cover]["value"]

# An authored meridian affects local axes at a pole. A circular area
# estimate at the exact pole must be independent of that choice.
def anchored(lat,lon):
    scene = dict(id="survey",kind="scene",parent="p5",latitude=lat,longitude=lon,height=0,asset="survey/reference")
    return at("p5",kept + b"\n" + json.dumps(scene).encode(),frame="survey",radius=8,xyz=(0,0,0))


assert anchored(90,0) == anchored(90,75)
assert anchored(12,-180) == anchored(12,180)
solid(anchored(-7.3377269,-28.3366886), "mineral")
absent(at("p4"), "inapplicable")
absent(at("p12"), "unknown")  # partial coverage
absent(at("p5",frame="p4.m1"), "inapplicable")
absent(at("p5",xyz=(0,0,0)), "unsupported")
absent(at("p5",radius=129), "unsupported", [cover,slope])


def generated(*edits):
    return at("p13",run(system,"10",*(arg for edit in edits for arg in ("--set","p13."+edit))))


sea = generated()
solid(sea, "water")
absent(sea, "unknown", [slope])
frozen = at("p13", run(system,"10"), radius=16, width=2)
solid(frozen, "water")
absent(frozen, "unknown", [slope])
liquid = generated("water=may be liquid")
assert liquid[material]["value"] == "water" and liquid[phase]["value"] == "liquid"
absent(liquid, "inapplicable", [cover,slope])
absent(generated("water=none"), "unknown", [phase,slope,cover])
absent(generated("sea=none"), "unknown")
absent(generated("sea=0","ice=none"), "unknown")
# Hold the bulk inventory fixed. An icy portrait alone cannot establish solid support.
dry = ("sea=0","surface-temperature=150")
solid(generated(*dry), "ice")
absent(generated("sea=0","balance=3000","water=boils away"), "unknown")
absent(generated("sea=0"), "unknown")  # no thermal evidence for this dry atmosphere
absent(generated(*dry,"water=boils away"), "unknown")
absent(generated("sea=0","surface-temperature=3000"), "unknown")
absent(generated(*dry,"gravity=none"), "unknown", [slope,cover])
hot = run(system,"109","--set","p4.surface-temperature=3000")
absent(at("p4",hot), "unknown")
absent(generated("sea=0","air=invalid"), "unknown", [slope,cover])
