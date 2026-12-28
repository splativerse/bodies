"""Same local name, different atmospheres. Exercise the generator and scene adapter together."""
import json
import os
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
assert any("pressure" in note for note in atmosphere["said"])

fallback = scene(first, forms.replace(" air", ""))
assert "(air 0)" not in fallback["scene"]
assert any("stand-in" in note for note in fallback["said"])
