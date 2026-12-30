"""Exercise the fragment contract with generated and kept catalogues, without a running renderer."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from region_facts_test import inspect

system, looks, scenes = sys.argv[1:]
forms = ("planet fragment-v1 ground bare height-map radius air cover-zero thermal ice sea sea-full solid-facets\n"
         "sun toward\ndistant light track focus\nfar-lights\nsurface-gravity\nepoch")
fine_forms = forms.replace("fragment-v1", "fragment-v1 fragment-fines")
kept = (Path(__file__).resolve().parents[1] / "system/kept-190.jsonl").read_bytes()
file = "site.fragments.json"
operator = "-7.3377269,-28.3366886"


def generate(seed, *changes):
    return subprocess.check_output([system, seed, "--with", "climate", *changes], input=kept, timeout=10)


def scene(data, body, *args, site=operator, caps=forms, worker=""):
    return json.loads(subprocess.check_output(
        [looks, "--scenes", scenes, "--maps", cache, "--plate", "unused", "--ray-forms", caps, body, *args],
        input=data, env=dict(os.environ, SPLATIVERSE_FRAGMENT_SITE=site, SPLATIVERSE_RESOURCES="",
                             SPLATIVERSE_REGION_WORKER=worker), timeout=10))


def tile(lat, lon):
    """Count L0 bins independently, ignoring each cube face's axis order."""
    p = [math.cos(lat)*math.sin(lon), math.sin(lat), math.cos(lat)*math.cos(lon)]
    face = max(range(3), key=lambda i: abs(p[i]))
    dominant = p.pop(face)
    return (face, dominant < 0, *(math.floor(32768 + math.atan2(v, abs(dominant))*131072/math.pi)
                                  for v in p))


def check(result, support, centre, width=40, *, fines=False):
    assert '(fragments "' + file + '")' in result["scene"], result.get("said")
    report = result["fragments"]
    patch = json.loads(result["files"][file])
    assert patch["support"] == report["support"] == support and patch["version"] == 1
    assert patch["id"] == report["id"] and report["centre"] == centre and report["widthM"] == width
    seeds = patch["instances"]
    assert 0 < len(seeds) <= 600 and len({p["id"] for p in seeds}) == len(seeds)
    for model in ("chip", "block"):
        assert sum(p["model"] == model for p in seeds) == report[model+"s"]
    assert report["chips"] > 0 and report["chipSizeRevision"] == 1
    chips = [math.sqrt(p["axesM"][0]*p["axesM"][1]) for p in seeds if p["model"] == "chip"]
    assert all(.12 <= d <= .24 for d in chips)
    if len(chips) >= 20:
        assert max(chips) - min(chips) > .05
    homes, sizes = set(), set()
    area = 0.
    for p in seeds:
        major, minor, up = p["axesM"]
        assert 8 >= major >= minor >= up >= .03 and 0 <= p["burialM"] < up
        if p["model"] == "block":
            assert .30 <= major*minor/1.2**2 <= 1.70
            sizes.add(round(math.sqrt(major*minor), 2))
        assert len(p["albedo"]) == 3 and all(0 <= c <= 1 for c in p["albedo"])
        lat, lon = math.radians(p["latitudeDeg"]), math.radians(p["longitudeDeg"])
        north, east = map(math.radians, centre)
        half = math.sin((lat-north)/2)**2 + math.cos(lat)*math.cos(north)*math.sin((lon-east)/2)**2
        distance = 2*report["referenceRadiusM"]*math.asin(math.sqrt(half))
        assert 1 + math.hypot(major,minor)/2 <= distance < math.hypot(width/2,width/2)
        homes.add(tile(lat,lon))
        area += math.pi/4*major*minor
    assert len(homes) <= 48
    if width == 40:
        assert len(sizes) > 1
    assert min(report["residualCover"]) >= 0
    assert math.isclose(sum(report["residualCover"]) + area/width**2, 1.)
    if fines:
        assert patch["fines"] == report["fines"] == {
            "latitudeDeg": centre[0], "longitudeDeg": centre[1], "widthM": width,
            "diameterM": .0015, "share": report["residualCover"][4]}
        assert 0 < patch["fines"]["share"] < 1
    else:
        assert "fines" not in patch and "fines" not in report
    return patch


def absent(result):
    assert "fragments" not in result and file not in result.get("files", {})
    assert "(fragments " not in result.get("scene","")


def check_ice_worker(folder, old, new, metres):
    resource = Path(folder) / "surface.json"
    manifest = json.loads(new["files"]["surface.json"])
    assert new["surfaceStream"]["referenceRadiusM"] == manifest["referenceRadiusM"] == metres
    assert new["surfaceStream"]["id"] != old["surfaceStream"]["id"]
    assert "referenceRadiusM" not in json.loads(old["files"]["surface.json"])
    args = (looks, folder, new, metres, "substrate.fragments/1/visible-2",
            ["majorM", "minorM", "thicknessM", "burialM"])
    items = inspect(*args)
    assert items and inspect(*args, coarse=True) == {k:v for k,v in items.items() if not v[2]}
    for result, wrong in ((new, 6371000), (old, metres)):
        resource.write_text(result["files"]["surface.json"])
        request = dict(home=[4,54613,32768], radiusM=wrong, cells=[[0,0,1,0,0,0,0]]*64)
        answer = subprocess.check_output([looks, "--surface-worker", resource], text=True,
                                         input=json.dumps(request)+"\n", timeout=10)
        assert "does not match surface radius" in json.loads(answer)["error"]
    resource.write_text(json.dumps(dict(manifest, referenceRadiusM=metres+1)))
    rejected = subprocess.run([looks, "--surface-worker", resource], input="", text=True,
                              capture_output=True, timeout=10)
    assert rejected.returncode and "Unconfirmed frozen surface projection" in rejected.stderr


with tempfile.TemporaryDirectory() as cache:
    rock = generate("-")
    frozen = generate("10")
    first = scene(rock, "p5", "--at="+operator)
    legacy = check(first, "ground", [-7.3377269,-28.3366886])
    detail = scene(rock, "p5", "--at="+operator, caps=fine_forms)
    mineral = check(detail, "ground", [-7.3377269,-28.3366886], fines=True)
    assert mineral["id"] != legacy["id"] and mineral["instances"] == legacy["instances"]
    assert detail["fragments"]["residualCover"] == first["fragments"]["residualCover"]
    assert first["fragments"]["referenceRadiusM"] == first["terrain"]["referenceRadiusM"] == 2095517
    # Navigator may omit the kept file's header when forwarding the same catalogue.
    bare_rows = b"\n".join(row for row in rock.splitlines() if "id" in json.loads(row))
    again = scene(bare_rows, "p5", "--place", "orbit", "--epoch=-100")
    assert first["files"][file] == again["files"][file]
    assert detail["files"][file] == scene(bare_rows, "p5", "--place", "orbit", "--epoch=-100",
                                          caps=fine_forms)["files"][file]
    assert first["fragments"]["id"] != scene(rock, "p5", site="0,0")["fragments"]["id"]
    water = scene(frozen, "p13", "--at=0,0", site="0,0")
    legacy_ice = check(water, "frozen-sea", [0,0])
    ice = check(scene(frozen, "p13", "--at=0,0", site="0,0", caps=fine_forms),
                "frozen-sea", [0,0], fines=True)
    assert ice["instances"] == legacy_ice["instances"]
    assert ice["fines"]["share"] != mineral["fines"]["share"]
    assert water["fragments"]["referenceRadiusM"] == 6371000 != water["fragments"]["physicalRadiusM"]
    ice_forms = " radius radius-sea-ice gas "
    scaled = scene(frozen, "p13", "--at=0,0", site="0,0", caps=fine_forms.replace(" radius ", ice_forms))
    physical = check(scaled, "frozen-sea", [0,0], fines=True)
    metres = round(water["fragments"]["physicalRadiusM"])
    assert scaled["fragments"]["referenceRadiusM"] == scaled["terrain"]["referenceRadiusM"] == metres
    assert physical["id"] != ice["id"] and physical["instances"] != ice["instances"]
    assert {p["id"]:p["axesM"] for p in physical["instances"]} == {p["id"]:p["axesM"] for p in ice["instances"]}
    caps = forms.replace("fragment-v1", "scatter-v1 scatter-layered scatter-prototypes scatter-stream scatter-solid-stream")
    unsupported = scene(rock, "p5", caps=caps.replace(" scatter-layered", ""), worker=looks)
    assert "surfaceStream" not in unsupported and "surface.json" not in unsupported.get("files", {})
    for catalogue, host, material in [(rock, "p5", "mineral"), (rock, "p4.m1", "ice"), (frozen, "p13", "water")]:
        streamed = scene(catalogue, host, caps=caps, worker=looks)
        manifest = json.loads(streamed["files"]["surface.json"])
        radius = 6371000 if material=="water" else round(manifest["physicalRadiusM"])
        assert manifest.get("dryGrade") == streamed["surfaceStream"].get("dryGrade") == (None if material=="water" else 1)
        shape = streamed["fragmentShape"]
        assert shape["revision"] == 2
        assert shape["provider"] == "lithos" and shape["level"] == 2 and shape["assumptions"]
        assert shape["form"] == ("freezing" if material == "water" else "fresh-fracture")
        meshes = [text for name, text in streamed["files"].items() if name.endswith(".obj")]
        assert len(meshes) == 24 and all(mesh.count("\nf ") == 320 for mesh in meshes)
        def survey(**options):
            return inspect(looks, cache, streamed, radius, "substrate.fragments/1/visible-2",
                           ["majorM", "minorM", "thicknessM", "burialM"], **options)
        items = survey()
        blocks = {k:v for k,v in items.items() if not v[2]}
        assert survey(coarse=True) == blocks
        if material == "water":
            assert survey(grade=1.) == items
            assert "radiusExplicit" not in streamed.get("terrain", {})
            actual = scene(catalogue, host, caps=caps.replace(" radius ", ice_forms), worker=looks)
            check_ice_worker(cache, streamed, actual, metres)
        else:
            steep = survey(grade=1., coarse=True)
            assert steep.items() < blocks.items()
            # Old resources keep the half-degree relief estimate.
            del manifest["dryGrade"]
            streamed["files"]["surface.json"] = json.dumps(manifest)
            assert survey(grade=0.) == survey(grade=1.)
        for label, parent, chip, (major, minor, thick, burial) in items.values():
            assert parent is None and major >= minor >= thick > burial >= 0
            assert label == dict(material=material, phase="solid", layer="chip" if chip else "block")
    # A 40 m survey on this moon used to exceed fragment-v1's 64 L0 tiles.
    small = generate("6")
    for mark in ("0,0", "0,45", "35.264389682754654,45"):  # cube face, seam, corner
        moon = scene(small, "p12.m1", "--at="+mark, site=mark, caps=fine_forms)
        check(moon, "ground", list(map(float,mark.split(","))), width=6, fines=True)
    unknown = [json.loads(row) for row in frozen.splitlines()]
    next(b for b in unknown if b.get("id") == "p13")["sea-of"]["value"] = None
    absent(scene("\n".join(map(json.dumps, unknown)).encode(), "p13"))
    absent(scene(rock, "p5", site=""))
    absent(scene(rock, "p5", "--quick"))
    absent(scene(rock, "p5", caps=forms.replace(" fragment-v1","")))
    absent(scene(rock, "p5", caps=fine_forms.replace(" fragment-v1","")))
    absent(scene(rock, "p5", caps=forms.replace(" radius","")))
    absent(scene(rock, "p12"))  # partial sea
    absent(scene(generate("10","--set","p13.water=may be liquid"), "p13"))
    invalid = scene(rock, "p5", site="nan,0")
    absent(invalid)
    assert any("latitude,longitude" in note for note in invalid["said"])
