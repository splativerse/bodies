"""Compare the registered envelope, Standpoint, sampling and Plate at one body."""
import json
import math
import re
import subprocess
import sys

system, regions, sample, plate = sys.argv[1:]


def run(*cmd, source=None):
    return subprocess.check_output(cmd, input=source, timeout=10)


def body(raw, name):
    return next(row for row in map(json.loads, raw.splitlines()) if row.get("id") == name)


def generated(*flags):
    return run(system, "278", "--with", "places", "--with", "climate", *flags)


def at(target):
    return json.loads(run(sample, target, "0", "0", "0", "0", "0", target, source=catalog))["targets"][0]


def bands(raw, target="p7"):
    png = run(plate, "--surface-map", target, "128", source=raw)
    match = re.search(rb"tEXtbandFrequency\0([0-9]+\.[0-9]+)", png)
    return float(match[1]) if match else None


module, = [m for m in json.loads(run(system, "--schema"))["extensions"]
           if m["name"] == "bodies.atmosphere.envelope"]
assert any(r["name"] == "day" and r["unit"] == "hour" for r in module["requires"])
found = run(system, "--find", "class=giant balance>500 envelope-jet-spacing>0", "--seeds", "334")
assert body(found, "p3")["seed"] == 334

catalog = generated()
groundless = body(catalog, "p7")
facts = json.loads(run(regions, "p7", source=catalog))["standpoint"]["facts"]
point = at("p7")
for key, field in groundless.items():
    if key.startswith("envelope-"):
        observation = point["bodies." + key]
        assert field == facts[key]
        assert observation["value"] == field["value"] and observation["unit"] == field.get("unit", "")
        assert observation["uncertainty"] is None and "Global" in observation["validity"]

radius = groundless["radius"]["value"] * 6371000
rotation = math.tau / (groundless["day"]["value"] * 3600)
beta = 2 * rotation * math.cos(math.radians(45)) / radius
wind = groundless["envelope-wind"]["value"]
spacing = math.pi * math.sqrt(2 * wind / beta)
assert 20 <= wind <= 150
for name, expected in [("rotation", rotation), ("radius", radius), ("beta", beta), ("jet-spacing", spacing)]:
    assert math.isclose(groundless["envelope-" + name]["value"], expected, rel_tol=1e-5)
assert math.isclose(bands(catalog), math.pi * radius / spacing, rel_tol=1e-5)
assert bands(generated("--set", "p7.envelope-wind=80 m/s")) < bands(catalog)
assert bands(generated("--set", "p7.envelope-wind=0 m/s")) == 0
assert bands(generated("--set", "p7.envelope-latitude=90 degree")) == 0
assert at("p1")["bodies.envelope-jet-spacing"]["status"] == "inapplicable"
assert at("p2")["bodies.envelope-jet-spacing"]["status"] == "unknown"
assert bands(catalog, "p2") == 0  # one band would exceed the pole-to-pole arc

rows = list(map(json.loads, catalog.splitlines()))
row = next(r for r in rows if r.get("id") == "p7")
row["envelope-jet-spacing"]["unit"] = "km"
assert bands("\n".join(map(json.dumps, rows)).encode()) == 0
for key in list(row):
    if key.startswith("envelope-"):
        del row[key]
assert bands("\n".join(map(json.dumps, rows)).encode()) is None  # legacy wind guess
