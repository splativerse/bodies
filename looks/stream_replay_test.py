"""A saved draw and an explicit statement must yield the same local population."""
import base64
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from region_facts_test import inspect

system, looks, scenes = sys.argv[1:]
forms = "planet bare ice air scatter-v1 scatter-sample scatter-layered scatter-prototypes scatter-stream\nsun toward"


def catalogue(seed, data=b""):
    return subprocess.check_output([system, seed, "--with", "climate", "--with", "biosphere"], input=data, timeout=10)


def scene(data, capabilities=forms, name="p2"):
    return json.loads(subprocess.check_output(
        [looks, name, "--scenes", scenes, "--ray-forms", capabilities], input=data, timeout=10,
        env=dict(os.environ, SPLATIVERSE_REGION_WORKER=looks)))


def check_pieces(plain, hinted):
    before, after = plain["files"], hinted["files"]
    assert before.keys() == after.keys()
    old, new = (json.loads(files["surface.scatter.json"]) for files in (before, after))
    assert old.pop("id") != new.pop("id") and old == new
    assert plain["surfaceStream"]["id"] != hinted["surfaceStream"]["id"]
    changed = 0
    for name, mesh in before.items():
        if name == "surface.scatter.json":
            continue
        assert "# ray-piece-v1" not in mesh
        if mesh == after[name]:
            continue
        assert name.startswith("shape-") and name.endswith(".obj")
        assert after[name].startswith(mesh)
        changed += 1
        materials = []
        material = None
        for line in mesh.splitlines():
            if line.startswith("usemtl "):
                material = line.split()[1]
            if line.startswith("f "):
                assert material and len(line.split()) == 4
                materials.append(material)
        end = 0
        hints = after[name][len(mesh):].splitlines()
        assert hints and len(hints) % 3 == 0
        for line in hints:
            marker, version, start, size = line.split()
            assert (marker, version) == ("#", "ray-piece-v1")
            first, count = int(start), int(size)
            assert end <= first and count > 0
            end = first + count
            assert end <= len(materials) and len(set(materials[first:end])) == 1
    assert changed == 6  # one herb per ground lineage


def sample(data, kept, placement=3):
    result = scene(data)
    assert "terrain" not in result  # the substitute coast has no generated relief
    resource = result["files"]["surface.json"]
    manifest = json.loads(resource)
    assert manifest["placementRevision"] == result["surfaceStream"]["placementRevision"] == 3
    assert manifest["rootContactRevision"] == result["surfaceStream"]["rootContactRevision"] == 1
    if placement != 3:
        del manifest["rootContactRevision"]
    if placement is None:
        del manifest["placementRevision"]
    else:
        manifest["placementRevision"] = placement
    resource = json.dumps(manifest)
    rows = manifest["catalogue"]
    assert ("kept" in rows[0]) == kept
    request = dict(radiusM=6371000, cells=[[0, .6, .8, 5, 0, .08, 0]] * 64, home=[4, 32768, 5920])
    with TemporaryDirectory() as folder:
        path = Path(folder) / "surface.json"
        path.write_text(resource)
        return json.loads(subprocess.check_output([looks, "--surface-worker", path],
                          input=(json.dumps(request) + "\n").encode(), timeout=10))


generated = catalogue("17305")


def vertex_replay(folder):
    # A controlled dry survey at the -X,+Y,-Z vertex. The legacy
    # requester chart accepted a ghost parent absent from the +Y page.
    resource = Path(folder) / "vertex.json"
    result = scene(generated)
    manifest = json.loads(result["files"]["surface.json"])
    assert manifest["vertexHalo"] == result["surfaceStream"]["vertexHalo"] == 1
    u = 1 / 3**.5
    cell = [-u, u, -u, 5, 0, .1, 0]
    query = dict(radiusM=6371000, cells=[cell]*64, halo=[cell]*36, home=[1, 0, 0], facts=True)
    requests = "\n".join(map(json.dumps, (query, dict(query, facts=False))))+"\n"
    command = [looks, "--surface-worker", resource]

    def parents():
        resource.write_text(json.dumps(manifest))
        replies = subprocess.check_output(command, input=requests, text=True, timeout=10)
        detailed, plain = map(json.loads, replies.splitlines())
        facts = detailed.pop("facts")
        assert detailed == plain
        return base64.b64decode(facts["rows"])

    missing = b"growth-1-3653577442488200423"
    restored = b"growth-1-4535080673702288787"
    current = parents()
    # Invalid and clipped requests must not affect the next page.
    disk = dict(x=64, z=64, radius=16, limit=1)
    trace = dict(query, explain=disk)
    bad = [dict(trace, explain=dict(disk, **overrides)) for overrides in
           (dict(radius=0), dict(radius=17), dict(x=200), dict(limit=257),
            dict(limit=0), dict(clip=[1, 2, 1, 4]))]
    bad.extend([dict(trace, facts=False), dict(trace, woodyOnly=True), dict(trace, halo=[])])
    batch = [*bad, trace, query, trace]
    replies = subprocess.check_output(command, input="".join(json.dumps(q)+"\n" for q in batch),
                                      text=True, timeout=15)
    rows = list(map(json.loads, replies.splitlines()))
    assert len(rows)==len(batch) and all("error" in r for r in rows[:-3])
    before, ordinary, after = rows[-3:]
    assert before == after
    result = before.pop("explanation")
    assert before == ordinary and result["provider"] == "life.population"
    assert result["considered"] > 1 and len(result["decisions"]) == 1 and result["status"] == "truncated"
    assert missing not in current and restored in current
    resource.write_text(json.dumps(dict(manifest, rootContactRevision=2)))
    assert subprocess.run(command, input=b"", capture_output=True, timeout=10).returncode == 2
    del manifest["rootContactRevision"]
    del manifest["vertexHalo"]
    legacy = parents()
    assert missing in legacy and restored not in legacy
    resource.write_text(json.dumps(dict(manifest, vertexHalo=2)))
    assert subprocess.run(command, input=b"", capture_output=True, timeout=10).returncode == 2


unsupported = scene(generated, forms.replace(" scatter-layered", ""))
assert "surfaceStream" not in unsupported and "surface.json" not in unsupported.get("files", {})
rows = list(map(json.loads, generated.splitlines()))
host = next(row for row in rows if row.get("id") == "p2")


def saved(origin):
    # A different tilt shifts the climate at the same physical footprint.
    host["tilt"].update(value=35, origin=origin)
    marked = [dict(kept="2026-12-28", generator=1), *rows]
    return catalogue("-", ("\n".join(map(json.dumps, marked)) + "\n").encode())


drawn = sample(saved("drawn"), True)
assert drawn == sample(saved("stated"), True)
current = sample(generated, False)
assert drawn != current
legacy = sample(generated, False, None)
assert legacy == sample(generated, False, 2)
assert legacy["records"] != current["records"]

# Rock exposure needs both local dry evidence and a renderer with solid
# prototypes. Root placement and canopy-only surveys remain independent.
solid = forms.replace(" scatter-stream", " scatter-stream scatter-solid-stream")
pieces = solid.replace(" scatter-stream", " scatter-stream scatter-pieces-v1")
with TemporaryDirectory() as folder:
    vertex_replay(folder)
    plants = inspect(looks, folder, scene(generated), 6371000, "land.population/1", ["heightM"])
    assert any(desc.get("morphology") == "flowering-herb" for desc, *_ in plants.values())
    mixed = scene(generated, solid)
    manifest = json.loads(mixed["files"]["surface.json"])
    assert manifest["basalContactRevision"] == mixed["surfaceStream"]["basalContactRevision"] == 1
    assert "basalContactRevision" not in json.loads(scene(generated)["files"]["surface.json"])
    unknown = Path(folder) / "unknown.json"
    unknown.write_text(json.dumps(dict(manifest, basalContactRevision=2)))
    assert subprocess.run([looks, "--surface-worker", unknown], input=b"", capture_output=True,
                          timeout=10).returncode == 2
    items = inspect(looks, folder, mixed, 6371000, "land.population/1", ["heightM"])
    # Replay the previous mixed stream, with the original stock palette.
    del manifest["basalContactRevision"]
    archived = dict(mixed, files=dict(mixed["files"], **{"surface.json": json.dumps(manifest)}))
    assert inspect(looks, folder, archived, 6371000, "land.population/1", ["heightM"]) == items
    hinted = scene(generated, pieces)
    check_pieces(mixed, hinted)
    assert inspect(looks, folder, hinted, 6371000, "land.population/1", ["heightM"]) == items
    assert {k:v for k,v in items.items() if not k.startswith("fragment-")} == plants
    assert len(items) > len(plants)
    path = Path(folder) / "surface.json"
    proxy = dict(radiusM=6371000, cells=[[0,.6,.8,5,0,.08,0]] * 64, home=[4,32768,5920], woodyOnly=True)
    for spec in [proxy, dict(proxy, surveyLevel=1, home=[4,16384,2960])]:
        page = json.loads(subprocess.check_output([looks, "--surface-worker", path],
                          input=json.dumps(spec).encode(), timeout=10))
        assert all(name.startswith("shape-") for name,_ in page["models"])
    kept = (Path(__file__).resolve().parents[1]/"system/kept-190.jsonl").read_bytes()
    bare = catalogue("-", kept)
    sterile = scene(bare, solid, "p12")
    assert scene(bare, pieces, "p12")["files"] == sterile["files"]
    assert sterile["surfaceStream"]["support"]=="ground" and "(bare " in sterile["scene"]
    for result in (mixed, sterile):
        assert result["fragmentShape"]["form"] == "fresh-fracture"
        blocks = [v for k,v in result["files"].items() if k.startswith("mineral-") and k.endswith(".obj")]
        assert len(blocks) == 12 and all(v.count("\nf ") == 320 for v in blocks)
    stones = inspect(looks, folder, sterile, 6371000, "substrate.fragments/1/plates-1",
                     ["majorM","minorM","thicknessM","burialM"])
    assert all(k.startswith("fragment-") for k in stones)
    assert {v[0]["layer"] for v in stones.values()} == {"block","chip"}

# A resource that cannot be reproduced must not silently restore stock plants.
host["biosphere-key"]["value"] = "mismatch"
invalid = ("\n".join(map(json.dumps, rows)) + "\n").encode()
fallback = scene(invalid)
assert fallback["surfaceStream"]["status"] == "unavailable"
assert "(bare " in fallback["scene"] and "(scatter " not in fallback["scene"]
assert "surface.json" not in fallback["files"]
assert fallback["surfaceStream"]["reason"] in " ".join(fallback["said"])
unsupported = scene(invalid, forms.replace(" bare", ""))
assert unsupported["refused"] and "scene" not in unsupported
