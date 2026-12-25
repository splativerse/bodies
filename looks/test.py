"""looks as a program: what it prints for some bodies, for all of them, and for what is wrong."""
import json
import subprocess
import sys
from pathlib import Path

LOOKS, SCENES, KEPT = sys.argv[1], sys.argv[2], Path(sys.argv[3]).read_text()


def looks(*words, given=KEPT, code=0):
    run = subprocess.run([LOOKS, *words], input=given, capture_output=True, text=True, timeout=60)
    assert run.returncode == code, (words, run.returncode, run.stderr)
    return [json.loads(line) for line in run.stdout.splitlines()] if not code else run.stderr


one, giant, none = looks("--scenes", SCENES, "p12", "p4", "p99")
assert one["id"] == "p12" and one["places"] == ["coast", "orbit", "home"] and "(viewpoint coast" in one["scene"]
assert "(snow \"body.snow\")" in one["scene"] and one["files"]["body.snow"].count("\n") == 22, one["files"]
assert any("stands in for p12" in said for said in one["said"])
assert giant == {"id": "p4", "refused": "p4 is a giant. Ray draws only bodies with ground."} and "no p99" in none["refused"]

ids = [json.loads(line)["id"] for line in KEPT.splitlines() if '"id"' in line]
every = looks("--scenes", SCENES, "--quick")
assert [e["id"] for e in every] == ids and all("scene" not in e for e in every)
assert [e["id"] for e in every if "places" in e] == [i for i in ids if i not in ("star", "p4")]

assert "--scenes" in looks("p12", code=1)
assert "Line 2" in looks("--scenes", SCENES, given='{"id":"a"}\n{"id":\n', code=1)
assert "Cannot read" in looks("--scenes", "/nowhere", "p12")[0]["refused"]
print("The program answers for each body that it was asked about.")
