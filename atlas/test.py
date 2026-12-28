"""Check placement paths with independent subsets of the vocabulary."""
import json
from pathlib import Path
import subprocess
import sys

example = Path(__file__).with_name("example.jsonl").read_text()


def run(*args, data=example, reject=False):
    r = subprocess.run([sys.argv[1], *args], input=data, capture_output=True, text=True)
    if reject:
        assert r.returncode and r.stderr and not r.stdout, r
    else:
        assert not r.returncode, r
        return json.loads(r.stdout)


for name, kind in [("galaxies", "galaxy"), ("systems", "system"), ("stars", "star"),
                   ("planets", "planet"), ("debris", "asteroid")]:
    schema = run("--with", name, "--schema")
    assert kind in schema["kinds"] and len(schema["extensions"]) == 1
    assert ("planet" in schema["kinds"]) == (name == "planets")
    assert ("star" in schema["kinds"]) == (name == "stars")

path = run("--path", "studio")
assert [e["kind"] for e in path] == [
    "frame", "supercluster", "galaxy-cluster", "galaxy-group", "galaxy", "star-cluster",
    "system", "planet", "moon", "scene", "scene"]
assert path[7]["references"] == [{"name": "orbits", "target": "centre"}]
assert run("--resolve", "studio")["path"] == path
assert run("--path", "ice")[-1]["references"][0]["target"] == "home"
assert len(run("--path", "wanderer")) == 2
short = """{"id":"sun","kind":"star"}
{"id":"home","kind":"planet","orbits":"sun"}
"""
assert run("--with", "planets", "--with", "stars", "--path", "home", data=short)[1]["references"][0]["target"] == "sun"
run("--with", "planets", "--path", "home", data=short, reject=True)
run("--path", "studio", data=example.replace('"orbits":"centre"', '"orbits":"spiral"'), reject=True)
run("--path", "studio", data=example.replace('"orbits":"centre"', '"orbits":"gone"'), reject=True)
run("--path", "studio", data=example.replace('"parent":"home"', '"parent":"arc"'), reject=True)

# Crossing three seams at once preserves both the local offset and the
# shortest displacement. A complete circuit leaves the address unchanged.
space = ["--with", "space"]
assert run(*space, "--inspect", "world.topology", data="")["value"] == "flat-3-torus"
half = 1 << 59
start = [f"{half}:-0.25", f"{-half}:0.125", f"{half}:-0.5"]
end = run(*space, "--move", *start, "0.5", "-0.25", "0.5")
assert end == [f"{-half}:0.25", f"{half}:-0.125", f"{-half}:0"]
assert run(*space, "--delta", *start, *end) == ["0:0.5", "0:-0.25", "0:0.5"]
assert run(*space, "--move", *end, "-0.5", "0.25", "-0.5") == start
assert run(*space, "--move", *start, f"{2*half}:0", f"{-2*half}:0", f"{4*half}:0") == start
assert run(*space, "--move", "0", "0", "0", "1073741824", "0", "0") == ["1:0", "0:0", "0:0"]
run(*space, "--move", *start, "NaN", "0", "0", reject=True)
run("--with", "stars", "--move", *start, *start, reject=True)


def observe(lookback, name, obj="spiral", world=example):
    data = json.dumps({"id": "world", "epoch": 13.8, "lookback": lookback}) + "\n" + world
    return run("--inspect", obj + "." + name, data=data)


assert observe(0, "age")["value"] == 13.6
assert observe(0, "phase")["value"] == "formed"
assert observe(13.52, "age")["value"] == 0.08
assert observe(13.52, "phase")["value"] == "forming"
assert observe(13.52, "age", "home")["none"] == "not yet forming"
assert observe(14, "age")["none"] == "before time zero"
assert observe(0, "age", "wanderer")["none"] == "unknown start"
assert observe(0, "age", world=example.replace('"began":0.2', '"began":0.2,"ended":9'))["none"] == "ended"

galaxy = run("--browse", "spiral")
assert galaxy["path"] == path[:5] and len(galaxy["spans"]) == 5
assert galaxy["focus"]["morphology"] == "barred spiral" and galaxy["focus"]["ageGyr"] == 13.6
# The same frame is sampled identically for explicit and nearest visits.
field = galaxy["density"]
assert field == run("--near", "galaxy", "0", "0", "0")["density"]
assert field["frame"] == "spiral" and field["unit"] == "m" and len(field["points"]) == 2048
assert field["components"] == ["", "core", "arm-a", "arm-b"]
assert {p[3] for p in field["points"]} == set(range(4))
assert all(x*x + y*y + z*z <= (5.0001e20)**2 for x,y,z,_ in field["points"])
assert run("--browse","spiral",data='{"id":"world","kind":"frame","seed":42}\n'+example)["density"] != field
assert "density" not in run("--browse","spiral",data=example.replace("barred spiral","unclassified"))
assert "density" not in run("--browse","group")
diffuse = run("--browse","veil")["density"]
assert all(p[3] == 0 for p in diffuse["points"])
assert galaxy["spans"][0] == 2**90 and galaxy["spans"][-1] == 1e21
assert [e["id"] for e in galaxy["siblings"]] == ["veil"]
assert [e["id"] for e in galaxy["children"] if e.get("component") == "arm"] == ["arm-a", "arm-b"]
assert run("--browse", "studio")["focus"]["offset"] == [-25, 0, 0]
assert run("--near", "any", "0", "0", "0")["focus"]["id"] == "arc"
assert run("--near", "galaxy", "0", "0", "0")["focus"]["id"] == "spiral"
run("--near", "galaxy", "0", "0", "0", data=short, reject=True)
run("--browse", "unknown", reject=True)
seam = f'''{{"id":"edge","kind":"star","dx":{2**89},"dy":0,"dz":0}}
{{"id":"local","kind":"star","dx":0,"dy":0,"dz":0}}'''
assert run("--near", "star", f"-{half}:2", "0", "0", data=seam)["focus"]["id"] == "edge"
# The nested studio is 25 m from the centre of its 100 m gallery, both
# far enough away for the two centre distances to round to the same double.
assert run("--near", "scene", "0", "0", "0")["focus"]["id"] == "gallery"

# In a scene-only universe the local graph inherits a missing translation.
room = '{"id":"room","kind":"scene","asset":"showcase/cornell","span":12}'
assert run(*space, "--near", "scene", "0", "0", "0", data=room)["focus"]["offset"] == [0, 0, 0]
run(*space, "--near", "scene", "0", "0", "0", data=room[:-1] + ',"x":1}', reject=True)

# The centre belongs to this system and all stellar orbits agree on it.
shifted = example.replace('"parent":"binary","dx":0,"dy":0,"dz":0',
                          '"parent":"binary","dx":4e10,"dy":1e10,"dz":7')
pair = run("--browse", "binary", data=shifted)
assert pair["reference"]["id"] == "centre" and pair["reference"]["offset"] == [4e10, 1e10, 7]
children = {item["id"]: item for item in pair["children"]}
assert children["centre"]["relative"] == [0, 0, 0]
assert children["first"]["offset"] == [-8e10, 3e10, 0]
assert children["first"]["relative"] == [-1.2e11, 2e10, -7]
assert "reference" not in run("--browse", "binary", data=shifted.replace(',"dz":7}', '}'))
assert "reference" not in run("--browse", "binary", data=shifted.replace('"orbits":"centre",', '', 1))
solo = """{"id":"system","kind":"system"}
{"id":"sun","kind":"star","parent":"system","dx":123,"dy":456,"dz":789}
"""
assert run("--browse", "system", data=solo)["reference"]["id"] == "sun"
