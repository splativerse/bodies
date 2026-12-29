"""Check the optional distant sheet against the physical provider and the actual map."""
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile

try:
    from PIL import Image
except ImportError:
    Image = None

system, sample, looks, plate, scenes = sys.argv[1:]
legacy = "planet ground bare ice air\nsun toward\ndistant light picture track focus\nfar-lights\nepoch"
forms = legacy.replace("picture", "picture sheet")


def run(*args, data=None):
    return subprocess.check_output(args, input=data, timeout=30)


def registered(capabilities):
    schema = json.loads(run(looks, "--schema", "--ray-forms", capabilities))
    return any(m["name"] == "bodies.ray.distant.sheet" for m in schema["extensions"])


assert registered(forms) and not registered(legacy)


def test(seed, host, place, layer, maps):
    def catalogue(*extra, keep=False):
        flags = [arg for v in [*layer, "temperature-min=240 K", "temperature-max=250 K",
                               "dry-exponent=0.28", *extra] for arg in ("--set", host + ".level-" + v)]
        return run(system, str(seed), "--with", "climate", *(["--keep"] if keep else []), *flags)

    def view(raw, capabilities=forms, destination=place, seconds=36000, quick=False):
        return json.loads(run(looks, host, "--place", destination, "--epoch", str(seconds),
                              "--ray-forms", capabilities, "--scenes", scenes, "--plate", plate,
                              "--maps", maps, *(["--quick"] if quick else []), data=raw))

    def omitted(row):
        assert "(sheet " not in row["scene"]
        info = row["render"][host]["sheet"]
        assert info["actual"] == "omitted" and info["reason"]
        assert any(info["reason"] in note for note in row["said"])
        return info

    wind, extinction = "east-wind=150 m/s", "ice-extinction=20 m2/kg"
    default = view(catalogue())
    assert "sheet" not in default["render"][host] and "(sheet " not in default["scene"]
    raw = catalogue(wind, extinction)
    assert "render" not in view(raw, quick=True)
    old = view(raw, legacy)
    assert "Ray" in omitted(old)["reason"]
    assert omitted(view(catalogue(wind)))["status"] == "unknown"
    assert omitted(view(catalogue(wind, "ice-extinction=0 m2/kg")))["depth"] == 0
    rows = list(map(json.loads, raw.splitlines()))
    # Scene uses a stale derived radius. The provider recomputes it from the graph.
    next(r for r in rows if r.get("id") == host)["radius"]["value"] *= 1.1
    assert "radius" in omitted(view("\n".join(map(json.dumps, rows)).encode()))["reason"]
    assert not list(maps.glob("sheet-*.png"))
    row = view(raw)
    record = row["render"][host]
    assert record["actual"] == "map" and record["picture"] == old["render"][host]["picture"]
    sheet = record["sheet"]
    assert sheet["actual"] == "sheet" and sheet["status"] == "available", sheet
    assert sheet["epochSeconds"] == row["epochSeconds"] == 36000
    assert math.isclose(record["radius"] * record["metresPerUnit"], sheet["bodyRadiusM"], rel_tol=1e-5)
    target = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host, data=raw))["targets"][0]
    observed = target["bodies.column-ice-sheet"]
    assert sheet["depth"] == observed["value"] > 0
    for key in ("provider", "revision", "unit", "status", "validity", "radiusRatio", "driftRadPerSec",
                "phaseRad", "width", "height", "rgbaSha256"):
        assert observed[key] == sheet[key], (key, observed, sheet)
    scene = row["scene"]
    assert scene.count("(sheet ") == 1
    path, radius, depth, drift = re.search(
        r'\(sheet "([^"]+)" \(radius ([^)]+)\) \(depth ([^)]+)\) \(drift ([^)]+)\) \(albedo 0.92 0.95 1\)\)', scene).groups()
    assert all(re.fullmatch(r"-?\d+(?:\.\d+)?", value) for value in (radius, depth, drift))
    assert list(map(float, (radius, depth, drift))) == [sheet[k] for k in ("radiusRatio", "depth", "driftRadPerSec")]
    assert Path(path) == maps / sheet["picture"] and Path(path).parent == maps
    assert Path(path).read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"
    if Image:
        with Image.open(path) as image:
            assert image.size == (sheet["width"], sheet["height"]) == (512, 256)
            rgba = image.convert("RGBA").tobytes()
            assert rgba[0::4] == rgba[1::4] == rgba[2::4] and set(rgba[3::4]) == {255}
            assert hashlib.sha256(rgba).hexdigest() == sheet["rgbaSha256"]
            # Each row spans equal latitude, with smaller area near the poles.
            w, h = image.size
            weights = [math.sin(math.pi*(j+.5)/h) for j in range(h)]
            rows = [sum(rgba[j*4*w:(j+1)*4*w:4]) for j in range(h)]
            mean = sum(a*b for a,b in zip(weights, rows))/(255*w*sum(weights))
            ice = target["bodies.column-ice-stock"]["value"][0]
            assert math.isclose(mean*sheet["depth"], ice*20, rel_tol=1e-10)
    assert view(raw, seconds=0)["render"][host]["sheet"]["picture"] == sheet["picture"]
    assert view(raw)["render"][host]["sheet"] == sheet
    reverse = view(catalogue("east-wind=-0.00000015 m/s", extinction))
    drift = re.search(r"\(drift (-0\.\d+)\)", reverse["scene"])[1]
    assert float(drift) == reverse["render"][host]["sheet"]["driftRadPerSec"] < 0
    kept = catalogue(wind, extinction, keep=True)
    original = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host, data=kept))["targets"][0]
    replay = view(kept)["render"][host]["sheet"]
    assert replay["depth"] == original["bodies.column-ice-sheet"]["value"]
    assert replay["rgbaSha256"] == original["bodies.column-ice-sheet"]["rgbaSha256"]
    if place == "globe":
        assert "(sheet " not in view(raw, destination="orbit")["scene"]  # local surface scene
    else:
        assert "refused" in json.loads(run(looks, host, "--at=0,0", "--scenes", scenes, "--ray-forms", forms, data=raw))


with tempfile.TemporaryDirectory() as folder:
    for seed, host, place, layer in [
        (5775, "p5", "orbit", ["pressure=100000 Pa", "radius=65650000 m", "molar-mass=2.3 g/mol",
                               "water-fraction-min=0.0001", "water-fraction-max=0.0002"]),
        (276, "p1", "globe", ["molar-mass=28 g/mol", "water-fraction-min=0.001", "water-fraction-max=0.002"]),
    ]:
        maps = Path(folder) / host
        maps.mkdir()
        test(seed, host, place, layer, maps)
