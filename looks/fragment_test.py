"""Exercise the fragment contract with generated and kept catalogues, without a running renderer."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

system, looks, scenes = sys.argv[1:]
forms = ("planet fragment-v1 ground bare height-map radius air cover-zero thermal ice sea sea-full solid-facets\n"
         "sun toward\ndistant light track focus\nfar-lights\nsurface-gravity\nepoch")
kept = (Path(__file__).resolve().parents[1] / "system/kept-190.jsonl").read_bytes()
file = "site.fragments.json"
operator = "-7.3377269,-28.3366886"


def generate(seed, *changes):
    return subprocess.check_output([system, seed, "--with", "climate", *changes], input=kept, timeout=10)


def scene(data, body, *args, site=operator, caps=forms):
    return json.loads(subprocess.check_output(
        [looks, "--scenes", scenes, "--maps", cache, "--plate", "unused", "--ray-forms", caps, body, *args],
        input=data, env=dict(os.environ, SPLATIVERSE_FRAGMENT_SITE=site, SPLATIVERSE_RESOURCES=""), timeout=10))


def check(result, support, centre):
    assert '(fragments "' + file + '")' in result["scene"], result.get("said")
    report = result["fragments"]
    patch = json.loads(result["files"][file])
    assert patch["support"] == report["support"] == support and patch["version"] == 1
    assert patch["id"] == report["id"] and report["centre"] == centre and report["widthM"] == 40
    seeds = patch["instances"]
    assert 0 < len(seeds) <= 600 and len({p["id"] for p in seeds}) == len(seeds)
    for model in ("chip", "block"):
        assert sum(p["model"] == model for p in seeds) == report[model+"s"] > 0
    area = 0.
    for p in seeds:
        major, minor, up = p["axesM"]
        assert 8 >= major >= minor >= up >= .03 and 0 <= p["burialM"] < up
        assert len(p["albedo"]) == 3 and all(0 <= c <= 1 for c in p["albedo"])
        lat, lon = math.radians(p["latitudeDeg"]), math.radians(p["longitudeDeg"])
        north, east = map(math.radians, centre)
        half = math.sin((lat-north)/2)**2 + math.cos(lat)*math.cos(north)*math.sin((lon-east)/2)**2
        distance = 2*report["referenceRadiusM"]*math.asin(math.sqrt(half))
        assert 1 + major/2 <= distance < math.hypot(20,20)
        area += math.pi/4*major*minor
    assert math.isclose(sum(report["residualCover"]) + area/40**2, 1.)
    return patch


def absent(result):
    assert "fragments" not in result and file not in result.get("files", {})
    assert "(fragments " not in result.get("scene","")


with tempfile.TemporaryDirectory() as cache:
    rock = generate("-")
    frozen = generate("10")
    first = scene(rock, "p5", "--at="+operator)
    check(first, "ground", [-7.3377269,-28.3366886])
    assert first["fragments"]["referenceRadiusM"] == first["terrain"]["referenceRadiusM"] == 2095517
    # Navigator may omit the kept file's header when forwarding the same catalogue.
    bare_rows = b"\n".join(row for row in rock.splitlines() if "id" in json.loads(row))
    again = scene(bare_rows, "p5", "--place", "orbit", "--epoch=-100")
    assert first["files"][file] == again["files"][file]
    assert first["fragments"]["id"] != scene(rock, "p5", site="0,0")["fragments"]["id"]
    water = scene(frozen, "p13", "--at=0,0", site="0,0")
    check(water, "frozen-sea", [0,0])
    assert water["fragments"]["referenceRadiusM"] == 6371000 != water["fragments"]["physicalRadiusM"]
    unknown = [json.loads(row) for row in frozen.splitlines()]
    next(b for b in unknown if b.get("id") == "p13")["sea-of"]["value"] = None
    absent(scene("\n".join(map(json.dumps, unknown)).encode(), "p13"))
    absent(scene(rock, "p5", site=""))
    absent(scene(rock, "p5", "--quick"))
    absent(scene(rock, "p5", caps=forms.replace(" fragment-v1","")))
    absent(scene(rock, "p5", caps=forms.replace(" radius","")))
    absent(scene(rock, "p12"))  # partial sea
    absent(scene(generate("10","--set","p13.water=may be liquid"), "p13"))
    invalid = scene(rock, "p5", site="nan,0")
    absent(invalid)
    assert any("latitude,longitude" in note for note in invalid["said"])
