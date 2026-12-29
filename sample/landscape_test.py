"""Check dry and plate landscapes. Optionally pass wind_fetch as a third argument."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sample, enabled, *ray = sys.argv[1:]
here = Path(__file__).resolve().parent
world = (here.parent / "system/kept-190.jsonl").read_bytes()
land = "--with=landscape"
life = "--with=biosphere"


def run(*args, data=world, probe="", mode=""):
    env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE=str(probe), PROBE_RESULT=mode)
    return json.loads(subprocess.check_output([sample, *map(str,args)], input=data, env=env, timeout=8))


def at(body="p5", radius=240000, seconds=0, origin=None, xyz=(0,0,1), profiles=(land,), **kwargs):
    result = run(*profiles, origin or body, *xyz, seconds, radius, "--resolution=2", body, **kwargs)
    return result["targets"][0]


def missing(row, status):
    for k in ("landscape-spacing", "catchment-area", "slope-incidence", "horizon", "sky-view",
              "drain-outlet", "catchment-edge", "spill-depth", "depression-volume", "bank-profile", "bank-rise"):
        v = row["bodies."+k]
        assert v["status"] == status and v["value"] is None and v["none"], (k,v)


schema = run(land,"--schema")
depth = "bodies.regolith-depth"
rule, = [p for p in schema["providers"] if p["name"] == depth]
assert schema["sample"]["uncertainty"] == "provider unit"
assert rule["unit"] == "m" and rule["revision"] == "2" and rule["footprints"]
assert "maximum absolute depth change" in rule["method"] and "0–8 m²" in rule["method"]
names = {m["name"] for m in schema["extensions"]}
assert {"bodies.surface.landscape","bodies.surface.drainage","bodies.surface.exposure",
        "bodies.surface.liquid","bodies.surface.regolith","bodies.surface.slope-load",
        "bodies.surface.bank-profile","bodies.sample.bank-rise"} <= names
original = at(profiles=())
profile, rise = "bodies.bank-profile", "bodies.bank-rise"
for key in (profile, rise):
    assert key not in original
    provider, = [p for p in schema["providers"] if p["name"] == key]
    assert provider["unit"] == "m" and provider["footprints"] and provider["acceptsResolution"]
    assert set(provider["kinds"]) == {"planet","moon"} and provider["method"]
assert "bodies.landscape-spacing" not in original
assert "bodies.liquid-depth" not in original
assert "bodies.regolith-depth" not in original
loads = ("bodies.slope-downhill", "bodies.slope-normal")
assert all(name not in original for name in loads)


def check_loads(row, gravity):
    along, normal = (row[name] for name in loads)
    grade = row["bodies.site-grade"]
    for fact in (along, normal):
        assert fact["unit"] == "m/s2" and fact["status"] == "available"
        assert fact["resolutionM"] == grade["resolutionM"]
        assert fact["value"] >= 0
    a, b = along["value"], normal["value"]
    assert math.isclose(math.hypot(a,b), gravity, rel_tol=1e-5)
    assert math.isclose(a/b, grade["value"])


def check_bank(row):
    spacing = row["bodies.landscape-spacing"]
    grid = spacing["grid"]
    n, heights = grid["side"], grid["groundM"]
    i = n*n//2
    assert n >= 9
    centre = heights[i]
    paths = [[heights[i+d*j] for j in range(1,5)] for d in (-1,1,-n,n)]
    assert row[profile]["value"] == [centre] + [p[-1] for p in paths] + [h for p in paths for h in p[:-1]]
    assert row[profile]["resolutionM"] == row[rise]["resolutionM"] == spacing["value"]
    highest = centre
    for path in paths:
        previous = centre
        for height in path:
            if height <= previous:
                break
            previous = height
        highest = max(highest,previous)
    assert math.isclose(row[rise]["value"], highest-centre)


dry = at()
check_bank(dry)
check_loads(dry, 2.50095)
assert dry["bodies.regolith-depth"]["status"] == "unsupported"
assert dry[depth]["uncertainty"] is None
assert dry["bodies.liquid-depth"]["status"] == "inapplicable"
assert all(dry[k] == v for k,v in original.items())
assert dry["bodies.interface-material"]["value"] == "mineral"
assert dry["bodies.interface-phase"]["value"] == "solid"
spacing = dry["bodies.landscape-spacing"]
grid = spacing["grid"]
n = grid["side"]
assert 5 <= n <= 31 and n%2 and grid["seaLevelM"] is None
assert len(grid["groundM"]) == n*n and spacing["value"] >= spacing["resolutionM"]
assert grid["groundM"][n*n//2] == dry["bodies.site-elevation"]["value"]
assert dry["bodies.drain-outlet"]["value"] == "boundary"
assert len(dry["bodies.horizon"]["value"]) == 72 and 0 <= dry["bodies.sky-view"]["value"] <= 1
assert dry["bodies.slope-incidence"]["resolutionM"] == 2*spacing["value"]
primary = dry["bodies.slope-incidence"]["primary"]
assert -90 <= primary["elevationDeg"] <= 90 and 0 <= primary["azimuthDeg"] < 360
assert 0 <= primary["horizonDeg"] <= 90
assert (primary["visibility"] == "lit") == (dry["bodies.slope-incidence"]["value"] > 0)
route = dry["bodies.catchment-area"]["route"]
assert math.isclose(
    sum(a for a,r in zip(route["areasM2"],route["receivers"]) if r == -1), n*n*spacing["value"]**2)
assert dry["bodies.catchment-area"]["value"] == route["areasM2"][n*n//2]
changed = at(seconds=21600)
assert changed["bodies.catchment-area"] == dry["bodies.catchment-area"]
assert changed["bodies.sky-view"] == dry["bodies.sky-view"]
assert changed["bodies.slope-incidence"]["value"] != dry["bodies.slope-incidence"]["value"]
assert at() == dry
anchor = dict(id="site",kind="scene",asset="survey/reference",parent="p5",latitude=0,longitude=0,height=5)
above = at(origin="site", xyz=(0,1e6,0), data=world+b"\n"+json.dumps(anchor).encode())
for key in ("landscape-spacing","catchment-area","slope-incidence","horizon"):
    assert above["bodies."+key] == dry["bodies."+key]
if enabled == "1":
    active = at(profiles=(life,land))
    assert active == at(profiles=(land,life))
    assert active["bodies.catchment-area"] == dry["bodies.catchment-area"]
missing(at(radius=0), "inapplicable")
missing(at(radius=8), "unsupported")
missing(at(radius=500000), "unsupported")
missing(at("p12"), "missing")
missing(at("p13",data=b'{"id":"star","seed":10}\n'), "inapplicable")
missing(at("p7",data=b'{"id":"star","seed":278}\n'), "inapplicable")
for seed, host, status, material in (
    (1,"p5.m1","available","ice"), (10,"p13","available","water"),
    (10,"p3","unknown",None), (5158,"p6","unknown",None),
    (685713,"p2","unknown",None), (278,"p7","inapplicable",None),
):
    row = at(host,radius=8,data=json.dumps(dict(id="star",seed=seed)).encode())
    assert row["bodies.interface-material"]["status"] == status, row["bodies.interface-material"]
    assert row["bodies.interface-material"]["value"] == material
    assert row["bodies.interface-phase"]["value"] == ("solid" if material else None)
    assert row["bodies.liquid-depth"]["status"] == ("inapplicable" if material else status)
    expected = row["bodies.site-grade"]["status"] if material else status
    for key in loads:
        assert row[key]["status"] == expected and row[key]["value"] is None
moon = at("p5.m1",radius=26582,data=b'{"id":"star","seed":1}')
check_bank(moon)
check_loads(moon, .134319)
with TemporaryDirectory() as tmp:
    probe = Path(tmp)/"probe"
    probe.write_bytes((here/"terrain_fixture.py").read_bytes())
    probe.chmod(0o700)
    partial = at("p12",radius=100,probe=probe)
    assert partial["bodies.site-grade"]["status"] == "available"
    missing(partial, "missing")


def seam(probe, lon, lat=45, mode="", profiles=(land,), radius=4):
    # At 45 N, 180 E the date line meets the +Y / -Z cube edge.
    site = dict(anchor, parent="p3", latitude=lat, longitude=lon, height=0)
    catalogue = b'{"id":"star","seed":5158}\n' + json.dumps(site).encode()
    return run(*profiles, "site", 0, 0, 0, 0, radius, "--resolution=2", "p3",
               data=catalogue, probe=probe, mode=mode)


def compare_seam(probe):
    east, west = (seam(probe, lon) for lon in (180, -180))
    a, b = (answer["targets"][0] for answer in (east, west))
    for answer, lon in ((east, 180), (west, -180)):
        assert answer["anchor"]["longitudeDeg"] == lon
        grid = answer["targets"][0]["bodies.landscape-spacing"]["grid"]
        assert grid["side"] == 5 and grid["order"] == "east then north from southwest"
        # An independently measured footprint hits the ends of both axes.
        for point, index in zip(answer["shoreline"]["points"], (12,14,10,22,2), strict=True):
            assert math.isclose(point["groundM"], grid["groundM"][index], abs_tol=1e-5)
    for x,y in ((a["bodies.landscape-spacing"]["grid"]["groundM"], b["bodies.landscape-spacing"]["grid"]["groundM"]),
                (a["bodies.horizon"]["value"], b["bodies.horizon"]["value"])):
        assert all(math.isclose(i,j,abs_tol=1e-6) for i,j in zip(x,y,strict=True))
    assert a["bodies.catchment-area"]["route"] == b["bodies.catchment-area"]["route"]
    assert a["bodies.drain-outlet"]["value"] == b["bodies.drain-outlet"]["value"]
    for field in ("sky-view","slope-incidence","slope-downhill","slope-normal"):
        assert math.isclose(a["bodies."+field]["value"], b["bodies."+field]["value"], abs_tol=1e-7)
    return east


with TemporaryDirectory() as tmp:
    # Use a spherical destination formula independent of the sampler's basis
    # vectors. The probe sees only the requested coordinates and the filter.
    probe = Path(tmp)/"plates"
    probe.write_text("""#!/usr/bin/env python3
import json, math, os, sys
mode = os.environ["PROBE_RESULT"]
if sys.argv[1:] == ["--forms"]:
    versions = {"old":["2"], "mixed":["1",1]}.get(mode, ["2","1"])
    print(json.dumps({"ray.terrain": {"point":["1"],"footprint":["1"],"footprints":versions}}))
    sys.exit()
_, flag, terrain, *coords, radius, cell = sys.argv
assert terrain == "1-plates-sea0.5" and float(cell) == 2
base = dict(provider="ray.terrain", revision=1, terrain=terrain, referenceRadiusM=6371000,
            seaFraction=.5, radiusM=float(radius), cellM=float(cell))
def footprint(lat, lon):
    points = []
    phi, arc = math.radians(lat), float(radius)/6371000
    for name, bearing in (("center",None),("east",90),("west",-90),("north",0),("south",180)):
        a, b = lat, lon
        if bearing is not None:
            t = math.radians(bearing)
            v = math.sin(phi)*math.cos(arc) + math.cos(phi)*math.sin(arc)*math.cos(t)
            a = math.degrees(math.asin(v))
            dl = math.atan2(math.sin(t)*math.sin(arc)*math.cos(phi), math.cos(arc)-math.sin(phi)*v)
            b = math.remainder(lon+math.degrees(dl),360)
        z = round(10+10000*(a-45)+5000*math.remainder(b-180,360),7)
        if mode in ("bowl","wet","shelf"):
            centre = abs(a-45) < 1e-6 and abs(math.remainder(b-180,360)) < 1e-6
            z = {"bowl":2,"wet":0,"shelf":-2}[mode] if centre else 10
        if mode == "deep": z = -2
        if mode == "flat": z = 10
        if mode == "dip":
            # The middle step drops below the first. The outer ridge is disconnected.
            step = round(abs(a-45)*math.pi/180*6371000/2)
            z = [10,11,9,14,15][min(4,step)]
        if mode == "opposed":
            east = math.remainder(b-180,360)
            z = 8 if east > 1e-6 else 4 if east < -1e-6 else 5
        points.append(dict(base, name=name, latitudeDeg=a, longitudeDeg=b, radiusM=0,
                           seaLevelM=0, groundM=z, seaCovered=z<=0, depthM=max(0,-z)))
    return dict(base, latitudeDeg=lat, longitudeDeg=lon, points=points)
if flag == "--footprint":
    print(json.dumps(footprint(*map(float,coords))))
else:
    assert flag == "--footprints" and not coords
    sites = json.load(sys.stdin)
    assert 1 <= len(sites) <= 1024
    with open(sys.argv[0]+".batch","a") as log: print(json.dumps(sites),file=log)
    rows = [footprint(*site) for site in sites]
    if mode == "short": rows.pop()
    if mode == "reversed": rows.reverse()
    if mode == "filter": rows[-1]["cellM"] += 1
    if mode == "depth": rows[-1]["points"][-1]["depthM"] += 1
    if mode == "centre": rows[len(rows)//2]["points"][0]["groundM"] += 1
    if mode == "east": rows[14]["points"][0]["groundM"] += 10
    if mode == "radius": rows[-1]["points"][0].update(groundM=-6371000,depthM=6371000,seaCovered=True)
    if mode == "datum":
        for point in rows[-1]["points"]: point["seaLevelM"] -= 1
    print(json.dumps(rows))
""")
    probe.chmod(0o700)
    requests = probe.with_suffix(".batch")
    extensions = {e["name"]: e["requires"] for e in run(land,"--schema",probe=probe)["extensions"]}
    for kind in ("planet", "moon"):
        assert any(r.get("kind") == kind and r["name"] == "gravity" and r["unit"] == "m/s2"
                   for r in extensions["bodies.surface.slope-load"])
    for suffix in ("landscape","drainage","exposure","liquid","slope-load","bank-profile"):
        needs = extensions["bodies.surface."+suffix]
        assert any(r["kind"] == "ray.terrain" and r["name"] == "footprints" and r["fields"] == ["1"]
                   for r in needs)
    ordinary = seam(probe, 180, profiles=())
    for mode in ("old","mixed"):
        answer = seam(probe, 180, mode=mode)
        assert answer["shoreline"] == ordinary["shoreline"]
        missing(answer["targets"][0], "missing")
        assert answer["targets"][0]["bodies.liquid-depth"]["status"] == "missing"
    assert not requests.exists()
    measured = compare_seam(probe)
    land_row = measured["targets"][0]
    for key in (profile, rise):
        assert land_row[key]["status"] == "unsupported" and land_row[key]["value"] is None
    assert land_row["bodies.interface-material"]["value"] == "mineral"
    assert land_row["bodies.interface-material"]["resolutionM"] == 2
    assert land_row["bodies.interface-phase"]["value"] == "solid"
    assert land_row["bodies.substrate-material"]["status"] == "unknown"
    assert measured["shoreline"] == ordinary["shoreline"]
    assert all(measured["targets"][0][k] == v for k,v in ordinary["targets"][0].items())
    # A capped 31 by 31 survey uses one batch, even for the largest grid.
    wide = seam(probe, 180, radius=60)["targets"][0]
    check_bank(wide)
    large = wide["bodies.landscape-spacing"]
    assert large["value"] == 4 and large["resolutionM"] == 2 and large["grid"]["side"] == 31
    east, west, full = map(json.loads,requests.read_text().splitlines())
    assert len(full) == 31**2
    for mode, expected in (("flat",0), ("dip",1)):
        row = seam(probe, 180, radius=8, mode=mode)["targets"][0]
        check_bank(row)
        assert row[rise]["value"] == expected
    for sites in (east, west):
        assert len(sites) == 25 and sites[10][1] > 179 and sites[14][1] < -179
        for i, (a,b) in enumerate(sites):
            lat, lon = math.radians(a), math.radians(b)
            x, y, z = math.cos(lat)*math.sin(lon), math.sin(lat), math.cos(lat)*math.cos(lon)
            assert abs(-6371000*x - 2*(i%5-2)) < 1e-5
            assert abs(6371000*(y+z)/math.sqrt(2) - 2*(i//5-2)) < 1e-5
    for mode, why in (("short","Incomplete terrain batch"), ("reversed","location"),
                      ("filter","filter"), ("depth","height and coverage"),
                      ("centre","survey"), ("datum","sea levels disagree"),
                      ("east","survey"), ("radius","height")):
        failed = seam(probe, 180, mode=mode)
        assert failed["shoreline"] == ordinary["shoreline"]
        target = failed["targets"][0]
        missing(target,"unknown")
        assert target["bodies.regolith-rooting"]["status"] == "unknown"
        assert target[depth]["status"] == "unknown" and target[depth]["uncertainty"] is None
        assert target["bodies.liquid-depth"]["status"] == "unknown"
        assert why in target["bodies.landscape-spacing"]["none"], mode
        assert "grid" not in target["bodies.landscape-spacing"] and "route" not in target["bodies.catchment-area"]

    # Same anchor, filter and epoch. At radius 4 both edges saturate,
    # at 16 neither does. The first bound comes from an interior maximum.
    for radius, value, bound in ((4,.5,1/12), (16,.5625,.0625)):
        row = seam(probe, 180, mode="opposed", radius=radius)["targets"][0]
        estimate = row[depth]
        for field in ("revision", "method", "unit"):
            assert estimate[field] == rule[field]
        assert estimate["resolutionM"] == 2*radius and estimate["value"] == value
        assert math.isclose(estimate["uncertainty"], bound, rel_tol=1e-14)
        for key in ("regolith-in", "regolith-out", "regolith-rooting"):
            sibling = row["bodies."+key]
            assert sibling["revision"] == "1" and sibling["uncertainty"] is None

    # Only the centre is below the rim. A 2 m square cell with 8 m to
    # spill stores 32 cubic metres geometrically. Sea level removes support.
    volume = "bodies.depression-volume"
    assert measured["targets"][0][volume]["value"] == 0
    bowl = seam(probe, 180, mode="bowl")["targets"][0]
    check_loads(bowl,12.2659)
    assert bowl[loads[0]]["value"] == 0
    assert bowl["bodies.regolith-depth"]["value"] == 1
    assert bowl["bodies.regolith-depth"]["resolutionM"] == 8
    assert bowl[depth]["uncertainty"] == .5
    assert bowl["bodies.regolith-in"]["value"] == .5 and bowl["bodies.regolith-out"]["value"] == 0
    assert bowl["bodies.regolith-rooting"]["value"] == 1
    assert bowl["bodies.spill-depth"]["value"] == 8
    assert bowl[volume]["status"] == "available" and bowl[volume]["unit"] == "m3"
    assert bowl[volume]["value"] == 32 and bowl[volume]["resolutionM"] == 2
    wet = seam(probe, 180, mode="wet")["targets"][0]
    for key in (profile, rise):
        assert wet[key]["status"] == "inapplicable" and wet[key]["value"] is None
    assert all(wet[key]["status"] == "inapplicable" for key in loads)
    assert wet["bodies.regolith-depth"]["value"] == .5
    assert wet["bodies.regolith-rooting"]["status"] == "inapplicable"
    assert wet["bodies.regolith-rooting"]["uncertainty"] is None
    assert wet["bodies.interface-material"]["value"] == "water"
    assert wet["bodies.interface-phase"]["value"] == "liquid"
    assert wet["bodies.landscape-spacing"]["status"] == "available"
    assert wet[volume]["status"] == "inapplicable" and wet[volume]["value"] is None
    assert wet[volume]["none"] == wet["bodies.catchment-area"]["none"]
    assert wet["bodies.liquid-depth"]["value"] == 0
    assert wet["bodies.liquid-reach"]["status"] == "inapplicable"

    for mode, distance, edge in (("shelf",1/3,0),("deep",4,1)):
        shelf = seam(probe, 180, mode=mode)["targets"][0]
        assert shelf["bodies.regolith-depth"]["value"] == (.5 if mode == "shelf" else 0)
        assert shelf[depth]["uncertainty"] == (.5 if mode == "shelf" else 0)
        assert shelf["bodies.regolith-rooting"]["status"] == "inapplicable"
        assert shelf["bodies.liquid-depth"]["value"] == 2
        assert shelf["bodies.liquid-depth"]["resolutionM"] == 2
        assert shelf["bodies.bed-grade"]["value"] == 0
        assert shelf["bodies.bed-grade"]["resolutionM"] == 4
        assert shelf["bodies.bed-parent"]["value"] == "mineral"
        assert shelf["bodies.substrate-material"]["status"] == "unknown"
        assert shelf["bodies.liquid-edge"]["value"] == [edge]*8
        reaches = shelf["bodies.liquid-reach"]["value"]
        assert len(reaches) == 8
        assert all(math.isclose(d, distance*(math.sqrt(2) if i%2 else 1))
                   for i,d in enumerate(reaches))
        replay = seam(probe, -180, mode=mode, profiles=(life,land) if enabled=="1" else (land,))["targets"][0]
        for key in ("liquid-depth","liquid-reach","liquid-edge","bed-grade","bed-parent"):
            assert replay["bodies."+key] == shelf["bodies."+key]

if ray:
    real = Path(ray[0]).resolve()
    compare_seam(real)
    east, west = (seam(real, lon, radius=8)["targets"][0] for lon in (180, -180))
    check_bank(east)
    check_bank(west)
    assert math.isclose(east[rise]["value"], west[rise]["value"], abs_tol=1e-7)
    assert all(math.isclose(a,b,abs_tol=1e-6)
               for a,b in zip(east[profile]["value"],west[profile]["value"],strict=True))
    wet = seam(real, 180, lat=-45)["targets"][0]
    assert wet["bodies.landscape-spacing"]["status"] == "available"
    for key in ("sky-view","catchment-area","slope-incidence","depression-volume"):
        assert wet["bodies."+key]["status"] == "inapplicable"
