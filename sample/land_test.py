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
ordinary = check_output([sample, "--schema"], text=True)
assert "life.cover" not in ordinary and "life.growth" not in ordinary
if enabled == "0":
    absent = run([*profile, "--schema"], text=True, capture_output=True)
    assert absent.returncode and "Life" in absent.stderr
    sys.exit(0)

optional = check_output([*profile, "--schema"], text=True)
assert "life.cover" in optional and "life.growth" in optional


def site(seed=17305, body="p2", height=2, time=0, radius=8, mode="dry", setting=None):
    options = ["--set", body + "." + setting] if setting else []
    catalog = check_output([system, str(seed), "--with", "climate", "--with", "biosphere", *options])
    anchor = dict(id="site", kind="scene", parent=body, asset="survey/reference", latitude=0, longitude=30, height=height)
    result = json.loads(check_output([*profile, "site", "0", "0", "0", str(time), str(radius),
                                      "--resolution=2", "--reality=example", "--revision=one", body],
                                     input=catalog + json.dumps(anchor).encode(),
                                     env=dict(os.environ, PROBE_RESULT=mode or "", SPLATIVERSE_TERRAIN_PROBE=str(probe) if mode else "")))
    assert result["seconds"] == time and result["radius"] == radius
    target = result["targets"][0]
    growth = target["life.growth"]
    if "loads" in growth:
        world = next(row for row in map(json.loads,catalog.splitlines()) if row.get("id") == body)
        assert growth["loads"]["gravityMps2"] == world["gravity"]["value"]
        molar = world["air-weight"]["value"] / 1000
        pressure = world["climate-pressure"]["value"] * 100000
        density = pressure * molar / (8.314 * target["bodies.land-temperature"]["value"])
        assert math.isclose(growth["loads"]["gasDensityKgM3"], density)
    return target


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
    growth = original["life.growth"]
    assert growth == higher["life.growth"] and growth["resolutionM"] == cover["resolutionM"]
    assert growth["value"] == len(growth["shapes"]) > 1
    assert growth["rejected"] and all(item["reasons"] and item["budget"] for item in growth["rejected"])
    assumptions = growth["assumptions"]
    assert assumptions["windMps"] < assumptions["gustMps"] and "Illustrative" in assumptions["source"]
    assert "Assumed water potential" in growth["loads"]["source"]
    for shape in growth["shapes"]:
        member = next(m for m in cover["members"] if m["id"] == shape["id"])
        assert all(member[key] == shape[key] for key in ("fraction","form","stratum"))
        form = assumptions["forms"][shape["form"]]
        assert math.isclose(shape["crownRadiusM"], shape["heightM"] * form["crownRadiusRatio"])
        budget = shape["budget"]
        assert min(budget["remainingPa"],budget["stemRemainingNm"],budget["anchorageRemainingNm"]) >= 0
        assert math.isclose(budget["remainingPa"] + budget["liftPa"] + budget["flowLossPa"] +
                            assumptions["reservePa"], assumptions["availablePa"])
    assert site(5158, "p3")["life.pool"] != original["life.pool"]
    sterile = site(setting="biosphere-fraction=0")
    assert sterile["bodies.soil-moisture"] == original["bodies.soil-moisture"]
    assert sterile["life.cover"]["value"] == [0, 0] and sterile["life.cover"]["members"] == []
    assert sterile["life.growth"]["value"] == 0 and sterile["life.growth"]["shapes"] == []
    assert "loads" not in sterile["life.growth"] and "assumptions" not in sterile["life.growth"]
    for row, status in [(site(setting="settled=no"),"unknown"), (site(radius=0),"unsupported"),
                        (site(mode="wet"),"inapplicable"), (site(mode=None),"missing")]:
        assert row["life.cover"]["status"] == row["life.growth"]["status"] == status
        assert row["life.growth"]["value"] is None and "shapes" not in row["life.growth"]
