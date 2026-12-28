"""The terrain datum, every camera and the distant system use one projection."""
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

system, looks, scenes = sys.argv[1:]
forms = ("planet ground bare height-map radius air cover-zero thermal ice\nsun toward\n"
         "distant light track focus\nfar-lights\nsurface-gravity\nepoch")
legacy = forms.replace(" radius", "")
catalog = subprocess.check_output([system, "109", "--with", "climate"])
facts = {r["id"]: r for r in map(json.loads, catalog.splitlines()) if "id" in r}
earth = 6371000


def visit(*args, capabilities=forms, body="p4", data=catalog, folder=scenes):
    result = subprocess.check_output(
        [looks, "--scenes", folder, "--maps", cache, "--plate", "unused", "--ray-forms", capabilities, body, *args],
        input=data, env=dict(os.environ, SPLATIVERSE_RESOURCES=""), timeout=10)
    return json.loads(result)


def numbers(row):
    return [float(x) for x in row.split()]


def validate(view, body):
    meta = view["terrain"]
    r = round(facts[body]["radius"]["value"] * earth)
    token = f'1-map-{meta["id"]}-r{r}'
    assert meta["radiusExplicit"] and meta["referenceRadiusM"] == r
    assert view["ground"] == token and ("stand" not in view or view["stand"]["planet"] == token)
    scene = view["scene"]
    planet = re.search(r"^\(planet .*", scene, re.M)[0]
    assert all(term in planet for term in (f"(radius {r})", "(bare ", "(air 0)", "(cover 0)"))
    assert "(clear " not in scene
    assert f'(surface-gravity {facts[body]["gravity"]["value"]})' in scene
    found = set()
    for name, at, target in re.findall(r"\(viewpoint (\w+) \(at ([^)]+)\) \(target ([^)]+)\)", scene):
        found.add(name)
        eye, to = numbers(at), numbers(target)
        delta = [t-a for a, t in zip(eye, to)]
        eye[1] += r
        orbit = name == "orbit" or (name == "there" and "height" in view["stand"])
        assert abs(math.hypot(*eye) - r - (5000000 if orbit else 9000)) < .02
        if orbit:
            toward = -sum(a*b for a, b in zip(eye, delta)) / math.hypot(*delta)
            assert toward > 0 and math.hypot(*eye)**2 - toward**2 < r*r
        if name == "there":
            assert abs(math.degrees(math.asin(-eye[2]/math.hypot(*eye))) - view["stand"]["latitude"]) < 1e-5
            assert abs(math.degrees(math.atan2(eye[0], eye[1])) - view["stand"]["longitude"]) < 1e-5
    assert {"orbit", "surface", "night"} <= found
    assert ("there" in found) == ("stand" in view)


schema = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", forms]))
adapter, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.radius"]
cap, = [r for r in adapter["requires"] if r["type"] == "capability"]
assert set(cap["fields"]) == {"height-map", "bare", "air", "cover-zero", "radius"}
for field in cap["fields"]:
    partial = forms.replace(" " + field, "", 1)
    subset = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", partial]))
    assert adapter["name"] not in [e["name"] for e in subset["extensions"]]
assert {("moon", "radius", "earth"), ("planet", "radius", "earth")} <= {
    (r["kind"], r["name"], r["unit"]) for r in adapter["requires"]}

with tempfile.TemporaryDirectory() as cache:
    for body in ("p4", "p6.m1"):
        for args in (("--place", "orbit"), ("--at", "22,-133.55,orbit", "--epoch", "7500")):
            view = visit(*args, body=body)
            validate(view, body)
            old = visit(*args, body=body, capabilities=legacy)
            assert old["terrain"]["id"] == view["terrain"]["id"]
            assert not old["terrain"]["radiusExplicit"] and old["terrain"]["referenceRadiusM"] == earth
            assert old["ground"] == "1-map-" + old["terrain"]["id"]
            assert any("lacks support" in note for note in old["said"])
            # At either epoch the other worlds remain at their actual distances.
            pattern = r'\(distant "p8" \(at ([^)]+)\) \(r ([^)]+)\)'
            at, radius = re.search(pattern, view["scene"]).groups()
            proxy, _ = re.search(pattern, old["scene"]).groups()
            assert abs(float(radius) - facts["p8"]["radius"]["value"]*earth) <= .5
            assert abs(math.hypot(*numbers(proxy))*facts[body]["radius"]["value"] - math.hypot(*numbers(at))) < 2
    for name in ("home", "night", "surface"):
        validate(visit("--place", name), "p4")
    validate(visit("--at", "-55,112"), "p4")
    assert "terrain" not in visit("--place", "globe")
    for key, replacement in (("radius", {"value": 4, "unit":"earth"}), ("cloud", {"value": .1}),
                             ("pressure", {"value": 1, "unit":"bar"})):
        rows = [dict(row, **{key:replacement}) if id == "p4" else row for id, row in facts.items()]
        fallback = visit(data="\n".join(map(json.dumps, rows)).encode())
        assert not fallback["terrain"]["radiusExplicit"] and fallback["terrain"]["referenceRadiusM"] == earth
    scene = Path("planet/continents.scene")
    (Path(cache)/scene.parent).mkdir()
    (Path(cache)/scene).write_text((Path(scenes)/scene).read_text() + "\n(clear (box 0 0 1 1))\n")
    assert not visit(folder=cache)["terrain"]["radiusExplicit"]
