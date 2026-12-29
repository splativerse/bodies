"""Verify patch composition with surveyed terrain independent of Ray or a display."""
import base64
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from region_facts_test import inspect

system, looks, scenes = sys.argv[1:]
forms = "planet bare ice air scatter-v1 scatter-sample\nsun toward"


def generate(seed="17305", body="p2", *, options=(), edit=(), capabilities=forms, mode="dry", resources=scenes, undergrowth="1", worker=""):
    data = subprocess.check_output([system, seed, "--with", "climate", "--with", "biosphere", *edit])
    return json.loads(subprocess.check_output(
        [looks, body, "--scenes", resources, "--ray-forms", capabilities, *options],
        env=dict(os.environ, SPLATIVERSE_UNDERGROWTH=undergrowth, SPLATIVERSE_SURFACE_PATCH="1", SPLATIVERSE_TERRAIN_PROBE=str(probe), MODE=mode,
                 SPLATIVERSE_REGION_WORKER=worker),
        input=data, timeout=10))


with TemporaryDirectory() as folder:
    probe = Path(folder)/"terrain"
    probe.write_text("""#!/usr/bin/env python3
import json, math, os, sys
_, mode, terrain, radius, cell = sys.argv
assert mode == "--footprints"
centres = json.load(sys.stdin)
assert len(centres) == 121
def row(latitude, longitude):
    a, b = map(math.radians,(latitude,longitude))
    base = dict(provider="ray.terrain", revision=1, terrain=terrain, radiusM=float(radius),
                cellM=float(cell), seaFraction=float(terrain.split("-sea")[1]),
                latitudeDeg=latitude, longitudeDeg=longitude, referenceRadiusM=6371000)
    rows = []
    for name, bearing in zip(("center","east","west","north","south"),(None,90,-90,0,180)):
        step = float(radius)/6371000 if bearing is not None else 0
        h = math.radians(bearing or 0)
        lat = math.asin(math.sin(a)*math.cos(step)+math.cos(a)*math.sin(step)*math.cos(h))
        lon = b+math.atan2(math.sin(h)*math.sin(step)*math.cos(a),math.cos(step)-math.sin(a)*math.sin(lat))
        rows.append(dict(base, name=name, latitudeDeg=math.degrees(lat), longitudeDeg=math.degrees(lon),
                         radiusM=0, groundM=6, seaLevelM=0, depthM=0, seaCovered=False))
    return dict(base, points=rows)
data = [row(*centre) for centre in centres]
if os.environ["MODE"] == "invalid": data[-1]["points"][1]["groundM"] = -1
print(json.dumps(data))
""")
    probe.chmod(0o700)
    result = generate(options=("--place","coast"))
    assert "scatter" in result, result.get("said")
    patch = result["scatter"]
    assert patch["supplied"] > 0 and patch["dryCells"] == 121
    assert patch["supplied"] == sum(patch["lineages"].values())
    ground, trees = patch["centreCounts"]
    assert patch["cellWidthM"] == 16 and 13 < ground <= 128 and 0 < trees <= 6
    assert all(area > 0 for area in patch["centreCrownAreaM2"])
    assert "terrain" not in result, "An implicit datum must not gain null radius fields"
    resource = "coast.scatter.json"
    assert '(scatter "' + resource + '")' in result["scene"]
    payload = json.loads(result["files"][resource])
    assert payload["id"] == patch["id"] and payload["smallPolicy"] == "sample"
    layered = forms.replace("scatter-sample", "scatter-sample scatter-layered")
    assert generate(capabilities=layered)["files"][resource] == result["files"][resource]
    assets = Path(folder)/"planet"
    assets.mkdir()
    (assets/"continents.scene").write_bytes((Path(scenes)/"planet/continents.scene").read_bytes())
    (assets/"layered.inc").touch()
    spread = generate(capabilities=layered, resources=folder)
    assert "/planet/layered.inc" in spread["scene"]
    plants = json.loads(spread["files"][resource])
    assert plants["smallPolicy"] == "layered"
    roots = plants["instances"]
    assert [item for item in roots if not item.get("secondary")] == payload["instances"]
    extra = [item for item in roots if item.get("secondary")]
    assert 0 < len(extra) == spread["scatter"]["secondarySupplied"]
    assert all(item["model"] == "sward" and .01 <= item["scale"] <= 2 for item in extra)
    assert len(roots) == len({p["id"] for p in roots}) == sum(spread["scatter"]["lineages"].values()) <= 32768
    assert generate(capabilities=layered, resources=folder, options=("--place","orbit"))["files"][resource] == spread["files"][resource]
    assert generate(capabilities=layered, resources=folder, undergrowth="0")["files"][resource] == result["files"][resource]
    meadow = layered.replace("scatter-layered", "scatter-layered scatter-meadow")
    assert generate(capabilities=meadow, resources=folder)["files"][resource] == spread["files"][resource]
    (assets/"meadow.inc").touch()
    dense = generate(capabilities=meadow, resources=folder)
    assert "/planet/meadow.inc" in dense["scene"]
    assert generate(capabilities=meadow, resources=folder, undergrowth="open")["files"][resource] == spread["files"][resource]
    expanded = json.loads(dense["files"][resource])["instances"]
    assert [p for p in expanded if not p.get("secondary")] == payload["instances"]
    new = {p["id"]: p for p in expanded if p.get("secondary")}
    assert 0 < dense["scatter"]["denseGroups"] == sum(p["model"] in ("meadow", "tall-grass") for p in new.values()) < len(new)
    assert dense["scatter"]["tallGroups"] > 0 and dense["scatter"]["meanShootHeightM"] > 0
    assert all(.01 <= p["scale"] <= 2 for p in new.values())
    for item in extra:
        assert all(new[item["id"]][k] == item[k] for k in ("latitudeDeg", "longitudeDeg", "turnDeg", "variant"))
    provider = layered.replace("scatter-layered", "scatter-layered scatter-prototypes")
    stream = generate(capabilities=provider.replace("scatter-prototypes", "scatter-prototypes scatter-stream"), worker=looks)
    plants = inspect(looks, folder, stream, 6371000, "land.population/1", ["heightM"])
    links = set()
    for label, owner, secondary, (height,) in plants.values():
        assert label["lineageId"] and height > 0 and bool(secondary) == bool(owner)
        assert label["stratum"] == ("ground" if label["form"] == "tuft" else "canopy")
        if owner:
            links.add("local" if owner in plants else "external")
            if owner in plants:
                # An established parent may carry a blossom. A young
                # shoot inherits its lineage, form and stratum.
                parent, ancestor = plants[owner][:2]
                assert ancestor is None and "morphology" not in label
                assert {k:v for k,v in parent.items() if k != "morphology"} == label
    assert links == {"local", "external"}
    assert dense["lifePopulation"]["rootContactRevision"] == 1
    assert dense["lifePopulation"]["contactRejected"] >= 0
    shoot = dense["lifePopulation"]["firstShootId"]
    custom = generate(capabilities=provider, resources=folder, options=("--life-entity", shoot))
    member = custom["lifePopulation"]["entity"]
    assert member["id"] == shoot and member["heightM"] > 0
    root = generate(capabilities=forms, options=("--life-entity", member["parentId"]))["lifePopulation"]["entity"]
    assert root["lineageId"] == member["lineageId"] and root["parentId"] == ""
    assert dense["lifePopulation"] == result["lifePopulation"]
    assert dense["lifePopulation"]["count"] >= len(expanded)
    assert custom["scatter"]["surfaceMixId"] == dense["scatter"]["surfaceMixId"]
    shapes = json.loads(custom["files"][resource])
    assert 0 < len(shapes["prototypes"]) == custom["scatter"]["prototypeCount"] < len(expanded)
    assert [p["id"] for p in shapes["instances"]] == [p["id"] for p in expanded]
    for spec in shapes["prototypes"]:
        name = spec["model"] + str(spec["variant"])
        assert f'(obj-mesh {name} "{name}.obj")' in custom["scene"]
        assert f'mtllib {name}.mtl' in custom["files"][name+".obj"]
        assert "newmtl " in custom["files"][name+".mtl"]
    assert generate(capabilities=provider, resources=folder, options=("--life-entity", "absent"))["lifePopulation"]["missingId"] == "absent"
    # Neither drawing policy nor absence of a scatter reader is evidence
    # about the ground. Compare actual resources, including their frames.
    reference = None
    for cap in (meadow, layered, forms, forms.replace(" scatter-sample",""), "planet bare ice"):
        surface = generate(capabilities=cap.replace("planet ", "planet surface-mix "),resources=folder)
        assert '(surface-mix "coast.mix.json")' in surface["scene"], surface.get("said")
        material = surface["files"]["coast.mix.json"]
        if reference is None:
            reference = material
            field = json.loads(material)
            assert field["side"] == 353 and field["widthM"] == 176
            data = base64.b64decode(field["rg8"],validate=True)
            assert len(data) == 2*353*353 and min(data[1::2]) == 0 < max(data[1::2])
            assert min(data[::2]) < 46 < 128 < max(data[::2])
            assert surface["surfaceMix"]["id"] == field["id"] == dense["scatter"]["surfaceMixId"]
            assert surface["surfaceMix"]["primaryRejected"] > 0 and surface["surfaceMix"]["secondaryRejected"] > 0
        assert material == reference
        if "scatter-v1" not in cap:
            assert resource not in surface["files"] and "scatter" not in surface
    strict = generate(capabilities=forms.replace(" scatter-sample", ""))
    legacy = json.loads(strict["files"][resource])
    assert "smallPolicy" not in legacy and strict["scatter"]["centreCounts"][0] <= 13
    by_id = {p["id"]: p for p in payload["instances"]}
    assert all(by_id[p["id"]] == p for p in legacy["instances"])
    assert len({p["id"] for p in payload["instances"]}) == patch["supplied"]
    assert generate(options=("--place","orbit"))["files"][resource] == result["files"][resource]
    assert generate("5158","p3")["scatter"]["pool"] != patch["pool"]
    for case in [dict(edit=("--set","p2.biosphere-fraction=0")), dict(mode="invalid"),
                 dict(capabilities=forms.replace(" scatter-v1","")),dict(options=("--quick",))]:
        absent = generate(**case)
        assert "scatter" not in absent and resource not in absent.get("files",{})
        if case.get("mode"): assert "unavailable" in " ".join(absent["said"])
