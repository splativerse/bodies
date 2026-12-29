"""Compare the scoped atmospheric preview with independent full globe exports."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

system, looks, plate, scenes = sys.argv[1:]
forms = ("planet ground bare ice air\nsun toward\ndistant light picture track focus epoch-focus "
         "sheet sheet-band sheet-detail sheet-profile sheet-depth16 veil\nfar-lights\nepoch")


def catalogue(*extra, extinction=.25, source="ice-source=regional"):
    settings = [f"level-{source}", "level-east-wind=25 m/s", f"level-ice-extinction={extinction} m2/kg", *extra]
    flags = [arg for setting in settings for arg in ("--set", "p2." + setting)]
    return subprocess.check_output([system, "704", "--with", "climate", *flags], timeout=30)


def inspect(raw, seconds, capabilities=forms):
    args = [looks, "--scenes", scenes, "--ray-forms", capabilities, "--epoch", str(seconds)]
    rows = subprocess.check_output([*args, "--quick", "--preview-only", "p2", "--preview-sheet", preview],
                                   input=raw, timeout=30)
    offers = {row["id"]: row for row in map(json.loads, rows.splitlines())}
    assert len(offers) > 1
    for host, row in offers.items():
        assert not {"scene", "files", "render"}.intersection(row)
        if host != "p2":
            assert not {"previewFocus", "previewSheet", "previewVeil"}.intersection(row)
    offer = offers["p2"]
    scene = json.loads(subprocess.check_output(
        [*args, "p2", "--place", "globe", "--plate", plate, "--maps", full], input=raw,
        env=dict(os.environ, SPLATIVERSE_ICE_CACHE="off"), timeout=30))
    record = scene["render"]["p2"]
    assert offer["previewFocus"] == record["focusFrame"]
    assert offer.get("previewVeil") == record.get("veil")
    sheet = offer["previewSheet"]
    assert sheet == record["sheet"] and sheet["epochSeconds"] == seconds
    if sheet["actual"] == "sheet":
        assert sheet["albedo"] == [.92, .95, 1]
        for image in (sheet, sheet["detail"]):
            name = image["picture"]
            assert (preview / name).read_bytes() == (full / name).read_bytes()
    return sheet


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    os.environ["XDG_CACHE_HOME"] = str(root / "cache")
    preview, full = root / "tick", root / "export"
    preview.mkdir()
    full.mkdir()
    raw = catalogue()
    quick = [looks, "--scenes", scenes, "--ray-forms", forms, "--epoch", "343707", "--quick"]
    for scope in ([], ["--preview-only", "-"], ["--preview-only", "p2"]):
        assert b"previewSheet" not in subprocess.check_output([*quick, *scope], input=raw, timeout=30)
    for scope in ([], ["--preview-only", "-"], ["--preview-only", "p2", "--place", "moons"]):
        rejected = subprocess.run([*quick, *scope, "--preview-sheet", preview], input=raw,
                                  capture_output=True, timeout=30)
        assert rejected.returncode and b"--preview-sheet" in rejected.stderr
    plain = subprocess.check_output([system, "704", "--with", "climate"], timeout=30)
    offer = json.loads(subprocess.check_output([*quick, "p2", "--preview-only", "p2", "--preview-sheet", preview],
                                               input=plain, timeout=30))
    assert "previewFocus" in offer and not {"previewSheet", "previewVeil"}.intersection(offer)
    assert not list(preview.iterdir())

    first = inspect(raw, 343707)
    files = {p.name: p.stat().st_mtime_ns for p in preview.iterdir()}
    assert files.keys() == {first["picture"], first["detail"]["picture"]}
    held = inspect(raw, 343706.75)
    assert held["phaseRad"] != first["phaseRad"] and held["picture"] == first["picture"]
    assert files == {p.name: p.stat().st_mtime_ns for p in preview.iterdir()}
    next_step = inspect(raw, 343708)
    assert first["regional"]["step"] + 1 == next_step["regional"]["step"]
    assert first["picture"] != next_step["picture"] and first["detail"] == next_step["detail"]
    assert inspect(raw, 343707.25)["picture"] == next_step["picture"]
    assert inspect(raw, 343707) == first
    assert inspect(catalogue("pressure=0.45 bar"), 343707)["picture"] != first["picture"]
    assert inspect(raw, 343707) == first

    clear = inspect(catalogue(extinction=0), 343707)
    assert clear["actual"] == "omitted" and clear["status"] == "available" and clear["depth"] == 0
    refused = inspect(catalogue("level-upper-east-wind=20 m/s"), 343707)
    assert refused["actual"] == "omitted" and refused["status"] == "unsupported"
    assert "depth" not in refused and "common wind" in refused["reason"]
    legacy = inspect(raw, 343707, forms.replace("sheet-depth16", ""))
    assert legacy["actual"] == "omitted" and legacy["depth"] > 0 and "sheet-depth16" in legacy["reason"]
    band = inspect(catalogue("level-haze-fraction=0", source="ice-latitude=80 degree"), 343707)
    assert "fractions" in band and "regional" not in band and band["band"]["latitudeDeg"] == 80

    # Verify a damaged image even at the same step. An unwritable destination
    # must preserve the reason for omission and the positive observed depth.
    image = preview / first["picture"]
    image.write_bytes(b"broken")
    assert inspect(raw, 343707) == first
    image.unlink()
    image.mkdir()
    rows = subprocess.check_output([*quick, "--preview-only", "p2", "--preview-sheet", preview, "p2"],
                                   input=raw, timeout=30)
    failed = json.loads(rows)["previewSheet"]
    assert failed["actual"] == "omitted" and failed["depth"] == first["depth"]
    assert "write failed" in failed["reason"] and "picture" not in failed
