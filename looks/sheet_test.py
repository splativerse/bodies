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
bands = forms.replace("sheet", "sheet sheet-band")
details = bands.replace("sheet-band", "sheet-band sheet-detail")
profiles = details.replace("sheet-detail", "sheet-detail sheet-profile")
shear = profiles.replace("sheet-profile", "sheet-profile sheet-shear")
flow = shear.replace("sheet-shear", "sheet-shear sheet-flow")
taper = profiles.replace("sheet-profile", "sheet-profile sheet-taper")


def run(*args, data=None):
    return subprocess.check_output(args, input=data, timeout=30)


def registered(capabilities):
    schema = json.loads(run(looks, "--schema", "--ray-forms", capabilities))
    needs = next((m["requires"] for m in schema["extensions"] if m["name"] == "bodies.ray.distant.sheet"), [])
    if needs:
        assert {(r["kind"], r["unit"]) for r in needs if r["type"] == "property" and r["name"] == "level-ice-taper"} == {
            ("planet", ""), ("moon", "")}
    return next((r["fields"] for r in needs if r["type"] == "capability"), [])


assert registered(forms) == ["light", "picture", "sheet"]
assert registered(bands) == [*registered(forms), "sheet-band"]
assert registered(details) == [*registered(bands), "sheet-detail"]
assert registered(profiles) == [*registered(details), "sheet-profile"]
assert registered(taper) == [*registered(profiles), "sheet-taper"]
assert registered(taper.replace("sheet-profile ", "")) == registered(details)
assert registered(taper.replace("sheet-band ", "")) == registered(forms)
assert registered(shear) == [*registered(profiles), "sheet-shear"]
assert registered(flow) == [*registered(shear), "sheet-flow"]
assert registered(flow.replace("sheet-shear ", "")) == registered(profiles)
assert registered(shear.replace("sheet-profile ", "")) == registered(details)
coarse_profiles = profiles.replace("sheet-detail ", "")
assert registered(taper.replace("sheet-detail ", "")) == registered(coarse_profiles)
assert registered(coarse_profiles) == [*registered(bands), "sheet-profile"]
assert registered(coarse_profiles.replace("sheet-band ", "")) == registered(forms)
assert registered(details.replace("sheet-band ", "")) == registered(forms)
assert not registered(legacy) and not registered(forms.replace("sheet", "sheet-band"))


def bilinear(pixels, u, v, repeat_y):
    w, h = pixels.size
    x, y = u*w-.5, v*h-.5
    i, j = math.floor(x), math.floor(y)
    return sum(pixels.getpixel((a % w, b % h if repeat_y else min(h-1, max(b, 0))))
               * (1-abs(x-a)) * (1-abs(y-b)) for a in (i,i+1) for b in (j,j+1))/255


def check_probes(raw, host, observed, path, tile_path):
    if Image:
        with Image.open(path) as image:
            pixels = image.convert("L")
        if tile_path:
            info = observed["detail"]
            with Image.open(tile_path) as image:
                assert image.size == (info["width"], info["height"]) == (512, 512)
                tile = image.convert("L")
                rgba = image.convert("RGBA").tobytes()
            assert hashlib.sha256(rgba).hexdigest() == info["rgbaSha256"]
            assert 2*sum(tile.tobytes()) == 255*tile.width*tile.height
            assert tile.getextrema() == (0, 255)
    seam = math.degrees(observed["phaseRad"]) - 180
    depths = []
    for lat, lon in [(0, 0), (42.5, 72.25), (-23.1, seam), (-45, -135), (90, 0), (-90, 0), (87, 24),
                     (15, 180), (15, -180)]:
        a, b = map(math.radians, (lat, lon))
        xyz = (math.cos(a)*math.sin(b), math.sin(a), math.cos(a)*math.cos(b))
        target = json.loads(run(sample, host, *map(str, xyz), "36000", "0", host, data=raw))["targets"][0]
        field = target["bodies.column-ice-sheet"]
        probe = field["probe"]
        assert field == dict(observed, probe=probe)
        assert math.isclose(probe["latitudeDeg"], lat) and math.isclose(probe["longitudeDeg"], lon)
        depths.append(probe["opticalDepth"])
        assert ("resolvedDepth" in probe) == bool(tile_path)
        if tile_path:
            assert 0 <= probe["resolvedDepth"] <= 2*depths[-1]
        if Image:
            v = .5 - lat/180
            phases = [(1, observed["phaseRad"])]
            if "upperPhaseRad" in observed:
                shares = observed["profile"]["fractions"]
                phases = [(sum(shares[:2]), observed["phaseRad"]), (sum(shares[2:]), observed["upperPhaseRad"])]
            expected = resolved = 0
            for index, (weight, phase) in enumerate(phases):
                u = .5 + (b-phase)/math.tau
                coarse_u = u
                if "flow" in observed:
                    f, y = observed["flow"], math.sin(a)
                    offset = f["phaseRad"] + f["sineRad"]*math.sin(11*y) + f["cosineRad"]*math.cos(23*y)
                    coarse_u = .5 + (b-offset)/math.tau
                depth = weight * bilinear(pixels, coarse_u, v, False)*field["value"]
                expected += depth
                if tile_path:
                    n = info["repeats"]
                    if index and "flow" in observed:
                        n = -n
                    sample_value = bilinear(tile, n*u, n*v/2, True)
                    t = min(1, math.cos(a)/.1)
                    resolved += depth * (1 + (2*sample_value-1)*t*t*(3-2*t))
            assert math.isclose(depths[-1], expected, abs_tol=1e-12)
            if tile_path:
                assert math.isclose(probe["resolvedDepth"], resolved, abs_tol=1e-8)
    assert depths[0] == observed["probe"]["opticalDepth"] and len(set(depths)) > 1
    assert math.isclose(depths[-1], depths[-2], abs_tol=1e-12)


def test(seed, host, place, settings, maps, resolved):
    def catalogue(*extra, keep=False, profile=settings):
        flags = [arg for v in [*profile, "temperature-min=240 K", "temperature-max=250 K",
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

    def untapered(result, reference, reason):
        layer = result["render"][host]["sheet"]
        assert result["scene"] == reference["scene"] and "(taper " not in result["scene"]
        assert "taper" not in layer and reason in layer["taperReason"]
        assert any(layer["taperReason"] in note for note in result["said"])

    wind, extinction = "east-wind=150 m/s", "ice-extinction=20 m2/kg"
    default = view(catalogue())
    assert "sheet" not in default["render"][host] and "(sheet " not in default["scene"]
    raw = catalogue(wind, extinction)
    assert "render" not in view(raw, quick=True)
    old = view(raw, legacy)
    assert "Ray" in omitted(old)["reason"]
    assert omitted(view(catalogue(wind)))["status"] == "unknown"
    assert omitted(view(catalogue("wind-source=ascent")))["status"] == "unknown"
    assert omitted(view(catalogue(wind, extinction, "wind-source=ascent")))["status"] == "unsupported"
    assert omitted(view(catalogue("upper-east-wind=0 m/s"), shear))["status"] == "unknown"
    assert omitted(view(catalogue("ice-taper=0"), taper))["status"] == "unknown"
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
    assert sheet["geometry"] == "thin" and "thicknessRatio" not in sheet
    assert any(sheet["reason"] in note for note in row["said"])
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
    assert not list(maps.glob("sheet-detail-*.png"))
    capable = view(raw, bands)
    rendered = capable["render"][host]["sheet"]
    full = view(raw, details)
    loaded = full["render"][host]["sheet"]
    profiled = view(raw, profiles)
    applied = profiled["render"][host]["sheet"]
    tile_path = None
    if resolved:
        assert "sheet-band" in sheet["reason"] and rendered["geometry"] == "band"
        thickness = re.search(r"\(thickness (0\.\d+)\)\)", capable["scene"])[1]
        assert float(thickness) == rendered["thicknessRatio"] == observed["thicknessRatio"] > 0
        assert capable["scene"].replace(f" (thickness {thickness})", "") == scene
        expected = dict(sheet, geometry="band", thicknessRatio=float(thickness))
        del expected["reason"]
        assert "sheet-detail" in rendered["detailReason"]
        assert rendered == dict(expected, detailReason=rendered["detailReason"])
        assert loaded == dict(expected, detail=loaded["detail"])
        tile_path = maps / loaded["detail"]["picture"]
        assert loaded["detail"] == dict(observed["detail"], picture=tile_path.name)
        repeats = loaded["detail"]["repeats"]
        assert repeats == 2*round(math.pi*sheet["radiusRatio"]/(32*float(thickness)))
        assert full["scene"].replace(f' (detail "{tile_path}" {repeats})', "") == capable["scene"]
        # Switching support changes only the two faces and vertical shares.
        assert applied == dict(loaded, **observed["profile"])
        coarse = view(raw, coarse_profiles)
        assert coarse["render"][host]["sheet"] == dict(rendered, **observed["profile"])
        assert "(profile " in coarse["scene"] and "(detail " not in coarse["scene"]
        match = re.search(r"\(radius ([\d.]+)\).*\(thickness ([\d.]+)\) \(profile ([\d. ]+)\)",
                          profiled["scene"].split("(sheet ")[1])
        assert float(match[1]) == applied["radiusRatio"] != loaded["radiusRatio"]
        assert float(match[2]) == applied["thicknessRatio"] != loaded["thicknessRatio"]
        assert list(map(float, match[3].split())) == applied["fractions"]
    else:
        assert "thicknessRatio" not in observed and "detail" not in observed and "unresolved" in sheet["validity"]
        assert "profile" not in observed and applied == loaded and profiled["scene"] == full["scene"]
        assert loaded == rendered == sheet and full["scene"] == capable["scene"] == scene
    check_probes(raw, host, observed, path, tile_path)
    assert view(raw, shear)["render"][host]["sheet"] == applied
    assert view(raw, taper)["render"][host]["sheet"] == applied and "taper" not in applied
    shaped = catalogue(wind, extinction, "ice-taper=0.75")
    if resolved:
        for amount in (0, 0.75):
            source = shaped if amount else catalogue(wind, extinction, "ice-taper=0")
            field = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host,
                                   data=source))["targets"][0]["bodies.column-ice-sheet"]
            result = view(source, taper)
            layer = result["render"][host]["sheet"]
            assert layer == dict(applied, validity=field["validity"], taper=amount) and field["taper"] == amount
            assert result["scene"] == profiled["scene"].replace(
                f'(detail "{tile_path}" {repeats})', f'(detail "{tile_path}" {repeats}) (taper {amount})')
        if host == "p5":
            tick = json.loads(run(looks, host, "--quick", "--preview-only", host, "--preview-sheet", maps,
                                  "--epoch", "36000", "--scenes", scenes, "--ray-forms",
                                  taper.replace("track focus", "track focus epoch-focus"), data=shaped))
            assert tick["previewSheet"] == layer
            for capabilities, reference, reason in [
                (profiles, profiled, "sheet-taper"), (forms, row, "sheet-band"),
                (taper.replace("sheet-profile ", ""), full, "sheet-profile"),
                (taper.replace("sheet-detail ", ""), coarse, "sheet-detail"),
            ]:
                untapered(view(shaped, capabilities), reference, reason)
            # A reader can support detail even if the tile cannot be saved.
            tile_path.unlink()
            tile_path.mkdir()
            untapered(view(shaped, taper), coarse, "write failed")
            tile_path.rmdir()
            assert view(shaped, taper)["render"][host]["sheet"] == layer
            for conflict in [("upper-east-wind=0 m/s",), ("ice-slip=0",),
                             ("upper-east-wind=0 m/s", "ice-deformation=0")]:
                mixed = catalogue(wind, extinction, "ice-taper=0", *conflict)
                omitted(view(mixed, flow.replace("sheet-flow", "sheet-flow sheet-taper")))
    else:
        assert "profile" in omitted(view(shaped, taper))["reason"]
    split = catalogue(wind, extinction, "upper-east-wind=-75 m/s")
    for capabilities, reference in [(profiles, profiled), (details, full), (forms, row), (shear, profiled)]:
        if resolved and capabilities == shear:
            continue
        fallback = view(split, capabilities)
        layer = fallback["render"][host]["sheet"]
        assert fallback["scene"] == reference["scene"]
        assert any(layer["shearReason"] in note for note in fallback["said"])
        assert "upperDriftRadPerSec" not in layer and "upperPhaseRad" not in layer
    if resolved:
        field = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host,
                               data=split))["targets"][0]["bodies.column-ice-sheet"]
        check_probes(split, host, field, path, tile_path)
        for capabilities, reference in [(shear, profiled), (shear.replace("sheet-detail ", ""), coarse)]:
            result = view(split, capabilities)
            layer = result["render"][host]["sheet"]
            assert layer == dict(reference["render"][host]["sheet"], validity=field["validity"],
                                 upperDriftRadPerSec=field["upperDriftRadPerSec"], upperPhaseRad=field["upperPhaseRad"])
            form = re.search(r" \(upper-drift (-0\.\d+)\)", result["scene"])
            assert float(form[1]) == layer["upperDriftRadPerSec"] == -layer["driftRadPerSec"]/2
            assert result["scene"].replace(form[0], "") == reference["scene"]
        held = view(catalogue(wind, extinction, "upper-east-wind=0 m/s"), shear)
        assert "(upper-drift 0)" in held["scene"] and held["render"][host]["sheet"]["upperPhaseRad"] == 0
        ascent = catalogue(wind, extinction, "ice-slip=1")
        field = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host,
                               data=ascent))["targets"][0]["bodies.column-ice-sheet"]
        moving = view(ascent, shear)
        layer = moving["render"][host]["sheet"]
        assert layer["momentum"] == field["momentum"]
        assert layer["upperPhaseRad"] == field["upperPhaseRad"]
        assert float(re.search(r"\(upper-drift ([^)]+)\)", moving["scene"])[1]) == field["upperDriftRadPerSec"]
        fallback = view(ascent, profiles)
        assert fallback["scene"] == profiled["scene"]
        assert "sheet-shear" in fallback["render"][host]["sheet"]["shearReason"]
        if host == "p5":
            shared = catalogue(wind, extinction, "upper-east-wind=-75 m/s", "ice-deformation=0.75")
            field = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host,
                                   data=shared))["targets"][0]["bodies.column-ice-sheet"]
            check_probes(shared, host, field, path, tile_path)
            moving = view(shared, flow)
            info = moving["render"][host]["sheet"]
            assert info["flow"] == field["flow"]
            tick = json.loads(run(looks, host, "--quick", "--preview-only", host, "--preview-sheet", maps,
                                  "--epoch", "36000", "--scenes", scenes, "--ray-forms",
                                  flow.replace("track focus", "track focus epoch-focus"), data=shared))
            assert tick["previewSheet"] == info
            form = re.search(r" \(flow ([^)]+)\)", moving["scene"])
            assert info["flowCoefficients"] == list(map(float, form[1].split()))
            lower, upper = field["driftRadPerSec"], field["upperDriftRadPerSec"]
            assert list(map(float, form[1].split())) == [(lower+upper)/2, .028*.75, 11*(lower-upper),
                                                          .009*.75, 19*(lower-upper)]
            fallback = view(shared, shear)
            assert fallback["scene"] == moving["scene"].replace(form[0], "") == view(split, shear)["scene"]
            info = fallback["render"][host]["sheet"]
            assert "flow" not in info and "sheet-flow" in info["flowReason"]
            assert any(info["flowReason"] in note for note in fallback["said"])
    else:
        missing = catalogue(wind, extinction, "upper-east-wind=0 m/s", "ice-deformation=1")
        assert "profile" in omitted(view(missing, flow))["reason"]
    if Image:
        with Image.open(path) as image:
            assert image.size == (sheet["width"], sheet["height"]) == (512, 256)
            rgba = image.convert("RGBA").tobytes()
            assert rgba[0::4] == rgba[1::4] == rgba[2::4] and set(rgba[3::4]) == {255}
            assert hashlib.sha256(rgba).hexdigest() == sheet["rgbaSha256"]
            # Each row spans equal latitude, with smaller area near the poles.
            w, h = image.size
            d = math.pi/h
            weights = [math.sin((j+.5)*d)*2*(1-math.cos(d))/d for j in range(h)]
            weights[0] = weights[-1] = 1-2*math.sin(d/2)*math.cos(d)/d
            assert all(len(set(rgba[j*4*w:(j+1)*4*w:4])) == 1 for j in (0,h-1))
            rows = [sum(rgba[j*4*w:(j+1)*4*w:4]) for j in range(h)]
            mean = sum(a*b for a,b in zip(weights, rows))/(255*w*2)
            ice = target["bodies.column-ice-stock"]["value"][0]
            assert math.isclose(mean*sheet["depth"], ice*20, rel_tol=1e-10)
    initial = view(raw, details, seconds=0)["render"][host]["sheet"]
    assert initial["picture"] == sheet["picture"] and initial.get("detail") == loaded.get("detail")
    assert view(raw)["render"][host]["sheet"] == sheet
    reverse = view(catalogue("east-wind=-0.00000015 m/s", extinction))
    drift = re.search(r"\(drift (-0\.\d+)\)", reverse["scene"])[1]
    assert float(drift) == reverse["render"][host]["sheet"]["driftRadPerSec"] < 0
    kept = catalogue(wind, extinction, keep=True)
    original = json.loads(run(sample, host, "0", "0", "0", "36000", "0", host, data=kept))["targets"][0]
    replay = view(kept)["render"][host]["sheet"]
    assert replay["depth"] == original["bodies.column-ice-sheet"]["value"]
    assert replay["rgbaSha256"] == original["bodies.column-ice-sheet"]["rgbaSha256"]
    # The same pressure, reference gas and parcel must produce identical
    # optical inputs whether the mean comes from the mixture or an override.
    no_mass = [v for v in settings if not v.startswith("molar-mass=")]
    initial = catalogue(wind, extinction, profile=no_mass)
    if place == "globe":
        derived = view(initial, profiles)
        assert derived["render"][host]["sheet"]["actual"] == "sheet"
        mass = next(r for r in map(json.loads, initial.splitlines()) if r.get("id") == host)["air-weight"]["value"]
        equal = view(catalogue(wind, extinction, f"molar-mass={mass} g/mol", profile=no_mass), profiles)
        assert derived["render"][host]["sheet"] == equal["render"][host]["sheet"]
        assert derived["scene"] == equal["scene"]
        assert "(sheet " not in view(raw, destination="orbit")["scene"]  # local surface scene
    else:
        assert omitted(view(initial, profiles))["status"] == "unknown"
        # The inner face is 1 m above a 65,646,784 m sphere. The provider
        # resolves it in double precision, but Ray's shader cannot.
        near = catalogue(wind, "ice-extinction=1 m2/kg", profile=[
            "pressure=100000 Pa", "radius=65646785 m", "molar-mass=2.3 g/mol",
            "water-fraction-min=0.005", "water-fraction-max=0.01"])
        limited = view(near, details)
        thin = limited["render"][host]["sheet"]
        assert thin["geometry"] == "thin" and "precision" in thin["reason"]
        assert "thicknessRatio" not in thin and "detail" not in thin and "(thickness " not in limited["scene"]
        # An unresolved profile edge alone need not lose the uniform slab.
        rounded = [
            "pressure=100000 Pa", "radius=65646785 m", "molar-mass=2.3 g/mol",
            "water-fraction-min=0.002", "water-fraction-max=0.004"]
        near = catalogue(wind, "ice-extinction=1 m2/kg", profile=rounded)
        limited = view(near, profiles)
        assert limited["render"][host]["sheet"]["geometry"] == "band"
        assert limited["scene"] == view(near, details)["scene"]
        assert any("precision" in note for note in limited["said"])
        near = catalogue(wind, "ice-extinction=1 m2/kg", "ice-taper=0.5", profile=rounded)
        untapered(view(near, taper), limited, "precision")
        assert "refused" in json.loads(run(looks, host, "--at=0,0", "--scenes", scenes, "--ray-forms", forms, data=raw))


with tempfile.TemporaryDirectory() as folder:
    for seed, host, place, layer, resolved in [
        (5775, "p5", "orbit", ["pressure=100000 Pa", "radius=65650000 m", "molar-mass=2.3 g/mol",
                               "water-fraction-min=0.0001", "water-fraction-max=0.0002"], True),
        (276, "p1", "globe", ["molar-mass=28 g/mol", "water-fraction-min=0.001", "water-fraction-max=0.002"], False),
        (276, "p1", "globe", ["molar-mass=28 g/mol", "water-fraction-min=0.003", "water-fraction-max=0.006"], True),
    ]:
        maps = Path(folder) / f"{host}-{resolved}"
        maps.mkdir()
        test(seed, host, place, layer, maps, resolved)


def seasonal(maps, latitude=80, *extra, keep=False):
    flags = [flag for setting in (f"ice-latitude={latitude} degree", "east-wind=25 m/s",
                                  "ice-extinction=2 m2/kg", *extra)
             for flag in ("--set", "p2.level-" + setting)]
    raw = run(system, "704", "--with", "climate", *(["--keep"] if keep else []), *flags)
    facts = json.loads(run(sample, "p2", "0", "0", "0", "0", "0", "p2", data=raw))["targets"][0]
    observed = facts["bodies.column-ice-sheet"]
    source = facts["bodies.column-band-ice"]
    if latitude != 80 or extra:
        assert observed["status"] == source["status"] == "unsupported"
        assert observed["value"] is None and "band" not in observed
        return
    scene = json.loads(run(looks, "p2", "--place", "globe", "--epoch", "0", "--ray-forms", profiles,
                           "--scenes", scenes, "--plate", plate, "--maps", maps, data=raw))
    loaded = scene["render"]["p2"]["sheet"]
    assert loaded["geometry"] == "band" and loaded["status"] == "available"
    # The clear sea-level sample and first icy sample bracket the base.
    profile = observed["profile"]
    base = (profile["radiusRatio"] - profile["thicknessRatio"]/2 - 1)*loaded["bodyRadiusM"]
    parcel = facts["bodies.column-ice-supply"]["parcel"]
    assert 0 < base < parcel["levels"][1]["riseM"]
    assert loaded["fractions"] == profile["fractions"] and "(profile " in scene["scene"]
    assert math.isclose(sum(loaded["fractions"]), 1) and "(upper-drift " not in scene["scene"]
    assert source["value"] > 0 and source["step"] == 9
    assert loaded["band"] == observed["band"] == dict(latitudeDeg=80, step=9, iceKgM2=source["value"])
    assert loaded["depth"] == observed["value"]
    for key in ("rgbaSha256", "driftRadPerSec", "width", "height"):
        assert loaded[key] == observed[key]
    for key in ("radiusRatio", "thicknessRatio"):
        assert loaded[key] == profile[key]
    if Image:
        with Image.open(Path(maps)/loaded["picture"]) as image:
            assert image.size == (512, 1024)
            assert hashlib.sha256(image.convert("RGBA").tobytes()).hexdigest() == loaded["rgbaSha256"]

    if keep:
        return
    # This boundary changes both the centroid and the instantaneous slab
    # thickness enough to change a tile count derived from that step alone.
    # Keep the same patterns and let only the declared wind turn them.
    drift = 25/loaded["bodyRadiusM"]
    year = int(source["yearSeconds"])
    assert loaded["revision"] == "12" and loaded["detail"]["repeats"] == 128
    for offset in (100*year, -100*year):
        previous = None
        for seconds in (offset+3583113, offset+3583114, offset+3583113):
            target = json.loads(run(sample, "p2", "0", "0.984807753012208", "0.17364817766693041",
                                    str(seconds), "0", "p2", data=raw))["targets"][0]
            field = target["bodies.column-ice-sheet"]
            row = json.loads(run(looks, "p2", "--place", "globe", "--epoch", str(seconds),
                                 "--ray-forms", details, "--scenes", scenes, "--plate", plate,
                                 "--maps", maps, data=raw))
            layer = row["render"]["p2"]["sheet"]
            assert field["band"]["step"] == (12 if seconds-offset == 3583113 else 13)
            assert field["band"] == layer["band"]
            assert layer["picture"] == loaded["picture"] and layer["detail"] == loaded["detail"]
            assert field["rgbaSha256"] == loaded["rgbaSha256"]
            assert field["detail"]["repeats"] == layer["detail"]["repeats"]
            assert field["phaseRad"] == layer["phaseRad"]
            assert field["driftRadPerSec"] == layer["driftRadPerSec"] == drift
            assert float(re.search(r"\(drift ([^)]+)\)", row["scene"])[1]) == drift
            if previous:
                delta = math.remainder(field["phaseRad"]-previous["phaseRad"], math.tau)
                assert math.isclose(delta, (seconds-before)*drift, abs_tol=1e-11)
                assert field["radiusRatio"] != previous["radiusRatio"]
                assert field["value"] != previous["value"]
            else:
                original = field
            previous, before = field, seconds
        assert field == original


with tempfile.TemporaryDirectory() as folder:
    seasonal(folder)
    seasonal(folder, keep=True)
    seasonal(folder, 81)
    seasonal(folder, 80, "temperature-min=230 K")

# A selected latitude cannot manufacture a seasonal land climate on
# an airless world, a groundless atmosphere or an unsupported moon.
for seed, host in [("10", "p9"), ("278", "p7"), ("1", "p5.m1")]:
    raw = run(system, seed, "--with", "climate", "--set", f"{host}.level-ice-latitude=80 degree",
              "--set", f"{host}.level-east-wind=25 m/s", "--set", f"{host}.level-ice-extinction=2 m2/kg")
    facts = json.loads(run(sample, host, "0", "0", "1", "0", "0", host, data=raw))["targets"][0]
    sheet = facts["bodies.column-ice-sheet"]
    assert sheet["status"] == "inapplicable" and sheet["value"] is None
    assert not {"band", "probe", "rgbaSha256"}.intersection(sheet)


# A legacy consumer must never interpret the high byte as the whole
# optical field. Keep this an explicit omission, independent of profile support.
high = flow.replace('sheet-flow', 'sheet-flow sheet-depth16')
assert registered(high) == [*registered(flow), 'sheet-depth16']
with tempfile.TemporaryDirectory() as folder:
    raw = run(system, '704', '--with', 'climate', '--set', 'p2.level-ice-source=regional',
              '--set', 'p2.level-east-wind=25 m/s', '--set', 'p2.level-ice-extinction=0.25 m2/kg')
    observed = json.loads(run(sample, 'p2', '0', '0', '0', '36000', '0', 'p2', data=raw))['targets'][0]
    fact = observed['bodies.column-ice-sheet']
    for precision, capabilities in [(8, flow), (16, high)]:
        scene = json.loads(run(looks, 'p2', '--place', 'globe', '--epoch', '36000', '--ray-forms', capabilities,
                               '--scenes', scenes, '--plate', plate, '--maps', folder, data=raw))
        result = scene['render']['p2']['sheet']
        assert result['regional'] == fact['regional']
        if precision == 8:
            assert result['actual'] == 'omitted' and 'sheet-depth16' in result['reason']
            assert '(sheet ' not in scene['scene'] and any(result['reason'] in s for s in scene['said'])
            continue
        assert result['precision'] == fact['precision'] == 16 and '(precision 16)' in scene['scene']
        assert result['rgbaSha256'] == fact['rgbaSha256'] and result['depth'] == fact['value']
        if Image:
            with Image.open(Path(folder) / result['picture']) as image:
                pixels = image.convert('RGBA')
            assert hashlib.sha256(pixels.tobytes()).hexdigest() == fact['rgbaSha256']
            assert pixels.getchannel('R').tobytes() == pixels.getchannel('B').tobytes()
            assert pixels.getchannel('R').tobytes() != pixels.getchannel('G').tobytes()

    # Seasonal ice moves vertically. Its annual ice centroid should keep
    # the angular drift continuous across changes in the active budget.
    lifted = run(system, "704", "--with", "climate", "--set", "p2.level-ice-source=regional",
                 "--set", "p2.level-wind-source=ascent", "--set", "p2.level-ice-extinction=0.25 m2/kg")
    fields = []
    for seconds in ("36000", "12957624"):
        target = json.loads(run(sample, "p2", "0", "0", "0", seconds, "0", "p2", data=lifted))["targets"][0]
        fact = target["bodies.column-ice-sheet"]
        scene = json.loads(run(looks, "p2", "--place", "globe", "--epoch", seconds, "--ray-forms", high,
                               "--scenes", scenes, "--plate", plate, "--maps", folder, data=lifted))
        layer = scene["render"]["p2"]["sheet"]
        evidence = layer["ascentWind"]
        assert evidence == fact["ascentWind"] and evidence["profiles"] > 1
        assert evidence["speedRadiusM"] == layer["bodyRadiusM"]
        assert layer["rgbaSha256"] == fact["rgbaSha256"]
        drift = fact["driftRadPerSec"]
        assert float(re.search(r"\(drift ([^)]+)\)", scene["scene"])[1]) == layer["driftRadPerSec"] == drift < 0
        assert math.isclose(drift*evidence["speedRadiusM"], evidence["speedMps"])
        assert math.isclose(fact["phaseRad"], math.remainder(int(seconds)*drift, math.tau))
        fields.append(fact)
    assert fields[0]["regional"]["step"] != fields[1]["regional"]["step"]
    assert fields[0]["regional"]["centroidM"] != fields[1]["regional"]["centroidM"]
    assert fields[0]["ascentWind"] == fields[1]["ascentWind"]
    assert fields[0]["driftRadPerSec"] == fields[1]["driftRadPerSec"]
