"""Same local name, different atmospheres. Exercise the generator and scene adapter together."""
import json
import os
import math
import re
import subprocess
import sys

system, looks, scenes = sys.argv[1:]
forms = "planet bare ice air\nsun toward\nsurface-gravity"


def scene(world, capabilities=forms):
    result = subprocess.check_output(
        [looks, "p2", "--at", "23.5,-45.5", "--scenes", scenes, "--ray-forms", capabilities],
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
