"""A saved draw and an explicit statement must yield the same local population."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

system, looks, scenes = sys.argv[1:]
forms = "planet bare ice air scatter-v1 scatter-sample scatter-layered scatter-prototypes scatter-stream\nsun toward"


def catalogue(seed, data=b""):
    return subprocess.check_output([system, seed, "--with", "climate", "--with", "biosphere"], input=data, timeout=10)


def scene(data, capabilities=forms):
    return json.loads(subprocess.check_output(
        [looks, "p2", "--scenes", scenes, "--ray-forms", capabilities], input=data, timeout=10,
        env=dict(os.environ, SPLATIVERSE_REGION_WORKER=looks)))


def sample(data, kept):
    result = scene(data)
    assert "terrain" not in result  # the substitute coast has no generated relief
    resource = result["files"]["surface.json"]
    rows = json.loads(resource)["catalogue"]
    assert ("kept" in rows[0]) == kept
    request = dict(radiusM=6371000, cells=[[0, .6, .8, 5, 0, .08, 0]] * 64, home=[4, 32768, 5920])
    with TemporaryDirectory() as folder:
        path = Path(folder) / "surface.json"
        path.write_text(resource)
        return json.loads(subprocess.check_output([looks, "--surface-worker", path],
                          input=(json.dumps(request) + "\n").encode(), timeout=10))


generated = catalogue("17305")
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
assert drawn != sample(generated, False)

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
