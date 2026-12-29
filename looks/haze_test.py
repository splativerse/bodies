"""Compare a suspended column with its optional Ray shell, independently of ice."""
import json
import math
import re
import subprocess
import sys
import tempfile

system, sample, looks, plate, scenes, gui = sys.argv[1:]
legacy = "planet ground bare ice air\nsun toward\ndistant light track focus\nfar-lights\nepoch"
forms = legacy.replace("light track", "light veil track")
bands = forms.replace("veil", "veil picture sheet sheet-band")


def run(*args, data=None):
    return subprocess.check_output(args, input=data, timeout=30)


def registered(capabilities):
    schema = json.loads(run(looks, "--schema", "--ray-forms", capabilities))
    return next((r["fields"] for m in schema["extensions"] if m["name"] == "bodies.ray.distant.veil"
                 for r in m["requires"] if r["type"] == "capability"), [])


assert registered(forms) == registered(bands) == ["light", "veil"]
assert not registered(legacy)
schema = json.loads(run(sample, "--schema"))
needs = next(m["requires"] for m in schema["extensions"] if m["name"] == "bodies.atmosphere.haze")
for kind in ("planet", "moon"):
    assert {r["name"]: r["unit"] for r in needs if r["kind"] == kind} == {
        "radius": "earth", "level-haze-fraction": "", "level-haze-extinction": "m2/kg",
        "level-haze-base": "m", "level-haze-top": "m",
        "level-haze-red": "", "level-haze-green": "", "level-haze-blue": ""}


def catalogue(haze, pressure=100000, ice=False, vacuum=False, keep=False):
    seed, host = ("10", "p9") if vacuum else ("5775", "p5")
    settings = [] if vacuum else [f"pressure={pressure} Pa", "radius=65650000 m"]
    settings += [f"haze-{k}={v}" for k, v in haze.items() if v is not None]
    if ice:
        settings += ["molar-mass=2.3 g/mol", "water-fraction-min=0.0001", "water-fraction-max=0.0002",
                     "temperature-min=240 K", "temperature-max=250 K", "dry-exponent=0.28",
                     "ice-extinction=20 m2/kg", "east-wind=150 m/s"]
    flags = [x for setting in settings for x in ("--set", host + ".level-" + setting)]
    return run(system, seed, "--with", "climate", *(["--keep"] if keep else []), *flags)


def check(raw, status="available", omit=None, capabilities=forms, host="p5", maps=None):
    facts = json.loads(run(sample, host, "0", "0", "0", "0", "0", host, data=raw))["targets"][0]
    observed = facts["bodies.column-haze"]
    assert observed["status"] == status, observed
    place = "orbit" if host == "p5" else "globe"
    files = ["--plate", plate, "--maps", maps] if maps else []
    row = json.loads(run(looks, host, "--place", place, "--epoch", "0", "--ray-forms", capabilities,
                         "--scenes", scenes, *files, data=raw))
    record = row["render"][host]
    if omit == "absent":
        assert observed["value"] is None and "veil" not in record and "(veil " not in row["scene"]
        return
    veil = record["veil"]
    for key in ("provider", "revision", "unit", "status"):
        assert veil[key] == observed[key], veil
    assert veil.get("depth") == observed["value"]
    if observed["value"]:
        haze = observed["haze"]
        assert veil["haze"] == haze and veil["albedo"] == haze["albedo"] == [0, .5, 1]
        assert haze["referenceM"] == facts["bodies.column-radius"]["value"]
        assert math.isclose(haze["massKgM2"], facts["bodies.column-mass"]["value"] * haze["fraction"])
        assert veil["depth"] == haze["massKgM2"] * haze["extinctionM2Kg"]
        for face, height in (("innerRatio", "baseM"), ("outerRatio", "topM")):
            assert math.isclose(veil[face], (haze["referenceM"] + haze[height]) / haze["bodyRadiusM"])
    else:
        assert "haze" not in observed and "haze" not in veil
    if omit:
        assert veil["actual"] == "omitted" and "(veil " not in row["scene"]
        assert omit in veil["reason"].lower(), veil
        assert any(veil["reason"] in note for note in row["said"])
    else:
        assert veil["actual"] == "veil" and veil["validity"] == observed["validity"]
        assert row["scene"].count("(veil ") == 1
        shell = row["scene"].split("(veil ", 1)[1]
        for key, expected in [("inner", [veil["innerRatio"]]), ("outer", [veil["outerRatio"]]),
                              ("depth", [veil["depth"]]), ("albedo", veil["albedo"])]:
            assert list(map(float, re.search(r"\(" + key + r" ([^)]+)\)", shell)[1].split())) == expected
    return record


layer = dict(fraction=.0001, extinction="2 m2/kg", base="10000 m", top="20000 m", red=0, green=.5, blue=1)
raw = catalogue(layer)
base = check(raw)
assert "sheet" not in base and base["actual"] == "sphere"
assert check(catalogue(layer, keep=True))["veil"]["depth"] == base["veil"]["depth"]
assert check(catalogue(layer, pressure=50000))["veil"]["depth"] == base["veil"]["depth"] / 2
assert check(raw, omit="ray", capabilities=legacy)["veil"]["depth"] == base["veil"]["depth"]
check(catalogue({}), "unknown", "absent")
check(catalogue(dict(layer, fraction=None)), "unknown", "fraction")
check(catalogue(dict(layer, blue=None)), "unknown", "blue")
check(catalogue(dict(layer, top="10000 m")), "unsupported", "top")
check(catalogue(layer, vacuum=True), "inapplicable", "gas", host="p9")
for clear in (dict(fraction=0), dict(fraction=.0001, extinction="0 m2/kg")):
    assert check(catalogue(clear), omit="zero")["veil"]["depth"] == 0

# The physical interval exists but the edges round to one float on this giant.
check(catalogue(dict(layer, base="0 m", top="0.001 m")), omit="precision")
check(catalogue(dict(layer, extinction="2000 m2/kg")), omit="range")

if gui == "1":
    with tempfile.TemporaryDirectory() as folder:
        both = check(catalogue(layer, ice=True), capabilities=bands, maps=folder)
        assert both["sheet"]["geometry"] == "band" and both["veil"]["depth"] == base["veil"]["depth"]
        # The base is above the sheet centre but still inside its upper half.
        overlap = catalogue(dict(layer, base="3400 m"), ice=True)
        lower = check(overlap, omit="sheet", capabilities=bands, maps=folder)
        assert lower["sheet"] == both["sheet"]
        centre = lower["sheet"]["radiusRatio"]
        assert centre < lower["veil"]["innerRatio"] < centre + lower["sheet"]["thicknessRatio"]/2
        # With no sheet drawn the veil can still render independently.
        assert check(overlap)["veil"]["depth"] == base["veil"]["depth"]
