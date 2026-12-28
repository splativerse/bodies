"""An optional static terrain probe supplements the sample without rewriting it."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sample, system, looks = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
kept = (root / "system/kept-190.jsonl").read_bytes()
key = "ray.terrain.sea-covered"
frame = dict(id="site", kind="scene", parent="p12", asset="survey/reference",
             latitude=27.697865396337683, longitude=-86.86737370363295, height=0)


def read(command, data=b"", probe="", mode=""):
    env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE=str(probe), PROBE_RESULT=mode, SPLATIVERSE_RESOURCES="")
    return json.loads(subprocess.check_output(command, input=data, env=env, timeout=5))


def query(probe="", mode="", world=kept, offset=0, radius=0):
    return read([sample, "site", str(offset), "0", "0", "43", str(radius), "p12", "p4"],
                world + b"\n" + json.dumps(frame).encode(), probe, mode)


with TemporaryDirectory() as folder:
    probe = Path(folder) / "point probe"
    probe.write_text("""#!/usr/bin/env python3
import json, os, sys, time
_, flag, terrain, lat, lon, cell = sys.argv
assert flag == "--point" and cell == "2"
if os.environ["PROBE_RESULT"] == "hang":
    time.sleep(15)
if os.environ["PROBE_RESULT"] == "flood":
    print(" " * 30000)
result = dict(provider="ray.terrain", revision=1, terrain=terrain,
              latitudeDeg=float(lat), longitudeDeg=float(lon), radiusM=0, cellM=2,
              referenceRadiusM=6371000, seaFraction=.71 if terrain=="1-plates" else float(terrain.split("-sea")[1]),
              groundM=-15, seaLevelM=-3, depthM=12, seaCovered=True)
result.update(json.loads(os.environ["PROBE_RESULT"] or "{}"))
print(json.dumps(result))
""")
    probe.chmod(0o700)
    assert key not in {p["name"] for p in read([sample, "--schema"])["providers"]}
    schema = read([sample, "--schema"], probe=probe)
    assert key in {p["name"] for p in schema["providers"]}
    extension, = [m for m in schema["extensions"] if m["name"] == "bodies.surface.shoreline"]
    assert any(r["kind"] == "ray.terrain" and r["name"] == "point" for r in extension["requires"])
    original = query()
    wet = query(probe)
    measurement = wet.pop("shoreline")
    assert measurement["body"] == "p12" and measurement["seconds"] == 43
    assert measurement["latitudeDeg"] == frame["latitude"] and measurement["longitudeDeg"] == frame["longitude"]
    assert wet["targets"][0].pop(key)["value"] == 1 and wet["targets"][1].pop(key)["value"] is None
    assert wet == original and wet["targets"][0]["bodies.sea-covered"]["value"] is None
    dry = query(probe, '{"groundM":2,"depthM":0,"seaCovered":false}')
    assert dry["targets"][0][key]["value"] == 0

    for share in (.001, .71, .999):
        world = subprocess.check_output([system, "-", "--with", "climate", "--set", f"p12.sea={share}"], input=kept)
        view = read([looks, "--scenes", root / "looks/scenes", "--ray-forms", "planet bare ice air",
                     "--at", "12,18", "p12"], world)
        assert query(probe, world=world)["shoreline"]["terrain"] == view["stand"]["planet"]

    def unavailable(answer):
        assert "shoreline" not in answer
        local = answer["targets"][0][key]
        assert local["value"] is None and local["none"]

    unavailable(query(probe, offset=1))
    unavailable(query(probe, radius=1))
    unavailable(query(probe.parent / "absent"))
    for mode in ('{"latitudeDeg":0}', '{"referenceRadiusM":1}', '{"revision":2}', '{"terrain":"1"}',
                 '{"seaCovered":false}', '{"cellM":16}', "flood", "hang"):
        unavailable(query(probe, mode))
