"""Check the optional inspection stream against the matching placement bytes."""
import base64
import json
import math
from pathlib import Path
import struct
import subprocess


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
    records = base64.b64decode(plain["records"], validate=True)
    rows = base64.b64decode(facts["rows"], validate=True)
    count, = struct.unpack_from("<I", records)
    assert 0 < count <= 32768
    dims = struct.Struct("<"+"f"*len(measurements))
    items = {}
    ids = []
    r, f = 4, 0
    for _ in range(count):
        size = records[r]
        key = records[r+1:r+1+size].decode()
        r += 1+size
        model, secondary, x, z, scale, turn = struct.unpack_from("<BBffff", records, r)
        assert model < len(plain["models"]) and 0 <= x < 128 and 0 <= z < 128
        r += 18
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
            assert plain["models"][model][0].startswith("mineral-") and owner is None
            assert items[key][0] == dict(material="mineral",phase="solid",layer="chip" if secondary else "block")
            assert all(value>0 for value in items[key][-1])
        elif palette:
            line, height = palette[tuple(plain["models"][model])]
            assert items[key][0]["lineageId"] == line
            target = items[key][-1][0]
            if (plain["models"][model][0],1) not in palette:
                assert items[key][0]["morphology"] == "flowering-herb"
                assert not secondary and owner is None and .15 <= target <= 1.6
            else:
                assert "morphology" not in items[key][0]
            assert math.isclose(scale, max(.010001, min(2., 52./height, target/height)), rel_tol=2e-6)
        ids.append(key)
        f += dims.size
    assert r == len(records) and f == len(rows)
    return items
