"""Same local name, different atmospheres. Exercise the generator and scene adapter together."""
import json
import os
import math
import re
import subprocess
import sys

system, looks, scenes = sys.argv[1:]
forms = "planet bare ice air\nsun toward\nsurface-gravity"


def scene(world, capabilities=forms, body="p2"):
    result = subprocess.check_output(
        [looks, body, "--at", "23.5,-45.5", "--scenes", scenes, "--ray-forms", capabilities],
        input=world, env=dict(os.environ, SPLATIVERSE_RESOURCES=""), timeout=10)
    return json.loads(result)


def generate(seed):
    world = subprocess.check_output([system, str(seed), "--with", "climate"], timeout=10)
    rows = [json.loads(line) for line in world.splitlines()]
    star, = [r for r in rows if r["kind"] == "star"]
    assert star["seed"] == seed
    planet, = [r for r in rows if r["id"] == "p2"]
    view = scene(world)
    assert view["id"] == planet["id"] and "surface" in view["places"]
    assert view["stand"]["latitude"] == 23.5 and view["stand"]["longitude"] == -45.5
    assert planet["gravity"]["unit"] == "m/s2"
    assert f"(surface-gravity {planet['gravity']['value']})" in view["scene"]
    assert planet["pressure"]["unit"] == "bar"
    return world, planet, view


first, cold, vacuum = generate(847291)
_, icy, atmosphere = generate(685713)
assert generate(847291) == (first, cold, vacuum)

assert cold["air"]["value"] == "frozen"
assert cold["pressure"]["value"] is None and cold["pressure"]["none"]
assert "(air 0)" in vacuum["scene"] and "(cover " not in vacuum["scene"]
assert any("frozen out" in note for note in vacuum["said"])

# Water can freeze while the atmosphere remains gaseous.
assert icy["water"]["value"] == "frozen" and icy["pressure"]["value"] > 0
assert "(air 0)" not in atmosphere["scene"]
assert any("caps the atmosphere" in note for note in atmosphere["said"])
assert icy["sea"]["value"] is None
assert any("Sea coverage is unknown" in note for note in atmosphere["said"])
assert not any("white all year" in note for note in atmosphere["said"])

fallback = scene(first, forms.replace(" air", ""))
assert "(air 0)" not in fallback["scene"]
assert any("stand-in" in note for note in fallback["said"])

# Thin air remains a gas even when the cloud model is unavailable.
raw, planet, thin = generate(2612097)
assert planet["cloud"]["value"] is None
def density(view):
    return float(re.search(r"\(air ([^)]+)\)", view["scene"])[1])


expected = planet["pressure"]["value"] * 9.80665 / (1.01325 * planet["gravity"]["value"])
assert math.isclose(density(thin), expected, rel_tol=1e-7)
assert "(cover 0)" not in thin["scene"]
clear_forms = forms.replace(" air", " air cover cover-zero")
clear = scene(raw, clear_forms)
assert density(clear) == density(thin) and "(cover 0)" in clear["scene"]
assert any("unavailable" in note for note in clear["said"])
rows = list(map(json.loads, raw.splitlines()))
target = next(b for b in rows if b["id"] == planet["id"])


def changed():
    return scene(b"\n".join(json.dumps(b).encode() for b in rows), clear_forms)


target["cloud"]["value"] = 0.36
assert "(cover 0.36)" in changed()["scene"]
target["pressure"]["value"] *= 2
assert math.isclose(density(changed()), 2 * expected, rel_tol=1e-7)
target["gravity"]["value"] *= 2
assert math.isclose(density(changed()), expected, rel_tol=1e-7)
target["pressure"]["unit"] = "Pa"
assert "(air " not in changed()["scene"]

# A complete solid sea can supply optical facets independently of liquid
# properties, the renderer's wave model and the condensate name.
facets = "planet sea sea-full bare ice solid-facets"
world = subprocess.check_output([system, "10", "--with", "climate"], timeout=10)
sheet = scene(world, facets, "p13")
diffuse = scene(world, facets.removesuffix(" solid-facets"), "p13")
assert "(ice " in sheet["scene"] and "(solid-facets 1.309 0.015)" in sheet["scene"]
assert sheet["scene"].replace(" (solid-facets 1.309 0.015)", "") == diffuse["scene"]
assert any("assumption" in s for s in sheet["said"])
assert any("lacks solid-facets" in s for s in diffuse["said"])
for absent in ("sea", "sea-full", "bare", "ice", "solid-facets"):
    offer = " ".join(k for k in facets.split() if k != absent)
    schema = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", offer]))
    assert not any(e["name"] == "bodies.surface.solid-facets" for e in schema["extensions"])
control = subprocess.check_output([system, "10", "--with", "climate", "--set", "p13.sea-index=1",
                                   "--set", "p13.sea-rms-slope=0.125"], timeout=10)
assert "(solid-facets 1 0.125)" in scene(control, facets, "p13")["scene"]
for key, fact in (("sea-index", {"value": 3.1}), ("sea-rms-slope", {"value": .06, "unit": "m"}),
                  ("sea-rms-slope", {"value": None}), ("sea-rms-slope", {"value": 0}),
                  ("sea", {"value": .999}), ("sea-phase", {"value": "liquid"})):
    changed_rows = [dict(r, **{key: fact}) if r["id"] == "p13" else r for r in map(json.loads, world.splitlines())]
    rejected = scene(b"\n".join(json.dumps(r).encode() for r in changed_rows), facets, "p13")
    assert "(solid-facets " not in rejected["scene"]
    if key in ("sea-index", "sea-rms-slope"):
        assert any("stays diffuse" in s for s in rejected["said"])

# Emission and reflection can change independently on the same body.
thermal = forms.replace(" air", " air thermal")
raw = subprocess.check_output([system, "109", "--with", "climate"], timeout=10)
hot = scene(raw, thermal, "p4")
old = scene(raw, forms, "p4")
assert "(thermal 140.77 1600450)" in hot["scene"] and "(air 0)" in hot["scene"]
assert hot["scene"].replace(" (thermal 140.77 1600450)", "") == old["scene"]
assert "(bare 0.2558 0.2246 0.1868)" in old["scene"]
assert any("reflected light only" in note for note in old["said"])
assert "(thermal " not in scene(raw, thermal.replace(" air", ""), "p4")["scene"]
uniform = subprocess.check_output([system, "109", "--set", "p4.surface-temperature=0 K"], timeout=10)
assert "(thermal 0 0)" in scene(uniform, thermal, "p4")["scene"]
tiny = subprocess.check_output([system, "109", "--set", "p4.surface-temperature=1 K"], timeout=10)
assert "(thermal 0.0000000567037 0)" in scene(tiny, thermal, "p4")["scene"]

for key, field in (("thermal-base", {"value": 0, "unit": "K", "origin": "follows"}),
                   ("thermal-solar", {"value": -1, "unit": "W/m2", "origin": "follows"}),
                   ("thermal-solar", {"value": 1e13, "unit": "W/m2", "origin": "follows"}),
                   ("thermal-model", {"value": "uniform-temperature", "origin": "follows"}),
                   ("thermal-base", {"value": 1234, "unit": "W/m2"}),
                   ("thermal-solar", {"value": 0, "unit": "W/m2", "origin": "drawn"}),
                   ("pressure", {"value": 1, "unit": "bar"}),
                   ("sea", {"value": None})):
    altered = [dict(r, **{key: field}) if r["id"] == "p4" else r for r in map(json.loads, raw.splitlines())]
    rejected = scene("\n".join(map(json.dumps, altered)).encode(), thermal, "p4")
    assert "(thermal " not in rejected["scene"] and any("Thermal emission" in note for note in rejected["said"])

# A clear column can vary independently of light and cloud cover.
gas_forms = clear_forms.replace(" air", " air gas")
schema = json.loads(subprocess.check_output([system, "--schema"], timeout=10))
assert any(e["name"] == "bodies.atmosphere.molecular" for e in schema["extensions"])


def column(*edits, seed=16, host="p3"):
    cmd = [system, str(seed), "--with", "climate"]
    for edit in edits:
        cmd.extend(["--set", f"{host}.{edit}"])
    catalog = subprocess.check_output(cmd, timeout=10)
    item = next(r for r in map(json.loads, catalog.splitlines()) if r["id"] == host)
    return catalog, item, scene(catalog, gas_forms, host)


catalog, item, view = column()
depths = item["gas-scatter"]["value"]
assert item["gas-column"]["unit"] == "molecule/m2"
assert item["gas-height"]["unit"] == "m"
assert item["gas-absorb"]["value"] is None and any("assumes zero absorption" in s for s in view["said"])
assert "(gas (height 5684.93) (scatter 0.219955 0.408884 1.02774) (absorb 0 0 0)) (cover 0)" in view["scene"]
assert "(air " not in view["scene"]
assert "(gas " not in scene(catalog, clear_forms, "p3")["scene"]
assert "(gas " not in scene(catalog, gas_forms.replace(" cover-zero", ""), "p3")["scene"]
assert "(gas " not in scene(catalog, gas_forms.replace(" toward", ""), "p3")["scene"]
assert "(air 0)" in scene(first, gas_forms)["scene"] and cold["gas-scatter"]["value"] is None

_, half, _ = column("pressure=1.34291 bar")
assert all(math.isclose(a / 2, b, rel_tol=1e-5) for a, b in zip(depths, half["gas-scatter"]["value"], strict=True))
_, nitrogen, _ = column("carbon-dioxide=0", "methane=0")
assert math.isclose(nitrogen["gas-scatter"]["value"][1], nitrogen["gas-column"]["value"] * 4.63457e-31, rel_tol=1e-5)
assert nitrogen["gas-scatter"]["value"][1] < depths[1]
_, broken, rejected = column("carbon-dioxide=0", "nitrogen=0.5")
assert broken["gas-scatter"]["value"] is None and "(gas " not in rejected["scene"]
_, stated, altered = column("gas-absorb-640=0.75", "gas-absorb-550=0", "gas-absorb-440=0.00000001")
assert stated["gas-absorb"]["value"] == [0.75, 0, 1e-8] and stated["gas-scatter"]["value"] == depths
assert altered["scene"].replace("(absorb 0.75 0 0.00000001)", "(absorb 0 0 0)") == view["scene"]
assert not any("assumes zero absorption" in s for s in altered["said"])
_, partial, rejected = column("gas-absorb-640=0.75")
assert partial["gas-absorb"]["value"] is None and "(gas " not in rejected["scene"]
_, _, cloudy = column("cloud=0.35")
assert "(gas " not in cloudy["scene"] and "(cover 0.35)" in cloudy["scene"]
assert any("cannot display" in s for s in cloudy["said"])
_, dense, rejected = column(seed=5, host="p11")
assert dense["gas-scatter"]["value"][2] > 8 and "(gas " not in rejected["scene"]
assert any("at most 8" in s for s in rejected["said"])
for key, row in (("gas-height", {"value": 5, "unit": "km"}),
                 ("gas-height", {"value": 20001, "unit": "m"}),
                 ("gas-scatter", {"value": [1, -1, 0]}),
                 ("gas-absorb", {"value": [1, 0, 7]}),
                 ("gas-absorb", {"value": [0, 0]}),
                 ("pressure", {"value": 0, "unit": "bar"})):
    amended = [dict(r, **{key: row}) if r["id"] == "p3" else r for r in map(json.loads, catalog.splitlines())]
    rejected = scene(b"\n".join(json.dumps(r).encode() for r in amended), gas_forms, "p3")
    assert "(gas " not in rejected["scene"] and any("legacy sky" in s for s in rejected["said"])
