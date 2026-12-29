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


def visit(*args, capabilities=forms, body="p4", data=catalog, folder=scenes, resources=""):
    result = subprocess.check_output(
        [looks, "--scenes", folder, "--maps", cache, "--plate", "unused", "--ray-forms", capabilities, body, *args],
        input=data, env=dict(os.environ, SPLATIVERSE_RESOURCES=resources), timeout=10)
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

# Complete oceans need neither a relief grid nor a shoreline estimate.
ocean_forms = ("planet ground sea sea-full radius radius-sea-full bare air cover-zero gas\n"
               "material liquid density tension ior\nsun toward\nlocal-solid box\nsurface-gravity\n"
               "sea-wind at offset toward speed\ndistant light\nfar-lights\nepoch")
wind = [arg for key in ("latitude", "longitude", "toward", "speed") for arg in ("--set", "p1.wind-" + key + "=0")]
ocean = subprocess.check_output([system, "66", "--with", "climate", *wind])
rows = list(map(json.loads, ocean.splitlines()))
host = next(row for row in rows if row.get("id") == "p1")
requested = host["radius"]["value"] * earth
datum = round(requested)
terrain = f"1-plates-sea1-r{datum}"


def at_sea(*args, capabilities=ocean_forms, **changes):
    data = "\n".join(json.dumps(dict(r, **changes) if r is host else r) for r in rows).encode()
    return visit(*args, capabilities=capabilities, data=data, body="p1", resources=cache)


def sea_cameras(scene, datum):
    found = set()
    for name, at, target in re.findall(r"\(viewpoint (\w+) \(at ([^)]+)\) \(target ([^)]+)\)", scene):
        found.add(name)
        eye, to = numbers(at), numbers(target)
        eye[1] += datum
        to[1] += datum
        orbit = name in ("orbit", "there")
        assert abs(math.hypot(*eye) - datum - (5000000 if orbit else 3)) < .02
        if orbit:
            delta = [t-a for t, a in zip(to, eye)]
            inward = -sum(a*b for a, b in zip(eye, delta)) / math.hypot(*delta)
            assert inward > 0 and math.hypot(*eye)**2 - inward**2 < datum*datum
        if name == "there":
            assert abs(math.degrees(math.asin(-eye[2]/math.hypot(*eye))) - 12) < 1e-5
            assert abs(math.degrees(math.atan2(eye[0], eye[1])) + 34) < 1e-5
    assert {"orbit", "there", "surface", "night"} <= found


with tempfile.TemporaryDirectory() as cache:
    schema = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", ocean_forms]))
    adapter, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.sea-radius"]
    cap, = [r for r in adapter["requires"] if r["type"] == "capability"]
    assert set(cap["fields"]) == {"sea", "sea-full", "radius", "radius-sea-full", "bare", "air", "cover-zero"}
    view = at_sea("--at", "12,-34,orbit", "--epoch", "0")
    assert view["ground"] == view["stand"]["planet"] == terrain
    assert view["terrain"] == dict(radiusExplicit=True, referenceRadiusM=datum, radiusM=requested, continuousSea=True)
    scene = view["scene"]
    assert f"(radius {datum})" in scene and "(sea 1 sea-medium)" in scene and "(bare " in scene
    assert f'(gas (height {host["gas-height"]["value"]})' in scene and "(cover 0)" in scene
    assert "(sea-wind " in scene and "(speed 0)" in scene and f'(surface-gravity {host["gravity"]["value"]})' in scene
    assert any("absorption is unknown" in note for note in view["said"])
    sea_cameras(scene, datum)

    for missing in ("radius", "radius-sea-full", "bare", "cover-zero", "gas", "toward"):
        subset = ocean_forms.replace(" " + missing + " ", " ").replace(" " + missing + "\n", "\n")
        assert "terrain" not in at_sea(capabilities=subset)
    for changes in ({"radius": {"value": 1, "unit": "m"}}, {"cloud": {"value": .2}},
                    {"sea": {"value": .999}}, {"sea-phase": {"value": "solid"}},
                    {"gas-height": {"value": None, "unit": "m"}}):
        assert "terrain" not in at_sea(**changes)
    # Unsupported curvature preserves the selected optical model.
    shallow = {"radius": {"value": 150000 / earth, "unit": "earth"}}
    fallback = at_sea(**shallow)
    assert "terrain" not in fallback and "(gas " in fallback["scene"]
    assert any("50 scale heights" in text for text in fallback["said"])
    vacuum = dict(shallow, air={"value": "lost"}, pressure={"value": 0, "unit": "bar"})
    plain = at_sea(**vacuum)
    assert plain["ground"].endswith("-r150000") and "(air 0)" in plain["scene"] and "(cover 0)" in plain["scene"]
    vacuum["pressure"]["value"] = 1
    assert "terrain" not in at_sea(**vacuum)

    # A placement is written against one projection. Its local axes are
    # east, up and south even when the host has a different radius.
    assets = Path(cache) / "assemblies"
    placements = Path(cache) / "placements/66"
    assets.mkdir()
    placements.mkdir(parents=True)
    asset = dict(file="sample.inc", eye=[0, 1, 2], target=[0, 0, 0], focalLength=30)
    (assets/"catalog.json").write_text(json.dumps({"sample": asset}))
    (assets/"sample.inc").write_text("(local-solid hull (box (half .3 .06 .3)) (density 917) (at $anchor-x $anchor-y $anchor-z) white)")
    node = dict(id="hull", kind="scene", parent="p1", asset="sample", latitude=.01, longitude=.02, height=.25)
    (placements/(terrain+".jsonl")).write_text(json.dumps(node))
    quick = at_sea("--quick")
    assert quick["ground"] == terrain and "hull" in quick["places"]
    assert "hull" not in at_sea("--quick", capabilities=ocean_forms.replace("local-solid box", ""))["places"]
    assert "hull" not in at_sea("--quick", capabilities=ocean_forms.replace(" radius-sea-full", ""))["places"]
    placed = at_sea("--place", "hull")
    x, y, z = map(float, re.findall(r"\(let anchor-[xyz] ([^)]+)\)", placed["scene"]))
    assert x > 0 and z < 0 and abs(math.hypot(x, y + datum, z) - datum - .25) < .00002


# Radius support for liquid and frozen seas can ship independently.
ice_forms = ocean_forms.replace("radius-sea-full", "radius-sea-ice ice solid-facets")
frozen = list(map(json.loads, subprocess.check_output([system, "10", "--with", "climate"]).splitlines()))


def at_ice(*args, capabilities=ice_forms, **changes):
    data = "\n".join(json.dumps(dict(r, **changes) if r.get("id") == "p13" else r) for r in frozen).encode()
    return visit(*args, capabilities=capabilities, data=data, body="p13")


with tempfile.TemporaryDirectory() as cache:
    schema = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", ice_forms]))
    adapter, = [e for e in schema["extensions"] if e["name"] == "bodies.surface.ice-radius"]
    cap, = [r for r in adapter["requires"] if r["type"] == "capability"]
    assert set(cap["fields"]) == {"sea", "sea-full", "radius", "radius-sea-ice", "bare", "ice", "air", "cover-zero"}
    assert "terrain" not in at_sea(capabilities=ice_forms)
    view = at_ice("--at", "12,-34,orbit", "--epoch", "0")
    assert view["ground"] == view["stand"]["planet"] == at_ice("--quick")["ground"] == "1-plates-sea1-r2949805"
    assert view["terrain"] == dict(radiusExplicit=True, referenceRadiusM=2949805, radiusM=2949804.855, continuousSea=True)
    scene = view["scene"]
    sea_cameras(scene, 2949805)
    assert all(term in scene for term in ("(radius 2949805)", "(sea 1 water)", "(bare ", "(ice ",
                                          "(solid-facets 1.309 0.015)", "(gas ", "(cover 0)"))
    assert "(sea-wind " not in scene and any("Cloud cover is unavailable" in note for note in view["said"])
    diffuse = at_ice(capabilities=ice_forms.replace(" solid-facets", ""))
    assert diffuse["terrain"] == view["terrain"] and "(solid-facets " not in diffuse["scene"]
    old_ice = at_ice("--at", "12,-34,orbit", capabilities=ice_forms.replace("radius-sea-ice", "radius-sea-full"))
    assert old_ice["stand"]["planet"] == "1-plates-sea1" and "terrain" not in old_ice
    planet = re.search(r"^\(planet .*", old_ice["scene"], re.M)[0]
    assert "(solid-facets 1.309 0.015)" in planet and "(radius " not in planet
    for field in cap["fields"] + ["gas", "toward"]:
        subset = re.sub(r" " + field + r"(?=\s)", "", ice_forms)
        assert "terrain" not in at_ice(capabilities=subset)
    for changes in ({"sea": {"value": .999}}, {"sea-phase": {"value": "liquid"}},
                    {"cloud": {"value": .2}}, {"gas-height": {"value": None, "unit": "m"}},
                    {"radius": {"value": 150000 / earth, "unit": "earth"}}):
        assert "terrain" not in at_ice(**changes)
    vacuum = at_ice(air={"value": "lost"}, pressure={"value": 0, "unit": "bar"})
    assert vacuum["terrain"] == view["terrain"] and "(air 0)" in vacuum["scene"] and "(cover 0)" in vacuum["scene"]
