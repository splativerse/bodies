"""The paused view, Spatial position and physical sample all see one instant."""
import json
import math
from pathlib import Path
import re
import subprocess
import sys

sample, system, looks = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
kept = (root / "system/kept-190.jsonl").read_bytes()
world = subprocess.check_output([system, "-", "--with", "climate", "--with", "places"], input=kept)
rows = {r["id"]:r for r in map(json.loads, world.splitlines()) if "id" in r}
forms = "planet bare ice air ground\nsun toward\ndistant light focus track\nfar-lights"


def view(seconds, *options, body="p12", source=world, capabilities=forms+"\nepoch", error=None):
    command = [looks, "--scenes", root / "looks/scenes", "--ray-forms", capabilities, *options, body]
    if seconds is not None:
        command += ["--epoch", str(seconds)]
    result = subprocess.run(command, input=source, capture_output=True, timeout=10)
    if error:
        assert result.returncode and error in result.stderr.decode(), result.stderr
        return
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)


def offset(seconds, origin, destination):
    data = subprocess.check_output([sample, origin, "0", "0", "0", str(seconds), "0", destination], input=world)
    return json.loads(data)["targets"][0]["bodies.offset"]["value"]


assert "epochSeconds" not in view(None, "--quick")
quarter = rows["p12"]["day"]["value"] * 900
for seconds, body in [(0, "p12"), (quarter, "p12"), (-12345.125, "p4.m1")]:
    quick = view(seconds, "--quick", body=body)
    anchor = rows[body]["parent"]
    place = quick["place"]
    assert place["unit"] == "au" and place["origin"] == "follows"
    absolute = offset(seconds, "star", body)
    if anchor != "star":
        absolute = [a-b for a,b in zip(absolute,offset(seconds,"star",anchor))]
    assert math.dist([x * 149597870700. for x in place["value"]], absolute) < .001
    sun = offset(seconds, body, "star")
    direction = [x / math.hypot(*sun) for x in sun]
    for place in ("night", "orbit", "globe"):
        full = view(seconds, "--place", place, body=body)
        assert full["epochBound"] and full["epochSeconds"] == quick["epochSeconds"] == seconds
        assert full["place"] == quick["place"]
        line = full["scene"].splitlines()[0]
        assert float(re.fullmatch(r"\(epoch ([-.0-9]+)\)", line)[1]) == seconds
        for result in (quick, full):
            light, = result["illumination"]
            assert math.dist(light["toward"], direction) < 1e-11 and light["epochSeconds"] == seconds
            assert light["temperatureK"] == rows["star"]["temperature"]["value"]
            assert math.isclose(light["irradianceWm2"], 1361 * rows["star"]["luminosity"]["value"] /
                                (math.hypot(*sun) / 149597870700.)**2)
        if place != "globe":
            raw = re.search(r"\(sun \(toward ([^)]+)\)", full["scene"])[1]
            assert math.dist(list(map(float,raw.split())), direction) < 1e-8

assert math.dist(view(0, "--quick")["illumination"][0]["toward"],
                 view(quarter, "--quick")["illumination"][0]["toward"]) > 1
legacy = view(0, capabilities=forms)
assert not legacy["epochBound"] and "(epoch " not in legacy["scene"]
assert view(1e-7)["scene"].startswith("(epoch 0.0000001)")
passage = json.loads(subprocess.check_output([looks,"--crossing","190","s16-1","--epoch=-1.5","--ray-forms","epoch"]))
assert passage["epochSeconds"] == -1.5 and passage["scene"].startswith("(epoch -1.5)")
# A synthetic secondary is an adapter input only. It can be inspected but
# this renderer accepts a single primary in local scenes.
other = dict(rows["star"], id="companion", parent="star",
             **{key:rows["p4"][key] for key in ("orbit","eccentricity","inclination","period")})
two = view(quarter,source=world + b"\n" + json.dumps(other).encode())
assert [source["id"] for source in two["illumination"]] == ["star","companion"]
assert two["illumination"][0]["toward"] != two["illumination"][1]["toward"]
assert any("only the primary" in note for note in two["said"])
for bad in ("nan", "inf", 1e12+1):
    view(bad, "--quick", error="finite seconds")
for field, message in [("period", "period in day"), ("day", "day in hour"), ("place", "stated frame")]:
    changed = dict(rows["p12"], **{field:{"origin":"stated","value":None}})
    data = "\n".join(json.dumps(changed if r["id"]=="p12" else r) for r in rows.values())
    view(1, "--quick", source=data.encode(), error=message)


# The published basis must be the one that actually orients the sphere in
# Ray, including decimal rounding in the scene. Its inverse maps the scene
# light back to the independent geographic illumination sample.
giant = subprocess.check_output([system, "334", "--with", "climate", "--with", "places"])
catalog = [row for row in map(json.loads, giant.splitlines()) if "id" in row]
host = next(row for row in catalog if row["id"] == "p3")


def focus(seconds, **kwargs):
    return view(seconds, "--place", "orbit", source=giant, body="p3", **kwargs)


def vector(line, field):
    return list(map(float, re.search(r"\(" + field + r" ([^)]+)\)", line)[1].split()))


def dot(a, b):
    return sum(x*y for x, y in zip(a, b, strict=True))


def cross(a, b):
    return [a[i-2]*b[i-1]-a[i-1]*b[i-2] for i in range(3)]


capability = (forms + "\nepoch").replace("focus track", "focus track epoch-focus")
# With zero obliquity the Sun is on the equator. Tiny signed roundoff
# must not flip the chosen hemisphere or swap symmetric camera angles.
assert host["tilt"]["value"] == 0
previous = None
for t in (0, -30.021738, -60.02661, -120.051534, -150.12115848):
    current = view(t, "--quick", source=giant, body="p3", capabilities=capability)["previewFocus"]
    if previous:
        for a, b in ((previous, current), (previous["reference"], current["reference"])):
            assert max(math.dist(x, y) for x, y in zip(a["axes"], b["axes"], strict=True)) < .01, t
    previous = current

for seconds in (0, host["day"]["value"] * 900, -12345.125):
    result = focus(seconds)
    records = result["render"]
    assert [name for name in records if "focusFrame" in records[name]] == ["p3"]
    frame = records["p3"]["focusFrame"]
    offer = view(seconds, "--quick", source=giant, body="p3", capabilities=capability)
    live = focus(seconds, capabilities=capability)
    preview = offer["previewFocus"]
    assert preview == live["render"]["p3"]["focusFrame"] and "scene" not in offer
    assert all(preview[key] == value for key, value in frame.items())
    line = live["scene"].split('(distant "p3" ', 1)[1].split('(light ', 1)[1].splitlines()[0]
    assert preview["lightTowardWorld"] == vector(line, "toward")
    assert preview["lightStrength"] == vector(line, "strength")[0]
    assert "previewFocus" not in view(seconds, "--quick", source=giant, body="p3")
    assert frame["id"] == "p3" and frame["epochSeconds"] == seconds
    sphere = next(line for line in result["scene"].splitlines() if line.startswith('(distant "p3" '))
    assert frame["center"] == vector(sphere, "at")
    assert frame["axis"] == vector(sphere, "axis")
    for key, field in (("turnDeg", "turn"), ("metresPerUnit", "focus"), ("radius", "r")):
        assert frame[key] == vector(sphere, field)[0]
    x, y, z = frame["axes"]
    assert math.dist(y, frame["axis"]) < 1e-9
    assert all(abs(math.hypot(*axis) - 1) < 1e-12 for axis in (x, y, z))
    assert math.dist(cross(x, y), z) < 1e-12
    sun = vector(result["scene"], "toward")
    # Turn is written to 0.0001 degrees.
    assert math.dist([dot(axis, sun) for axis in (x, y, z)], result["illumination"][0]["toward"]) < 1e-6

for result in (focus(None), focus(0, capabilities=forms),
               focus(0, capabilities=forms.replace(" ground", "") + "\nepoch"), view(0, "--place", "orbit")):
    assert all("focusFrame" not in record for record in result.get("render", {}).values())

# Resolve the physical centre independently through the sampled graph.
# Reference columns rotate system directions into Ray, including the final
# picture rotation. The geographic columns still follow the spinning body.
def reference(seconds, body, place="globe"):
    result = view(seconds, "--place", place, body=body, capabilities=capability)
    frame = result["render"][body]["focusFrame"]
    if place == "globe":
        offer = view(seconds, "--quick", "--preview-only", body, body=body, capabilities=capability)
        assert offer["previewFocus"] == frame
    ref = frame["reference"]
    assert ref["id"] == "system" and frame["epochSeconds"] == seconds
    assert math.dist(ref["originM"], offset(seconds, "star", body)) < .001
    x, y, z = ref["axes"]
    assert all(abs(math.hypot(*v) - 1) < 1e-12 for v in (x, y, z))
    assert math.dist(cross(x, y), z) < 1e-12
    sun = [dot(v, frame["lightTowardWorld"]) for v in (x, y, z)]
    assert math.dist(sun, [-x / math.hypot(*ref["originM"]) for x in ref["originM"]]) < 1e-8
    return frame, result["scene"]


start, _ = reference(0, "p12")
turned, _ = reference(quarter, "p12")
assert start["reference"]["originM"] != turned["reference"]["originM"]
assert math.dist([dot(v, start["axes"][0]) for v in start["reference"]["axes"]],
                 [dot(v, turned["axes"][2]) for v in turned["reference"]["axes"]]) < 2e-6
for body, other, place in (("p4.m1", "p4", "globe"), ("p4", "p4.m1", "moons")):
    seconds = -12345.125
    frame, scene = reference(seconds, body, place)
    ref = frame["reference"]
    delta = [x-y for x, y in zip(offset(seconds, "star", other), ref["originM"])]
    projected = [c + dot(row, delta) / frame["metresPerUnit"]
                 for c, row in zip(frame["center"], zip(*ref["axes"]))]
    sphere = next(line for line in scene.splitlines() if line.startswith(f'(distant "{other}" '))
    # Each scene centre is rounded separately to the nearest render unit.
    assert max(abs(x-y) for x, y in zip(projected, vector(sphere, "at"))) <= 1.01

# A binary uses a moving primary, even for a moon orbiting one of its planets.
binary = subprocess.check_output([system, "406", "--with", "companions", "--with", "climate", "--with", "places"])
def companion_frame(source):
    options = dict(source=source, body="p1.m1", capabilities=capability)
    frame = view(123, "--place", "globe", **options)["render"]["p1.m1"]["focusFrame"]
    assert frame == view(123, "--quick", **options)["previewFocus"]
    return frame["reference"]


assert companion_frame(binary)["id"] == "primary"
rejected = [json.loads(line) for line in binary.splitlines()]
next(row for row in rejected if row.get("id") == "s1")["room"] = {"value": None}
assert companion_frame("\n".join(map(json.dumps, rejected)).encode())["id"] == "system"

host.pop("day")
bad = "\n".join(map(json.dumps, catalog)).encode()
view(1, "--place", "orbit", source=bad, body="p3", error="day in hour")
