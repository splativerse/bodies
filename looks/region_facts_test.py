"""Check the optional inspection stream against the matching placement bytes."""
import base64
import json
import math
from pathlib import Path
import struct
import subprocess


def _records(page):
    packed = base64.b64decode(page["records"], validate=True)
    count, = struct.unpack_from("<I", packed)
    assert count <= 32768
    pos = 4
    for _ in range(count):
        end = pos + 1 + packed[pos]
        key = packed[pos+1:end].decode()
        model, secondary, x, z, scale, turn = struct.unpack_from("<BBffff", packed, end)
        assert 0 <= x < 128 and 0 <= z < 128
        yield key, tuple(page["models"][model]), secondary, x, z, scale, turn
        pos = end + 18
    assert pos == len(packed)


def _check_relief(looks, resource, manifest, request, plain):
    def run(path, *queries):
        lines = "".join(json.dumps(q)+"\n" for q in queries)
        out = subprocess.check_output([looks, "--surface-worker", path], input=lines, text=True, timeout=10)
        return list(map(json.loads, out.splitlines()))

    # Stable model names and spins, independent continuous size draws.
    assert manifest["chipSizeRevision"] == 1
    old = resource.with_name("fixed-chips.json")
    old.write_text(json.dumps({k:v for k,v in manifest.items() if k != "chipSizeRevision"}))
    fixed, = run(old, request)

    def split(page):
        chips, rest = {}, {}
        for key, model, secondary, x, z, scale, turn in _records(page):
            if key.startswith("fragment-") and secondary:
                chips[key] = (model, x, z, turn, scale)
            else:
                rest[key] = (model, x, z, turn, scale)
        return chips, rest

    before, other = split(fixed)
    after, unchanged = split(plain)
    assert unchanged == other
    assert all(math.isclose(row[-1], .1, rel_tol=1e-6) for row in before.values())
    scales = [row[-1] for row in after.values()]
    assert all(.1 <= scale <= .200001 for scale in scales)
    if len(scales) >= 20:
        assert max(scales) - min(scales) > .05
        assert len(set(scales)) > len(scales)//2
    for key in before.keys() & after.keys():
        assert before[key][:-1] == after[key][:-1]
    old.write_text(json.dumps(dict(manifest, chipSizeRevision=2)))
    assert subprocess.run([looks, "--surface-worker", old], input=b"", capture_output=True,
                          timeout=10).returncode == 2

    # Change only the four edge heights around the same 5 m centre.
    crest, flat, toe = [dict(request, reliefM=[[h]*4]*64) for h in (3, 5, 7)]
    if not manifest.get("frozen"):
        assert manifest["reliefStencil"] == 1
    if plain["models"][0][0].startswith("ice-"):
        assert run(resource, crest, toe) == [plain, plain]
        return

    legacy = resource.with_name("legacy.json")
    legacy.write_text(json.dumps({k:v for k,v in manifest.items() if k != "reliefStencil"}))
    assert run(legacy, toe) == [plain]
    low, level, high, replay = run(resource, crest, flat, toe, dict(toe, facts=True))
    facts = replay.pop("facts")
    assert facts["rows"] and replay == high
    assert any(label.get("placement") == "relief-1" and label.get("layer") == "block"
               for label in facts["labels"])
    plates = manifest.get("plateFragments") == 1
    limits = (2, 8) if plates else (6, 18)
    if plates:
        wet, = run(resource, dict(toe, cells=[p[:3]+[-1, 0, .1, .2] for p in request["cells"]]))
        assert not any(row[0].startswith("fragment-") for row in _records(wet))

    def blocks(page):
        counts = {}
        for row in _records(page):
            key, model, chip, x, z, *_ = row
            if not key.startswith("fragment-"):
                continue
            cell = int(x/16), int(z/16), chip
            counts[cell] = counts.get(cell, 0) + 1
            assert model[0].startswith("mineral-") and counts[cell] <= limits[chip]
            if not chip:
                yield row

    dense = list(blocks(high))
    assert len(dense) > max(len(list(blocks(low))), len(list(blocks(level))))
    assert manifest['blockProfile'] == 1
    connected = dict(toe, profileM=[[5.5,6,6.5]*4]*64)
    divided = dict(toe, profileM=[[4.9,6,6.5]*4]*64)
    same, split, inspected, missing, short, invalid = run(
        resource, connected, divided, dict(connected, facts=True),
        dict(connected, profileM=[]), dict(connected, profileM=[[6]*11]*64),
        dict(connected, profileM=[[6]*11+[None]]*64))
    assert same == high and not list(blocks(split))
    assert any(label.get('sizeModel')=='bank-1' and label['layer']=='block'
               for label in inspected.pop('facts')['labels'])
    assert same == inspected and all('error' in p for p in (missing,short,invalid))
    prior = resource.with_name('prior.json')
    prior.write_text(json.dumps({k:v for k,v in manifest.items() if k!='blockProfile'}))
    assert run(prior, divided)==[high]
    if "key" not in manifest:
        coarse, = run(resource, dict(connected, woodyOnly=True))
        assert list(_records(coarse)) == dense
        coarse, short, invalid = run(resource, dict(toe, woodyOnly=True),
                                     dict(toe, reliefM=[[7]*4]*63), dict(toe, reliefM=[[7]*3]*64))
        assert list(_records(coarse)) == dense
        assert "error" in short and "error" in invalid
    else:
        def plants(page):
            return [row for row in _records(page) if not row[0].startswith("fragment-")]
        assert plants(high) == plants(plain) and high["rg8"] == plain["rg8"]


def inspect(looks, folder, scene, radius, revision, measurements, *, grade=.1, coarse=False):
    resource = Path(folder) / "surface.json"
    resource.write_text(scene["files"]["surface.json"])
    manifest = json.loads(resource.read_text())
    plates = manifest.get("plateFragments")==1
    cells, halo = [], []
    for z in range(-1, 9):
        for x in range(-1, 9):
            u = math.tan((54613-32768+(x+.5)/8)*math.pi/131072)
            v = math.tan((z+.5)/8*math.pi/131072)
            norm = math.hypot(u, v, 1)
            survey = cells if 0 <= x < 8 and 0 <= z < 8 else halo
            survey.append([u/norm, -v/norm, 1/norm, 5, 0, grade, 0])
    request = dict(home=[4, 54613, 32768], radiusM=radius, cells=cells, halo=halo)
    if coarse:
        request["woodyOnly"] = True
    queries = [request, dict(request, facts=True)]
    if measurements == ["heightM"] or plates:
        queries.append(dict(request, facts=True, cells=[p[:3]+[-1, 0, .1, 1] for p in cells]))
    lines = "\n".join(map(json.dumps, queries))+"\n"
    replies = subprocess.check_output([looks, "--surface-worker", resource], input=lines, text=True, timeout=10)
    plain, detailed, *wet = map(json.loads, replies.splitlines())
    assert len(wet) == len(queries)-2
    if wet:
        assert base64.b64decode(wet[0]["records"]) == bytes(4) and wet[0]["facts"]["rows"] == ""
    assert "error" not in detailed, detailed
    facts = detailed.pop("facts")
    assert detailed == plain and "facts" not in plain
    assert facts["version"] == 1 and facts["revision"] == revision and facts["measurements"] == measurements
    if "key" in manifest and not coarse:
        census = facts["population"]
        assert census["provider"] == "life.population" and census["pool"] == manifest["pool"]
        assert wet[0]["facts"]["population"] == dict(census, count=0, externalParents=0)
    else:
        assert "population" not in facts
    if not coarse and grade == .1 and (plates or "frozen" in manifest):
        assert scene["surfaceStream"]["chipSizeRevision"] == 1
        _check_relief(looks, resource, manifest, request, plain)
    palette = {}
    if measurements == ["heightM"]:
        assert manifest["morphologyRevision"] == scene["surfaceStream"]["morphologyRevision"] == 3
        assert manifest["pool"] == scene["surfaceStream"]["pool"]
        palette = {(model, v): (line, height) for line, v, model, height in manifest["palette"]}
        declared = json.loads(scene["files"]["surface.scatter.json"])["prototypes"]
        assert len(palette) == 48 and len(declared) == (60 if plates else 48)
        assert sum(p["trunkRadiusM"] > 0 for p in declared) == 18
        for p in declared:
            name, v = p["model"], p["variant"]
            if plates and name.startswith("mineral-"):
                assert not p["flexible"] and not p["trunkRadiusM"]
                continue
            assert palette[name, v][1] == p["heightM"]
            if p["trunkRadiusM"] > 0:
                assert not p["flexible"]
                mtl = scene["files"][name+str(v)+".mtl"]
                assert "translucent 0\n" in mtl and "translucent 0.6\n" in mtl
    if palette and not plates:
        # Revision 3 adds one independent shape per ground lineage,
        # keeping the four ordinary variants and the original record order.
        base = [r for r in manifest["palette"] if (r[2],1) in palette]
        assert len(base)==42
        revised = dict(manifest, morphologyRevision=2, palette=base)
        resource.write_text(json.dumps(revised))
        command = [looks, "--surface-worker", resource]
        prior = json.loads(subprocess.check_output(command, text=True, input=json.dumps(queries[1]), timeout=10))
        assert prior["rg8"] == plain["rg8"]
        assert all((m,v) in {(r[2],r[1]) for r in base} for m,v in prior["models"])
        # Normalize only the annotation and label index. IDs, parents,
        # measured heights, coordinates and turns must replay exactly.
        def physical(page, metadata):
            rows = base64.b64decode(metadata["rows"])
            packed = base64.b64decode(page["records"])
            r, f = 4, 0
            while r < len(packed):
                end = r + packed[r] + 1
                label, parent = struct.unpack_from("<BH", rows, f)
                desc = metadata["labels"][label].copy()
                desc.pop("morphology", None)
                extra = 1 + rows[f+3] if parent == 65534 else 0
                yield (packed[r:end], packed[end+1:end+10], packed[end+14:end+18],
                       desc, rows[f+1:f+7+extra])
                r, f = end + 18, f + 7 + extra
            assert f == len(rows)
        assert list(physical(prior, prior["facts"])) == list(physical(plain, facts))
        # A revision 1 resource selects stock woody meshes. The worker
        # still returns identical IDs, parent links and physical dimensions.
        original = dict(manifest)
        del original["palette"], original["morphologyRevision"]
        resource.write_text(json.dumps(original))
        command = [looks, "--surface-worker", resource]
        previous = json.loads(subprocess.check_output(command, text=True, input=json.dumps(queries[1]), timeout=10))
        assert previous["facts"] == prior["facts"] and previous["rg8"] == plain["rg8"]
        assert any(not name.startswith("shape-") for name, _ in previous["models"])
        altered = [row.copy() for row in manifest["palette"]]
        next(row for row in altered if row[3] > 1)[3] = 1.
        for invalid in (dict(manifest, morphologyRevision=4), dict(manifest, pool="wrong"), dict(manifest, palette=manifest["palette"][:-1]),
                        dict(manifest, palette=altered)):
            resource.write_text(json.dumps(invalid))
            assert subprocess.run(command, input=b"", capture_output=True, timeout=10).returncode == 2
    rows = base64.b64decode(facts["rows"], validate=True)
    dims = struct.Struct("<"+"f"*len(measurements))
    items = {}
    ids = []
    f = 0
    for key, model, secondary, x, z, scale, turn in _records(plain):
        label, parent = struct.unpack_from("<BH", rows, f)
        f += 3
        if parent == 65534:
            size = rows[f]
            assert 0 < size <= 128
            owner = rows[f+1:f+1+size].decode()
            f += 1+size
        else:
            owner = None if parent == 65535 else ids[parent]
        assert key and key not in items
        items[key] = (facts["labels"][label], owner, secondary, dims.unpack_from(rows, f))
        if plates and key.startswith("fragment-"):
            assert model[0].startswith("mineral-") and owner is None
            assert items[key][0] == dict(material="mineral",phase="solid",layer="chip" if secondary else "block")
            assert all(value>0 for value in items[key][-1])
        elif palette:
            line, height = palette[model]
            assert items[key][0]["lineageId"] == line
            target = items[key][-1][0]
            if (model[0],1) not in palette:
                assert items[key][0]["morphology"] == "flowering-herb"
                assert not secondary and owner is None and .15 <= target <= 1.6
            else:
                assert "morphology" not in items[key][0]
            assert math.isclose(scale, max(.010001, min(2., 52./height, target/height)), rel_tol=2e-6)
        ids.append(key)
        f += dims.size
    assert items and f == len(rows)
    if "population" in facts:
        roots = [key for key in items if not key.startswith("fragment-")]
        assert census["count"] == len(roots) + plain.get("omitted", 0)
        if "omitted" not in plain:
            external = {items[k][1] for k in roots if items[k][1] and items[k][1] not in items}
            assert census["externalParents"] == len(external)
    return items
