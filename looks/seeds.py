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

for key, field in (("thermal-base", {"value": 0, "unit": "K"}),
                   ("thermal-solar", {"value": -1, "unit": "W/m2"}),
                   ("thermal-solar", {"value": 1e13, "unit": "W/m2"}),
                   ("thermal-model", {"value": "uniform-temperature"}),
                   ("pressure", {"value": 1, "unit": "bar"}),
                   ("sea", {"value": None})):
    altered = [dict(r, **{key: field}) if r["id"] == "p4" else r for r in map(json.loads, raw.splitlines())]
    rejected = scene("\n".join(map(json.dumps, altered)).encode(), thermal, "p4")
    assert "(thermal " not in rejected["scene"] and any("Thermal emission" in note for note in rejected["said"])
