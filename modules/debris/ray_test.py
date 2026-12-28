"""Public CLI, physical controls and agreement with the orbit provider."""
import json
import math
from pathlib import Path
import subprocess
import sys

system, ray, looks = sys.argv[1:]
source = subprocess.check_output([system, "3"])
scenes = Path(__file__).resolve().parents[2] / "looks" / "scenes"
schema = json.loads(subprocess.check_output([ray, "--schema"]))
extensions = {r["name"]: r["requires"] for r in schema["extensions"]}
assert schema["query"]["provider"] == "bodies.debris.ray"
assert extensions["bodies.debris.ray"] == extensions["bodies.debris.sample"]
assert all(row["type"] == "property" for row in extensions["bodies.debris.ray"])


def measure(point, direction, limit=None, t=0, data=source, reject=False):
    args = [ray, "b2", "star", str(t), *map(str, point), *map(str, direction)]
    if limit is not None:
        args.append(str(limit))
    run = subprocess.run(args, input=data, capture_output=True, timeout=10)
    if reject:
        assert run.returncode and not run.stdout and run.stderr
        return
    assert run.returncode == 0, run.stderr
    return json.loads(run.stdout)


def orbit(t):
    args = [looks, "--quick", "--scenes", scenes, "--epoch", str(t), "b2"]
    return json.loads(subprocess.check_output(args, input=source))["debris"]


def alter(**facts):
    rows = list(map(json.loads, source.splitlines()))
    body = next(row for row in rows if row.get("id") == "b2")
    for k, v in facts.items():
        if v is None:
            del body[k]
        else:
            body[k]["value"] = v
    return b"\n".join(json.dumps(row).encode() for row in rows)


def close(x, y):
    assert math.isclose(x, y, rel_tol=1e-12), (x, y)


belt = orbit(0)
near, far, tau = (belt[k] for k in ("innerM", "outerM", "opticalDepth"))
mid = (near + far) / 2
normal = measure((mid, far, 0), (0, -4, 0))
h = normal["halfHeightM"]
close(h, math.hypot(near, far) * math.sqrt(3/math.pi) * math.radians(normal["meanInclinationDeg"]))
assert normal["direction"] == [0, -1, 0] and normal["normal"] == [0, 1, 0]
assert normal["status"] == "available" and normal["normalOpticalDepth"] == tau > 0
close(normal["pathM"], 2*h)
close(normal["opticalDepth"], tau)
assert normal["transmission"] == math.exp(-tau)
# Representatives move. The aggregate retains the reference plane and census.
assert orbit(-3600)["members"][0]["positionM"] != belt["members"][0]["positionM"]
close(measure((0, -far, mid), (0, 1, 0), t=-3600)["opticalDepth"], tau)
# An oblique ray enters and leaves through the caps before reaching either edge.
close(measure((mid, -2*h, 0), (3, 4, 0))["opticalDepth"], 1.25*tau)
# Crossing both sides, reversing, beginning inside, and ending in the gap.
across = measure((-2*far, 0, 0), (1, 0, 0))
assert across["intervalsM"] == [[far, 2*far-near], [2*far+near, 3*far]]
assert measure((2*far, 0, 0), (-2, 0, 0))["intervalsM"] == across["intervalsM"]
close(across["opticalDepth"], tau*(far-near)/h)
assert measure((mid, 0, 0), (1, 0, 0))["intervalsM"] == [[0, far-mid]]
assert measure((-far, 0, 0), (1, 0, 0), far)["intervalsM"] == [[0, far-near]]
close(measure((mid, 0, 0), (0, 1, 0), h/2)["opticalDepth"], tau/4)
# Inner edge, outer tangent, central hole, parallel above and behind, zero length.
close(measure((near, -h, 0), (0, 1, 0))["opticalDepth"], tau)
assert len(measure((-far, 0, near), (1, 0, 0))["intervalsM"]) == 1
for clear in (measure((-far, 0, far), (1, 0, 0)), measure((0, -far, 0), (0, 1, 0)),
              measure((mid, h, 0), (1, 0, 0)), measure((far, 0, 0), (1, 0, 0)),
              measure((mid, 0, 0), (1, 0, 0), 0)):
    assert clear["intervalsM"] == [] and clear["opticalDepth"] == 0 and clear["transmission"] == 1

for value in (0, 20):
    thin = measure((mid, 0, 0), (1, 0, 0), data=alter(inclination=value))
    assert thin["status"] == "unsupported" and thin["opticalDepth"] is None and thin["normalOpticalDepth"] == tau
empty = measure((mid, 0, 0), (1, 0, 0), data=alter(bodies=0, largest=500, inclination=0))
assert empty["opticalDepth"] == 0 and empty["pathM"] is None and empty["transmission"] == 1
missing = measure((mid, 0, 0), (1, 0, 0), data=alter(bodies=None))
assert missing["status"] == "unknown" and missing["opticalDepth"] is None and missing["none"]
assert measure((mid, 1e40, 0), (0, -1, 0))["status"] == "unsupported"
measure((mid, 0, 0), (0, 0, 0), reject=True)
measure((mid, 0, 0), (0, 1, 0), -1, reject=True)
measure((mid, 0, 0), (0, 1, 0), t=float("nan"), reject=True)
measure((mid, 0, 0), (0, 1, 0), data=source+source, reject=True)
