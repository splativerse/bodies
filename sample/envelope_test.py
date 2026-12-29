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

# A pressure datum does not imply a solid surface or known local weather.
module, = [m for m in json.loads(run(system, "--schema"))["extensions"]
           if m["name"] == "bodies.atmosphere.reference"]
assert any(r["name"] == "gravity" and r["unit"] == "m/s2" for r in module["requires"])


def column(seed, name, *settings, radius=0, replay=False):
    args = [arg for prop in settings for arg in ("--set", name + "." + prop)]
    if replay:
        kept = run(system, str(seed), "--keep", *args)
        raw = run(system, "-", "--with", "climate", source=kept)
    else:
        raw = run(system, str(seed), "--with", "climate", *args)
    data = run(sample, name, "0", "0", "0", "0", str(radius), name, source=raw)
    target = json.loads(data)["targets"][0]
    units = {"pressure": "Pa", "radius": "m", "gravity": "m/s2", "mass": "kg/m2",
             "temperature": "K", "water-fraction": "", "water-pressure": "Pa",
             "ice-equilibrium": "Pa", "ice-ratio": ""}
    result = {key: target["bodies.column-" + key] for key in units}
    for key, obs in result.items():
        assert obs["unit"] == units[key] and obs["uncertainty"] is None
        assert (obs["value"] is not None) == (obs["status"] == "available")
    return body(raw, name), result


def absent(seed, name, status, *settings, **options):
    _, fields = column(seed, name, *settings, **options)
    assert all(v["status"] == status and v["none"] for v in fields.values()), fields


pressure, level = "level-pressure=100000 Pa", "level-radius=64000000 m"
for partial in ([], [pressure], [level]):
    absent(278, "p7", "unknown", *partial)
for name in ("p1", "p3"):
    absent(334, name, "unknown")
absent(278, "p7", "unsupported", pressure, level, radius=8)
host, deep = column(278, "p7", pressure, level)
assert host["ground"]["value"] == "no" and host["pressure"].get("value") is None
assert host["envelope-jet-spacing"] == groundless["envelope-jet-spacing"]
assert deep["pressure"]["origin"] == deep["radius"]["origin"] == "stated"
assert deep["pressure"]["value"] == 100000 and deep["radius"]["value"] == 64000000
g = host["gravity"]["value"] * (host["radius"]["value"] * 6371000 / 64000000)**2
assert math.isclose(deep["gravity"]["value"], g, rel_tol=1e-5)
assert math.isclose(deep["mass"]["value"], 100000/g, rel_tol=1e-5)
_, half = column(278, "p7", "level-pressure=50000 Pa", level)
assert half["mass"]["value"] * 2 == deep["mass"]["value"]
_, below = column(278, "p7", pressure, "level-radius=60000000 m")
assert below["pressure"]["value"] == 100000
assert below["gravity"]["status"] == below["mass"]["status"] == "unsupported"

land, gas = column(5158, "p3")
assert land["pressure"]["value"] != land["climate-pressure"]["value"]
assert math.isclose(gas["pressure"]["value"], 1e5*land["pressure"]["value"], rel_tol=1e-5)
assert math.isclose(gas["mass"]["value"], gas["pressure"]["value"]/land["gravity"]["value"], rel_tol=1e-5)
absent(5158, "p3", "unknown", pressure)
absent(5158, "p3", "unknown", pressure, "level-radius=1 m")
for name in ("p3", "p9"):
    absent(10, name, "inapplicable")
    absent(10, name, "unknown", pressure, level)

# Independent inclusive intervals. The stated gas need not resemble the
# world's balance temperature or the initial dry mixture.
temperature = ("level-temperature-min=240 K", "level-temperature-max=250 K")
water = ("level-water-fraction-min=0", "level-water-fraction-max=0.002")
scenario = (pressure, level, *temperature, *water)
assert all(deep[key]["status"] == gas[key]["status"] == "unknown"
           for key in ("temperature", "water-fraction", "water-pressure"))
absent(334, "p3", "unknown", *temperature, *water)
absent(278, "p7", "unknown", pressure, *temperature, *water)
absent(278, "p7", "unsupported", *scenario, radius=8)
absent(10, "p3", "inapplicable", *temperature, *water)
_, bounded = column(278, "p7", *scenario)
assert bounded["temperature"]["value"] == [240, 250]
assert bounded["water-fraction"]["value"] == [0, 0.002]
assert bounded["temperature"]["origin"] == bounded["water-fraction"]["origin"] == "stated"
assert bounded["water-pressure"]["origin"] == "follows"
assert bounded["water-pressure"]["value"] == [0, 200]
assert column(278, "p7", *scenario, replay=True)[1] == bounded
_, lower_pressure = column(278, "p7", "level-pressure=50000 Pa", level, *water)
assert lower_pressure["temperature"]["status"] == "unknown"
assert lower_pressure["water-pressure"]["value"] == [0, 100]

_, dry = column(5158, "p3", temperature[0], "level-temperature-max=240 K",
                water[0], "level-water-fraction-max=0")
assert dry["temperature"]["value"] == [240, 240]
assert dry["water-fraction"]["value"] == dry["water-pressure"]["value"] == [0, 0]
_, span = column(5158, "p3", water[0], "level-water-fraction-max=1")
assert span["water-pressure"]["value"] == [0, gas["pressure"]["value"]]

for incomplete in [(temperature[0],), ("level-temperature-min=260 K", temperature[1])]:
    _, result = column(278, "p7", pressure, level, *incomplete, *water)
    assert result["temperature"]["status"] == "unknown"
    assert result["water-pressure"]["value"] == [0, 200]
for incomplete in [(water[1],), ("level-water-fraction-min=0.01", water[1])]:
    _, result = column(278, "p7", pressure, level, *temperature, *incomplete)
    assert result["water-fraction"]["status"] == result["water-pressure"]["status"] == "unknown"
    assert result["temperature"]["value"] == [240, 250]
for invalid in ("level-pressure=0 Pa", "level-radius=-1 m", "level-radius=3 Pa",
                "level-temperature-min=0 K", "level-temperature-max=245 Pa",
                "level-water-fraction-min=-0.1", "level-water-fraction-max=1.01"):
    rejected = subprocess.run([system, "278", "--set", "p7."+invalid], capture_output=True, timeout=10)
    assert rejected.returncode, invalid


# IAPWS R14-08(2011), Table 3 gives 8.94735e-6 MPa at 230 K.
def cold(lo, hi, *fraction):
    return column(278, "p7", pressure, level, f"level-temperature-min={lo} K",
                  f"level-temperature-max={hi} K", *fraction)[1]


reference = cold(230, 230)
for p in reference["ice-equilibrium"]["value"]:
    assert math.isclose(p, 8.94735, rel_tol=1.e-6)
assert reference["ice-ratio"]["status"] == "unknown"
ends = cold(50, 273.16, *water)
lo, hi = ends["ice-equilibrium"]["value"]
assert 0 < lo < 1.e-39 and math.isclose(hi, 611.657)
for a, b in ((49, 250), (240, 274)):
    outside = cold(a, b, *water)
    assert outside["ice-equilibrium"]["status"] == outside["ice-ratio"]["status"] == "unsupported"
    assert outside["water-pressure"]["value"] == [0, 200]
assert dry["ice-ratio"]["value"] == [0, 0]
assert bounded["ice-ratio"]["value"][0] == 0 < 1 < bounded["ice-ratio"]["value"][1]
wet = cold(240, 250, "level-water-fraction-min=0.001", "level-water-fraction-max=0.002")
low, high = wet["ice-ratio"]["value"]
assert 1 < low < high
assert math.isclose(low, 100/76.01267, rel_tol=1.e-6)
assert math.isclose(high, 200/27.26684, rel_tol=1.e-6)
