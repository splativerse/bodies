"""Compare the dry graph survey with the unscaled terrain source."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sample, system, regions = sys.argv[1:]
here = Path(__file__).resolve().parent
kept = (here.parent / "system/kept-190.jsonl").read_bytes()


def run(*args, world=b"", probe=""):
    env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE=str(probe), PROBE_RESULT="")
    return subprocess.check_output(args, input=world, env=env, timeout=5)


schema = json.loads(run(sample, "--schema"))
extension, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.landform"]
needs = {(r["kind"], r["name"], r["unit"]) for r in extension["requires"]}
assert ("star", "age", "Gyr") in needs
for kind in ("planet", "moon"):
    for name, unit in (("radius", "earth"), ("gravity", "m/s2"), ("balance", "K"),
                       ("ground", ""), ("sea", ""), ("class", ""), ("air", ""), ("ice", "")):
        assert (kind, name, unit) in needs


def survey(host, world, radius, width=2, probe="", seconds=-10):
    data = json.loads(run(sample, host, "0", "0", "1", str(seconds), str(radius),
                          f"--resolution={width}", "--reality=dry", "--revision=1",
                          host, world=world, probe=probe))
    assert "shoreline" not in data
    return {key.removeprefix("bodies.site-"): value for key, value in data["targets"][0].items()
            if key.startswith("bodies.site-")}


def compare(host, world, probe):
    def terrain(lat, lon):
        return json.loads(run(regions, host, "--terrain-at", str(lat), str(lon), world=world))

    point = terrain(0, 0)
    spacing = point["terrain"]["radiusM"] * math.radians(.5)
    small = survey(host, world, 8)
    assert len(small) == 7
    for name, obs in small.items():
        assert math.isclose(obs["resolutionM"], spacing) and "dry-v1" in obs["validity"]
        if name == "elevation":
            assert obs["status"] == "available"
        else:
            assert obs["status"] == "unsupported" and obs["value"] is None and obs["none"]

    # At +Z, one degree along each great circle lands on a known meridian
    # or the equator. Regions rounds point heights to float32 for export.
    radius = 2 * spacing
    broad = survey(host, world, radius)
    assert broad == survey(host, world, radius, probe=probe, seconds=10)
    assert broad["elevation"] == small["elevation"]
    z = point["heightM"]
    e, w, n, s = [terrain(a, b)["heightM"] for a, b in ((0, 1), (0, -1), (1, 0), (-1, 0))]
    dx, dy = (e-w)/(2*radius), (n-s)/(2*radius)
    expected = {"elevation": z, "grade-east": dx, "grade-north": dy,
                "grade": math.hypot(dx, dy), "aspect": math.degrees(math.atan2(-dx, -dy)) % 360,
                "curvature": (e+w+n+s-4*z)/radius**2, "relief": max(z,e,w,n,s)-min(z,e,w,n,s)}
    for key, value in expected.items():
        obs = broad[key]
        assert obs["status"] == "available" and obs["method"] and obs["validity"]
        assert math.isclose(obs["resolutionM"], spacing if key == "elevation" else 2*radius)
        assert math.isclose(obs["value"], value, rel_tol=2e-5), (host, key, obs, value)
    coarse = survey(host, world, radius, width=2*spacing)
    assert all(obs["status"] == "unsupported" for obs in coarse.values())


with TemporaryDirectory() as folder:
    probe = Path(folder) / "probe"
    probe.write_bytes((here / "terrain_fixture.py").read_bytes())
    probe.chmod(0o700)
    world = run(system, "-", "--with", "climate", world=kept)
    compare("p5", world, probe)
    compare("p4.m1", world, probe)
    compare("p4", run(system, "109", "--with", "climate"), probe)

for edit in ("ice=none", "gravity=none", "sea=none"):
    world = run(system, "-", "--with", "climate", "--set", "p5."+edit, world=kept)
    assert all(v["status"] == "unknown" for v in survey("p5", world, 30000).values())
for seed, host in (("10", "p13"), ("278", "p7")):
    world = run(system, seed, "--with", "climate")
    assert all(v["status"] == "inapplicable" for v in survey(host, world, 8).values())
