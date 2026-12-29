"""A declared loose layer survives catalogue edits without changing generated bodies."""
import json
import subprocess
import sys


def run(*args, data=None):
    return subprocess.check_output([sys.argv[1], *args], input=data, timeout=10)


def bodies(data):
    return {row["id"]: row for row in map(json.loads, data.splitlines()) if "id" in row}


schema = json.loads(run("--schema"))
survey, = (ext for ext in schema["extensions"] if ext["name"] == "bodies.surface.loose-survey")
assert {r["kind"] for r in survey["requires"] if r["type"] == "property"
        and r["name"] == "radius" and r["unit"] == "earth"} == {"planet", "moon"}
fields = {p["name"]: p for p in schema["properties"] if p["name"].startswith("loose-")}
units = {"loose-deposit-mass": "kg", "loose-deposit-radius": "m",
         "loose-latitude": "degree", "loose-longitude": "degree", "loose-radius": "m",
         "loose-depth": "m", "loose-friction": "", "loose-resistance": "m/s2",
         "loose-mass-area": "kg/m2", "loose-bulk-density": "kg/m3", "loose-cohesion": "Pa"}
assert {key: p["unit"] for key, p in fields.items()} == units
assert all(p["conditionalOutput"] and set(p["kinds"]) == {"planet", "moon"} for p in fields.values())

plain = bodies(run("190"))
assert not any(row.keys() & fields.keys() for row in plain.values())
settings = {"loose-latitude": 22.7011208, "loose-longitude": -151.4149915,
            "loose-radius": 125, "loose-depth": 0, "loose-friction": .15, "loose-resistance": 0}
settings.update({"loose-deposit-mass": 500, "loose-deposit-radius": 75})
args = [arg for k, v in settings.items() for arg in ("--set", f"p5.{k}={v} {units[k]}".strip())]
args.extend(["--set", "p5.m1.loose-friction=0"])
inventory = {"loose-mass-area": 12, "loose-bulk-density": 480, "loose-cohesion": 0}
args.extend(arg for k, v in inventory.items() for arg in ("--set", f"p5.m1.{k}={v} {units[k]}"))
for keep in ([], ["--keep"]):
    baseline = run("190", *keep)
    raw = run("190", *keep, *args)
    for result, control in ((raw, baseline), (run("-", data=raw), run("-", data=baseline))):
        rows = bodies(result)
        for k, value in settings.items():
            fact = rows["p5"].pop(k)
            assert fact["value"] == value and fact["origin"] == "stated" and fact.get("unit", "") == units[k]
        assert rows["p5.m1"].pop("loose-friction") == {"value": 0, "origin": "stated"}
        for k, value in inventory.items():
            assert rows["p5.m1"].pop(k) == {"value": value, "unit": units[k], "origin": "stated"}
        assert rows == bodies(control)
    edited = bodies(run("-", "--set", "p5.loose-depth=2 m", data=raw))
    assert edited["p5"]["loose-depth"] == {"value": 2, "unit": "m", "origin": "stated"}

for invalid in ("p5.loose-latitude=-91", "p5.m1.loose-longitude=181", "p5.loose-radius=0 m",
                "p5.loose-depth=-1", "p5.loose-friction=-1", "p5.loose-resistance=-.1",
                "p5.loose-mass-area=-1 kg/m2", "p5.m1.loose-bulk-density=0 kg/m3",
                "p5.loose-cohesion=-1 Pa", "p5.loose-cohesion=1 m/s2", "p5.loose-mass-area=1 kg",
                "p5.loose-deposit-mass=-1 kg", "p5.loose-deposit-radius=0 m", "p5.loose-deposit-mass=1 m",
                "star.loose-depth=2 m", "p5.loose-resistance=2 m"):
    result = subprocess.run([sys.argv[1], "190", "--set", invalid], capture_output=True, timeout=10)
    assert result.returncode != 0 and result.stderr, invalid
