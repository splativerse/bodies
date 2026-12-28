"""The same ground address must give the same community from any eye height."""
import json
import math
import os
from pathlib import Path
from subprocess import run, check_output
import sys
from tempfile import TemporaryDirectory

sample, system, enabled = sys.argv[1:]
profile = [sample, "--with=biosphere"]
assert "life.cover" not in check_output([sample, "--schema"], text=True)
if enabled == "0":
    absent = run([*profile, "--schema"], text=True, capture_output=True)
    assert absent.returncode and "Life" in absent.stderr
    sys.exit(0)

assert "life.cover" in check_output([*profile, "--schema"], text=True)


def site(seed=17305, body="p2", height=2, time=0, radius=8, mode="dry", setting=None):
    options = ["--set", body + "." + setting] if setting else []
    catalog = check_output([system, str(seed), "--with", "climate", "--with", "biosphere", *options])
    anchor = dict(id="site", kind="scene", parent=body, asset="survey/reference", latitude=0, longitude=30, height=height)
    result = json.loads(check_output([*profile, "site", "0", "0", "0", str(time), str(radius),
                                      "--resolution=2", "--reality=example", "--revision=one", body],
                                     input=catalog + json.dumps(anchor).encode(),
                                     env=dict(os.environ, PROBE_RESULT=mode or "", SPLATIVERSE_TERRAIN_PROBE=str(probe) if mode else "")))
    assert result["seconds"] == time and result["radius"] == radius
    return result["targets"][0]


with TemporaryDirectory() as folder:
    probe = Path(folder) / "terrain"
    probe.write_bytes(Path(__file__).with_name("terrain_fixture.py").read_bytes())
    probe.chmod(0o700)
    original = site()
    higher = site(height=50000, time=-300)
    assert original["life.cover"] == higher["life.cover"]
    assert original["bodies.land-contact"] == higher["bodies.land-contact"]
    assert math.isclose(math.hypot(*original["bodies.land-contact"]["value"]), 6371004)
    assert original["bodies.soil-rooting"]["value"] == .6
    assert original["bodies.land-grade"]["value"] == math.sqrt(2)
    cover = original["life.cover"]
    assert cover["resolutionM"] > 100000 and cover["patchWidthM"] == 16
    assert len(cover["members"]) > 1
    for layer, total in zip(("ground","canopy"), cover["value"]):
        members = [m for m in cover["members"] if m["stratum"] == layer]
        assert math.isclose(total, sum(m["fraction"] for m in members))
        if members:
            assert members[0]["id"] == original["life." + layer + "-dominant"]["value"]
    assert site(5158, "p3")["life.pool"] != original["life.pool"]
    sterile = site(setting="biosphere-fraction=0")
    assert sterile["bodies.soil-moisture"] == original["bodies.soil-moisture"]
    assert sterile["life.cover"]["value"] == [0, 0] and sterile["life.cover"]["members"] == []
    assert site(setting="settled=no")["life.cover"]["status"] == "unknown"
    assert site(radius=0)["life.cover"]["status"] == "unsupported"
    assert site(mode="wet")["life.cover"]["status"] == "inapplicable"
    assert site(mode=None)["life.cover"]["status"] == "missing"
