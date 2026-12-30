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


def column(seed, name, *settings, radius=0, replay=False, seconds=0):
    args = [arg for prop in settings for arg in ("--set", name + "." + prop)]
    if replay:
        kept = run(system, str(seed), "--keep", *args)
        raw = run(system, "-", "--with", "climate", source=kept)
    else:
        raw = run(system, str(seed), "--with", "climate", *args)
    data = run(sample, name, "0", "0", "0", str(seconds), str(radius), name, source=raw)
    target = json.loads(data)["targets"][0]
    units = {"pressure": "Pa", "radius": "m", "gravity": "m/s2", "mass": "kg/m2",
             "molar-mass": "g/mol", "dry-exponent": "", "temperature": "K",
             "water-fraction": "", "water-pressure": "Pa",
             "ice-equilibrium": "Pa", "ice-ratio": "", "ice-lift": "", "ice-stock": "kg/m2", "ice-supply": "kg/m2",
             "ice-optics": "", "ice-sheet": ""}
    result = {key: target["bodies.column-" + key] for key in units}
    for key, obs in result.items():
        assert obs["unit"] == units[key] and obs["uncertainty"] is None
        assert (obs["value"] is not None) == (obs["status"] == "available")
        if obs["status"] != "available":
            assert obs["none"]
    for key, payload in (("ice-lift", "levels"), ("ice-stock", "cases")):
        assert (payload in result[key]) == (result[key]["status"] == "available")
    sheet = result["ice-sheet"]
    if sheet["value"] is not None:
        assert 0 <= sheet["value"] <= 100
    if "thicknessRatio" in sheet:
        assert sheet["value"] > 0 and 0 < sheet["thicknessRatio"] < 2*(sheet["radiusRatio"] - 1)
        tile = sheet["detail"]
        assert 2 <= tile["repeats"] <= 16384 and tile["repeats"] % 2 == 0
        assert 0 <= sheet["probe"]["resolvedDepth"] <= 2*sheet["probe"]["opticalDepth"]
    else:
        assert "profile" not in sheet and "detail" not in sheet and "resolvedDepth" not in sheet.get("probe", {})
    for key in ("width", "height", "radiusRatio", "phaseRad", "driftRadPerSec", "probe", "rgbaSha256"):
        assert (key in sheet) == bool(sheet["value"])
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
                "level-molar-mass=0 g/mol", "level-molar-mass=2.3 Pa",
                "level-dry-exponent=0", "level-dry-exponent=1", "level-dry-exponent=0.28 Pa",
                "level-ice-retained=1.01", "level-ice-retained=-0.1",
                "level-ice-particles=-1 1/m2", "level-ice-particles=3 kg/m2",
                "level-east-wind=10 m", "level-upper-east-wind=10 m",
                "level-ice-extinction=1 kg/m2", "level-ice-extinction=-1 m2/kg",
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


# Only the carrier provider reads the dry gas properties from the graph.
schema = json.loads(run(sample, "--schema"))
source, = [m for m in schema["extensions"] if m["name"] == "bodies.atmosphere.carrier"]
for kind in ("planet", "moon"):
    assert {(r["name"], r["unit"]) for r in source["requires"] if r["kind"] == kind} == {
        ("level-molar-mass","g/mol"), ("gas-column","molecule/m2"), ("air-weight","g/mol"),
        ("level-pressure","Pa"), ("level-radius","m"), ("level-dry-exponent",""),
        ("nitrogen",""), ("carbon-dioxide",""), ("methane","")}
for key, unit in (("molar-mass", "g/mol"), ("dry-exponent", "")):
    provider, = [p for p in schema["providers"] if p["name"] == "bodies.column-" + key]
    assert provider["unit"] == unit and set(provider["kinds"]) == {"planet", "moon"}
    assert not provider["footprints"] and not provider["acceptsResolution"]
optics = {"level-ice-retained": "", "level-ice-particles": "1/m2", "level-ice-extinction": "m2/kg"}
mask = {"level-east-wind": "m/s", "level-upper-east-wind": "m/s", "level-wind-source": "",
        "radius": "earth", "day": "hour"}
for key, unit, needs in (("lift", "", {}), ("stock", "kg/m2", {}),
                         ("optics", "", optics), ("sheet", "", mask)):
    module, = [m for m in schema["extensions"] if m["name"] == "bodies.atmosphere.ice-" + key]
    provider, = [p for p in schema["providers"] if p["name"] == "bodies.column-ice-" + key]
    assert provider["unit"] == unit and set(provider["kinds"]) == {"planet", "moon"}
    assert not provider["footprints"] and not provider["acceptsResolution"]
    required = {(r["kind"], r["name"], r["unit"]) for r in module["requires"] if r["type"] == "property"}
    if not needs:
        assert not required
    for kind in ("planet", "moon"):
        assert all((kind, name, u) in required for name, u in needs.items())


def ice_pa(t):
    theta = t / 273.16
    terms = ((-21.2144006, 0.00333333333), (27.3203819, 1.20666667), (-6.10598130, 1.70333333))
    return 611.657 * math.exp(math.fsum(a * theta**(b - 1) for a, b in terms))


def check_lift(fields, molar, exponent, expected):
    lift = fields["ice-lift"]
    assert lift["revision"] == "2" and fields["dry-exponent"]["value"] == exponent
    assert lift["value"] == expected and lift["origin"] == "follows", lift
    levels = lift["levels"]
    assert len(levels) == 9
    p0 = fields["pressure"]["value"]
    g = fields["gravity"]["value"]
    x = fields["water-fraction"]["value"]
    assert levels[0]["iceRatio"] == fields["ice-ratio"]["value"]
    for i, row in enumerate(levels):
        p = p0 * 2**(-i / 8)
        assert math.isclose(row["pressurePa"], p, rel_tol=1e-12)
        for key in ("temperatureK", "riseM", "iceRatio"):
            assert len(row[key]) == 2
        for j, t0 in enumerate(fields["temperature"]["value"]):
            t = t0 * (p / p0)**exponent
            # Integrate hydrostatic balance. expm1 preserves the small-k limit.
            change = -math.expm1(exponent * math.log(p / p0))
            rise = 8.31446261815324 * t0 * change / (molar / 1000 * g * exponent)
            ratio = p * x[1-j] / ice_pa(t)
            for key, index, value in (("temperatureK", j, t), ("riseM", j, rise), ("iceRatio", 1-j, ratio)):
                assert math.isclose(row[key][index], value, rel_tol=1e-10), (key, row, value)
    return levels


def giant(*settings, **options):
    return column(5775, "p5", pressure, "level-radius=65650000 m", *settings, **options)[1]


def trace(lo, hi):
    return (f"level-water-fraction-min={lo}", f"level-water-fraction-max={hi}")


molar = "level-molar-mass=2.3 g/mol"
exponent = "level-dry-exponent=0.285"
parcel = (*temperature, *trace(0.0001, 0.0002), molar, exponent)
for i in range(len(parcel)):
    incomplete = giant(*parcel[:i], *parcel[i+1:])
    assert all(incomplete[key]["status"] == "unknown" for key in ("ice-lift", "ice-stock", "ice-sheet"))
absent(5775, "p5", "unknown", *parcel)
_, interior = column(5775, "p5", pressure, "level-radius=65000000 m", *parcel)
assert interior["ice-lift"]["status"] == "unsupported"
lifted = giant(*parcel)
levels = check_lift(lifted, 2.3, 0.285, "above")
assert levels[0]["iceRatio"][1] < 1 < levels[-1]["iceRatio"][0]
assert giant(*parcel, replay=True) == lifted
for bounds, expected in [((0, 0), "dry"), ((0, 0.01), "possible"), ((1e-7, 2e-7), "below")]:
    check_lift(giant(*temperature, *trace(*bounds), molar, exponent), 2.3, 0.285, expected)
flat = giant(*parcel[:-1], "level-dry-exponent=1e-14")
check_lift(flat, 2.3, 1e-14, "below")

# Reject the whole profile if any level leaves the modeled regime.
for settings in [(*temperature, *trace(0, 0.0101), molar, exponent),
                 ("level-temperature-min=55 K", *parcel[1:]),
                 (*parcel[:-2], "level-molar-mass=0.01 g/mol", exponent)]:
    unsupported = giant(*settings)
    assert unsupported["ice-ratio"]["status"] == "available"
    assert all(unsupported[key]["status"] == "unsupported" for key in ("ice-lift", "ice-stock", "ice-sheet"))

rock = (*temperature, *trace(0.001, 0.002))
# Reconstruct the molar heat capacity from the exported composition.
# Normalise the three rounded mole fractions before averaging.
initial, derived = column(276, "p1", *rock)
mass = derived["molar-mass"]
assert mass["value"] == initial["air-weight"]["value"] and mass["origin"] == "follows"
assert "Initial dry mixture" in mass["validity"]
dry_k = derived["dry-exponent"]
assert dry_k["origin"] == "follows" and dry_k["revision"] == "1"
assert "Initial dry mixture" in dry_k["validity"] and "250 K" in dry_k["validity"]
fractions = [initial[name]["value"] for name in ("nitrogen", "carbon-dioxide", "methane")]
cp = sum(x * c for x, c in zip(fractions, (0.02801 * 1040, 0.04401 * 790, 34.6))) / sum(fractions)
assert math.isclose(dry_k["value"], 8.31446261815324 / cp, rel_tol=1e-12)
assert derived == column(276, "p1", *rock, replay=True)[1]
check_lift(derived, mass["value"], dry_k["value"], "above")

# An explicit gas can have the same mass and a different heat capacity.
same_mass = f"level-molar-mass={mass['value']} g/mol"
_, incomplete = column(276, "p1", *rock, same_mass)
assert incomplete["molar-mass"]["origin"] == "stated"
assert all(incomplete[key]["status"] == "unknown" for key in ("dry-exponent", "ice-lift", "ice-stock"))
_, equal = column(276, "p1", *rock, same_mass, f"level-dry-exponent={dry_k['value']}")
assert equal["molar-mass"]["origin"] == equal["dry-exponent"]["origin"] == "stated"
assert derived["ice-lift"] == equal["ice-lift"] and derived["ice-stock"] == equal["ice-stock"]
_, stated = column(276, "p1", *rock, exponent)
assert stated["molar-mass"] == mass and stated["dry-exponent"]["origin"] == "stated"
check_lift(stated, mass["value"], 0.285, "above")
assert stated["ice-stock"]["value"] != derived["ice-stock"]["value"]
for override in [(pressure, level), ("gas-column=1 molecule/m2",), ("air-weight=8 g/mol",), ("nitrogen=1",)]:
    _, missing = column(276, "p1", *rock, *override)
    for key in ("molar-mass", "dry-exponent", "ice-lift", "ice-stock"):
        assert missing[key]["status"] == "unknown", (override, key, missing[key])
assert deep["molar-mass"]["status"] == deep["dry-exponent"]["status"] == "unknown"
assert lifted["molar-mass"]["origin"] == lifted["dry-exponent"]["origin"] == "stated"
without_mass = giant(*temperature, *water, exponent)
assert without_mass["dry-exponent"] == lifted["dry-exponent"]
assert without_mass["ice-lift"]["status"] == without_mass["ice-stock"]["status"] == "unknown"
host, retained = column(276, "p1", *rock, exponent, "level-molar-mass=28 g/mol")
assert math.isclose(retained["pressure"]["value"], host["pressure"]["value"] * 1e5)
check_lift(retained, 28, 0.285, "above")


def check_stock(fields, molar, k):
    # Half the hydrostatic load lies between the reference and half pressure.
    # Convert the initial mole fraction to a mass fraction of the whole mixture.
    stock = fields["ice-stock"]
    cases = stock["cases"]
    assert stock["revision"] == "3" and stock["origin"] == "follows" and len(cases) == 2
    assert stock["value"] == [c["iceKgM2"] for c in cases] == sorted(stock["value"])
    starts = zip(reversed(fields["temperature"]["value"]), fields["water-fraction"]["value"])
    assert sorted((c["startK"], c["startMoleFraction"]) for c in cases) == sorted(starts)
    top_pa = fields["pressure"]["value"] / 2
    load = top_pa / fields["gravity"]["value"]
    for c in cases:
        x = c["startMoleFraction"]
        fraction = 18.01528*x / (18.01528*x + molar*(1-x))
        ice, vapour = c["iceKgM2"], c["vapourKgM2"]
        assert ice >= 0 and vapour >= 0
        assert math.isclose(c["waterKgM2"], load * fraction, rel_tol=1e-12)
        assert math.isclose(ice + vapour, c["waterKgM2"], rel_tol=1e-12)
        levels = c["levels"]
        pressure = [level["pressurePa"] for level in fields["ice-lift"]["levels"]]
        assert [level["pressurePa"] for level in levels] == pressure
        assert levels[0]["riseM"] == 0 and levels[-1]["temperatureK"] == c["topK"]
        for i, level in enumerate(levels):
            assert not i or level["riseM"] > levels[i-1]["riseM"]
            assert 50 <= level["temperatureK"] <= 273.16
            assert 0 <= level["iceMassFraction"] <= fraction * (1 + 1e-12)
            dp = (pressure[max(0,i-1)] - pressure[min(i+1,len(levels)-1)])/2
            weight = dp/fields["gravity"]["value"] * level["iceMassFraction"]
            assert math.isclose(level["iceKgM2"], weight, rel_tol=1e-12)
        assert math.isclose(sum(level["iceKgM2"] for level in levels), ice, rel_tol=1e-12)
        moment = sum(level["iceKgM2"] * level["riseM"] for level in levels)
        assert math.isclose(moment, ice * c["centroidM"], rel_tol=1e-12)
        warming = c["topK"] - c["startK"] * 0.5**k
        if ice == 0:
            assert c["centroidM"] == 0 and abs(warming) < 1e-10
            continue
        assert 0 < c["centroidM"] < fields["ice-lift"]["levels"][-1]["riseM"][1]
        # For these cooling trials, deposition proceeds in one direction.
        # Bound the warming by releasing all latent heat at the bottom
        # (maximum expansion cooling) or at the top (no further cooling).
        saturation = ice_pa(c["topK"]) / top_pa
        deposited = x/(1-x) - saturation/(1-saturation)  # mol per mol dry gas
        heat = deposited * 0.01801528 * 2.834e6 * k / 8.31446261815324
        assert warming > 0 and heat * 0.5**k - 1e-10 <= warming <= heat + 1e-10, (warming, heat)
    return cases


full = check_stock(lifted, 2.3, 0.285)
check_stock(retained, 28, 0.285)
check_stock(stated, mass["value"], 0.285)
check_stock(derived, mass["value"], dry_k["value"])
assert min(derived["ice-stock"]["value"]) > 0
assert stated["ice-lift"]["levels"][-1]["riseM"] != retained["ice-lift"]["levels"][-1]["riseM"]
assert stated["ice-stock"]["value"] != retained["ice-stock"]["value"]
giant_host, reduced = column(5775, "p5", "level-pressure=50000 Pa", "level-radius=65650000 m", *parcel)
for a, b in zip(full, check_stock(reduced, 2.3, 0.285), strict=True):
    assert a["startMoleFraction"] == b["startMoleFraction"]
    assert math.isclose(a["waterKgM2"], 2*b["waterKgM2"], rel_tol=1e-12)
    # At lower pressure the parcel retains a larger vapour share and
    # deposits ice farther up. Heat released earlier has longer to cool.
    assert a["iceKgM2"] > 2*b["iceKgM2"] > 0 and a["centroidM"] < b["centroidM"]

east, west, still = (f"level-east-wind={speed} m/s" for speed in (150, -150, 0))
extinction = "level-ice-extinction=20 m2/kg"
for bounds in [(0, 0), (1e-7, 2e-7)]:
    clear = giant(*temperature, *trace(*bounds), molar, exponent)
    cases = check_stock(clear, 2.3, 0.285)
    assert all((c["vapourKgM2"] > 0) == (bounds[0] > 0) for c in cases)
    assert clear["ice-stock"]["value"] == [0, 0] and clear["ice-sheet"]["value"] == 0
uncertain = giant(*temperature, *trace(0, 0.0002), molar, exponent, east, extinction)
assert uncertain["ice-stock"]["value"] == [0, full[1]["iceKgM2"]]
assert uncertain["ice-sheet"]["status"] == "unknown"
for partial in ([], [east], [extinction], [extinction, "level-upper-east-wind=0 m/s"]):
    assert giant(*parcel, *partial)["ice-sheet"]["status"] == "unknown"
assert giant(*parcel, "level-ice-extinction=0 m2/kg")["ice-sheet"]["value"] == 0
assert giant(*parcel, east, "level-ice-extinction=10000 m2/kg")["ice-sheet"]["status"] == "unsupported"


# The optical provider does not require a wind or a map. Doubling depth
# by subdividing the same mass leaves the drift and mask unchanged.
half, none = "level-ice-retained=0.5", "level-ice-retained=0"
few, many = "level-ice-particles=1000000 1/m2", "level-ice-particles=8000000 1/m2"
zero = "level-ice-particles=0 1/m2"
dry = giant(*temperature, *trace(0, 0), molar, exponent, half, few)
assert dry["ice-supply"]["value"] == 0 and dry["ice-optics"]["status"] == "unsupported"
for given in ([half], [few]):
    assert giant(*parcel, *given)["ice-optics"]["status"] == "unknown"
for given in ([none], [none, zero]):
    empty = giant(*parcel, *given)
    assert empty["ice-optics"]["value"] == empty["ice-sheet"]["value"] == 0
    assert "optics" not in empty["ice-optics"]
for given in ([half, zero], [none, few], [half, extinction], [few, extinction],
              [half, "level-ice-particles=1e18 1/m2"]):
    invalid = giant(*parcel, east, *given)
    assert invalid["ice-optics"]["status"] == invalid["ice-sheet"]["status"] == "unsupported"
calibrated = giant(*parcel, extinction)["ice-optics"]
assert calibrated["optics"]["method"] == "stated"
assert "radiusM" not in calibrated["optics"] and calibrated["optics"]["lostKgM2"] == 0
no_wind = giant(*parcel, half, few)
assert no_wind["ice-optics"]["value"] > 0 and no_wind["ice-sheet"]["status"] == "unknown"
coarse, fine = (giant(*parcel, east, half, count) for count in (few, many))
for trial, count in [(coarse, 1e6), (fine, 8e6)]:
    mass = trial["ice-supply"]["value"]
    field = trial["ice-optics"]
    ice = field["optics"]
    assert ice["method"] == "spheres" and ice["particlesPerM2"] == count
    assert ice["retainedKgM2"] == ice["lostKgM2"] == mass/2
    r = ice["radiusM"]
    assert math.isclose(4*math.pi/3 * r**3 * 916.7 * count, mass/2)
    assert math.isclose(field["value"], 2*math.pi * r**2 * count)
    assert math.isclose(field["value"], mass/2 * ice["extinctionM2Kg"])
assert math.isclose(fine["ice-sheet"]["value"], 2*coarse["ice-sheet"]["value"])
assert coarse["ice-sheet"]["rgbaSha256"] == fine["ice-sheet"]["rgbaSha256"]


def sheet_at(seconds, wind=east, coefficient=extinction):
    fields = giant(*parcel, wind, coefficient, seconds=seconds)
    assert fields["ice-stock"] == lifted["ice-stock"]
    return fields["ice-sheet"]


first = sheet_at(0)
advanced = sheet_at(86400)
assert sheet_at(0) == first
assert first["phaseRad"] == 0 and first["probe"] != advanced["probe"]
assert (first["width"], first["height"]) == (512, 256)
assert re.fullmatch("[0-9a-f]{64}", first["rgbaSha256"])
assert first["value"] > 20 * full[0]["iceKgM2"]  # peak exceeds area mean
assert sheet_at(0, east, "level-ice-extinction=10 m2/kg")["value"] == first["value"]/2
assert sheet_at(86400, still) == sheet_at(0, still)
backward = sheet_at(86400, west)
assert backward["probe"] == sheet_at(-86400)["probe"]
r = lifted["radius"]["value"] + full[0]["centroidM"]
assert math.isclose(first["radiusRatio"], r / (giant_host["radius"]["value"] * 6371000), rel_tol=1e-10)
for seconds, speed, sheet in [(86400, 150, advanced), (86400, -150, backward),
                              (2000000, 150, sheet_at(2000000))]:
    assert sheet["rgbaSha256"] == first["rgbaSha256"] and sheet["value"] == first["value"]
    assert math.isclose(sheet["driftRadPerSec"], speed/r, rel_tol=1e-12)
    assert math.isclose(sheet["phaseRad"], math.remainder(seconds * speed/r, math.tau), rel_tol=1e-12)
    probe = sheet["probe"]
    assert probe["latitudeDeg"] == probe["longitudeDeg"] == 0
    assert 0 <= probe["opticalDepth"] <= sheet["value"]


# Contract the sampled interval without changing either mask or column depth.
schema = json.loads(run(sample, "--schema"))
extension, = [e for e in schema["extensions"] if e["name"] == "bodies.atmosphere.ice-sheet"]
assert {(r["kind"], r["name"], r["unit"]) for r in extension["requires"]} >= {
    (kind, "level-ice-taper", "") for kind in ("planet", "moon")}
for invalid in ("-0.001", "0.751", "nan", "inf"):
    rejected = subprocess.run([system, "5775", "--set", "p5.level-ice-taper=" + invalid], capture_output=True)
    assert rejected.returncode and b"level-ice-taper" in rejected.stderr


def tapered(seconds, strength, *extra, **options):
    return giant(*parcel, east, extinction, f"level-ice-taper={strength}", *extra,
                 seconds=seconds, **options)["ice-sheet"]


for conflict in ("level-upper-east-wind=0 m/s", "level-ice-slip=0", "level-ice-deformation=0"):
    refused = tapered(0, 0, conflict)
    assert refused["status"] == "unsupported" and "level-ice-taper" in refused["none"]
for seconds, original in ((0, first), (86400, advanced), (-86400, backward)):
    assert "taper" not in original
    assert not {"insetFraction", "baseRadiusRatio", "topRadiusRatio"}.intersection(original["probe"])
    for strength in (0, .75):
        sheet = tapered(seconds, strength)
        assert sheet["taper"] == strength
        for key in ("value", "profile", "detail", "rgbaSha256", "radiusRatio", "thicknessRatio", "phaseRad"):
            assert sheet[key] == original[key]
        probe = sheet["probe"]
        assert original["probe"].items() <= probe.items()
        # At the equator the pole fade is one, so depth gives the raw tile value.
        inset = strength*(1-probe["resolvedDepth"]/(2*probe["opticalDepth"]))
        assert math.isclose(probe["insetFraction"], inset)
        profile = sheet["profile"]
        centroid = sum((i+.5)*f/4 for i, f in enumerate(profile["fractions"]))
        width = profile["thicknessRatio"]
        base = profile["radiusRatio"] - width/2
        local_width = probe["topRadiusRatio"]-probe["baseRadiusRatio"]
        assert math.isclose(local_width/width, 1-inset, abs_tol=1e-10)
        assert math.isclose((probe["baseRadiusRatio"]-base)/width, centroid*inset, abs_tol=1e-10)
assert tapered(0, .75, replay=True) == tapered(0, .75)
clear = giant(*parcel, east, "level-ice-extinction=0 m2/kg", "level-ice-taper=0.5")["ice-sheet"]
assert clear["value"] == 0 and "probe" not in clear


# The two winds share a radius and the same map. A rigid field sampled
# at a different time independently predicts the upper contribution.
def sheared(seconds, speed, **options):
    return giant(*parcel, east, extinction, f"level-upper-east-wind={speed} m/s",
                 seconds=seconds, **options)["ice-sheet"]


assert "upperPhaseRad" not in advanced and "upperDriftRadPerSec" not in advanced
assert "upperResolvedDepth" not in advanced["probe"] and "lowerOpticalDepth" not in advanced["probe"]
assert sheared(0, 1e9)["status"] == "unsupported"
upper_only = giant(*parcel, still, extinction, "level-upper-east-wind=150 m/s", seconds=86400)["ice-sheet"]
assert upper_only["phaseRad"] == 0 and upper_only["upperPhaseRad"] == advanced["phaseRad"]
assert upper_only["probe"]["lowerResolvedDepth"] == sheet_at(0, still)["probe"]["resolvedDepth"]
for speed, upper in [(0, first), (-150, backward), (150, advanced)]:
    drifted = sheared(86400, speed)
    assert drifted["upperDriftRadPerSec"] == speed/r
    assert drifted["upperPhaseRad"] == upper["phaseRad"]
    for key in ("rgbaSha256", "detail", "value", "profile", "phaseRad", "driftRadPerSec"):
        assert drifted[key] == advanced[key]
    probe = drifted["probe"]
    fractions = drifted["profile"]["fractions"]
    for key, suffix in (("opticalDepth", "OpticalDepth"), ("resolvedDepth", "ResolvedDepth")):
        lo, hi = advanced["probe"][key], upper["probe"][key]
        assert probe["lower"+suffix] == lo and probe["upper"+suffix] == hi
        assert math.isclose(probe[key], sum(fractions[:2])*lo + sum(fractions[2:])*hi, rel_tol=1e-12)
    assert (probe["opticalDepth"] == advanced["probe"]["opticalDepth"]) == (speed == 150)
assert sheared(-86400, -150)["upperPhaseRad"] == advanced["phaseRad"]
assert sheared(86400, -150, replay=True) == sheared(86400, -150)
assert sheared(0, -150)["probe"]["resolvedDepth"] == first["probe"]["resolvedDepth"]


# An explicit zero still selects the common envelope. Omit the input
# to keep independent lower and upper fields.
def moving(seconds, deformation=1, wind=east, upper=-75, **options):
    return giant(*parcel, wind, extinction, f"level-upper-east-wind={upper} m/s",
                 f"level-ice-deformation={deformation}", seconds=seconds, **options)["ice-sheet"]


assert "flow" not in sheared(0, 0)
missing = giant(*parcel, east, extinction, "level-ice-deformation=0")["ice-sheet"]
assert missing["status"] == "unknown" and "level-upper-east-wind" in missing["none"]
assert moving(0, wind=still, upper=0) == moving(86400, wind=still, upper=0)
zero = moving(0)
assert zero["flow"] == dict(phaseRad=0, sineRad=0, cosineRad=0)
assert zero["probe"]["lowerOpticalDepth"] == zero["probe"]["upperOpticalDepth"] == first["probe"]["opticalDepth"]
rigid_flow = moving(86400, 0)["flow"]
assert rigid_flow["sineRad"] == rigid_flow["cosineRad"] == 0
assert rigid_flow["phaseRad"] != 0
for seconds in (86400, -86400, 2000000):
    sheet = moving(seconds, .75)
    assert sheet["rgbaSha256"] == first["rgbaSha256"] and sheet["detail"] == first["detail"]
    lower, upper = sheet["driftRadPerSec"], sheet["upperDriftRadPerSec"]
    delta = lower-upper
    flow = sheet["flow"]
    assert math.isclose(flow["phaseRad"], math.remainder(seconds*((lower+upper)/2), math.tau))
    assert math.isclose(flow["sineRad"], .75*.028*math.sin(math.remainder(seconds*(11*delta), math.tau)))
    assert math.isclose(flow["cosineRad"], .75*.009*math.sin(math.remainder(seconds*(19*delta), math.tau)))
    probe = sheet["probe"]
    assert probe["lowerOpticalDepth"] == probe["upperOpticalDepth"] == probe["opticalDepth"]
assert moving(86400, replay=True) == moving(86400)


# An opt-in ascent conserves axial angular momentum at full slip.
# Evaluate the two half-heights independently of the drift calculation.
def ascent(slip, seconds=86400, wind=east, *settings, **options):
    return giant(*parcel, wind, extinction, f"level-ice-slip={slip}", *settings,
                 seconds=seconds, **options)["ice-sheet"]


assert "momentum" not in advanced and "momentum" not in sheared(0, 0)
assert giant(*parcel, extinction, "level-ice-slip=1")["ice-sheet"]["status"] == "unknown"
assert ascent(0, 0, east, "level-upper-east-wind=0 m/s")["status"] == "unsupported"
rigid, partial, free = (ascent(slip) for slip in (0, .25, 1))
assert "flow" in ascent(1, 86400, east, "level-ice-deformation=1")
assert rigid["upperDriftRadPerSec"] == rigid["driftRadPerSec"]
assert rigid["upperPhaseRad"] == rigid["phaseRad"]
assert free == ascent(1, replay=True)
assert ascent(1, -86400)["upperPhaseRad"] == -free["upperPhaseRad"]
spin = math.tau / (3600*giant_host["day"]["value"])
profile = advanced["profile"]
bulk = giant_host["radius"]["value"]*6371000
lo, hi = (bulk*(profile["radiusRatio"] + sign*profile["thicknessRatio"]/4) for sign in (-1, 1))
for slip, sheet in ((0, rigid), (.25, partial), (1, free)):
    for key in ("rgbaSha256", "detail", "value", "profile", "phaseRad", "driftRadPerSec"):
        assert sheet[key] == advanced[key]
    evidence = sheet["momentum"]
    assert evidence["slip"] == slip and evidence["profiles"] == 1
    for key, expected in (("spinRadPerSec", spin), ("lowerRadiusM", lo), ("upperRadiusM", hi)):
        assert math.isclose(evidence[key], expected, rel_tol=1e-12)
    lower, upper = sheet["driftRadPerSec"], sheet["upperDriftRadPerSec"]
    carried = (spin+lower)*lo**2
    coupled = (spin+lower)*hi**2
    assert math.isclose((spin+upper)*hi**2, slip*carried + (1-slip)*coupled, rel_tol=1e-12)
    assert math.isclose(sheet["upperPhaseRad"], math.remainder(86400*upper, math.tau), abs_tol=1e-12)
assert free["upperDriftRadPerSec"] < partial["upperDriftRadPerSec"] < rigid["upperDriftRadPerSec"]

# A co-rotating lower parcel still falls behind the body as it ascends.
# Doubling spin doubles this lag at the same height.
slow, fast = (ascent(1, 86400, still, f"day={hours} hour") for hours in (24, 12))
assert slow["profile"] == fast["profile"] and slow["phaseRad"] == fast["phaseRad"] == 0
assert slow["upperDriftRadPerSec"] < 0
assert math.isclose(fast["upperDriftRadPerSec"], 2*slow["upperDriftRadPerSec"], rel_tol=1e-12)

# Estimate drift from co-rotation at the pressure reference. The supplied
# parcel starts above the giant's bulk radius. Using that radius instead
# would give a different angular momentum even for the same lift.
from_ascent = "level-wind-source=ascent"
assert "ascentWind" not in advanced
for args in [(from_ascent, still), ("level-wind-source=unknown",)]:
    assert giant(*parcel, extinction, *args)["ice-sheet"]["status"] == "unsupported"
assert giant(*parcel, from_ascent, "level-ice-extinction=0 m2/kg")["ice-sheet"]["value"] == 0
estimated = sheet_at(86400, from_ascent)
evidence = estimated["ascentWind"]
assert evidence["method"] == "ascent" and evidence["profiles"] == 1
assert evidence["referenceRadiusM"] == 65650000
assert math.isclose(evidence["centroidRadiusM"], r, rel_tol=1e-12)
assert evidence["speedRadiusM"] == evidence["centroidRadiusM"]
assert evidence["driftRadiusM"] == evidence["centroidRadiusM"]
assert math.isclose(evidence["spinRadPerSec"], spin, rel_tol=1e-12)
rate = estimated["driftRadPerSec"]
assert rate < 0 and math.isclose(rate*r, evidence["speedMps"], rel_tol=1e-12)
assert math.isclose((spin+rate)*r**2, spin*65650000**2, rel_tol=1e-12)
assert estimated == giant(*parcel, from_ascent, extinction, seconds=86400, replay=True)["ice-sheet"]
assert sheet_at(-86400, from_ascent)["phaseRad"] == -estimated["phaseRad"]
restated = sheet_at(86400, f"level-east-wind={evidence['speedMps']} m/s")
assert "ascentWind" not in restated
for key in ("driftRadPerSec", "phaseRad", "rgbaSha256", "detail", "value", "profile", "probe"):
    assert estimated[key] == restated[key], key
split = giant(*parcel, from_ascent, extinction, "level-upper-east-wind=0 m/s", seconds=86400)["ice-sheet"]
assert split["driftRadPerSec"] == rate and split["upperDriftRadPerSec"] == 0

# With slip the two lifts must form a single trajectory. Test both
# endpoints directly against the starting parcel, including full slip.
for slip in (0, .25, 1):
    combined = ascent(slip, wind=from_ascent)
    wind, model = combined["ascentWind"], combined["momentum"]
    assert wind["driftRadiusM"] == model["lowerRadiusM"] < wind["centroidRadiusM"]
    lower, upper = (spin*((wind["referenceRadiusM"]/model[key])**2-1)
                    for key in ("lowerRadiusM", "upperRadiusM"))
    assert math.isclose(combined["driftRadPerSec"], lower)
    assert math.isclose(combined["upperDriftRadPerSec"], lower + slip*(upper-lower))
    replayed = ascent(slip, wind=f"level-east-wind={wind['speedMps']} m/s")
    for key in ("driftRadPerSec", "upperDriftRadPerSec", "rgbaSha256", "probe"):
        assert combined[key] == replayed[key], key


def check_slab(seed, name, carrier, molar, water, occupied, limit):
    host, fields = column(seed, name, *carrier, *temperature, *trace(water, 2*water),
                          f"level-molar-mass={molar} g/mol", "level-dry-exponent=0.28", east,
                          "level-ice-extinction=1 m2/kg")
    sheet = fields["ice-sheet"]
    lesser = fields["ice-stock"]["cases"][0]
    assert sheet["revision"] == "13" and sheet["value"] > 0
    # Independently solve for adjusted temperature at each pressure.
    # Assign each node half of each neighbouring pressure interval.
    g, k, R = fields["gravity"]["value"], .28, 8.31446261815324
    pressure = [level["pressurePa"] for level in fields["ice-lift"]["levels"]]
    t = lesser["startK"]
    total = lesser["startMoleFraction"] / (1-lesser["startMoleFraction"])
    heat = 2.834e6 * .01801528 * k / R
    ice = z = 0
    samples = []
    for i, p in enumerate(pressure):
        if i:
            cooled = t * (p/pressure[i-1])**k
            z += R * (t-cooled) / (k * g * molar/1000)
            t = cooled
        base = t - heat*ice
        lo, hi = base, base + heat*total
        for _ in range(60):
            t = (lo + hi)/2
            saturation = ice_pa(t)
            ice = max(0, total-saturation/(p-saturation)) if p > saturation else 0
            if t < base + heat*ice:
                lo = t
            else:
                hi = t
        dp = (pressure[max(0,i-1)] - pressure[min(i+1,len(pressure)-1)])/2
        level = lesser["levels"][i]
        assert math.isclose(level["temperatureK"], t, rel_tol=1e-10)
        assert math.isclose(level["riseM"], z, rel_tol=1e-10)
        fraction = ice*18.01528 / (molar + total*18.01528)
        assert math.isclose(level["iceMassFraction"], fraction, rel_tol=1e-10)
        assert math.isclose(level["iceKgM2"], dp/g * fraction, rel_tol=1e-10)
        if ice > 0:
            samples.append((z, dp/g * fraction))
    assert len(samples) == occupied
    mass = sum(weight for _, weight in samples)
    centre = sum(h*weight for h, weight in samples)/mass
    assert math.isclose(mass, lesser["iceKgM2"], rel_tol=1e-10)
    assert math.isclose(centre, lesser["centroidM"], rel_tol=1e-10)
    if occupied == 1:
        assert "thicknessRatio" not in sheet and "unresolved" in sheet["validity"]
        return
    variance = sum((h-centre)**2*weight for h, weight in samples)/mass
    widths = {"moment": math.sqrt(12*variance), "top": 2*(z-centre), "base": 2*centre}
    assert min(widths, key=widths.get) == limit
    bulk = host["radius"]["value"] * 6371000
    assert math.isclose(sheet["thicknessRatio"]*bulk, widths[limit], rel_tol=1e-10)

    # Integrate the adjusted stock up to each face, including the ramp
    # from zero ice. The original mass includes the factor 1/g.
    levels = lesser["levels"]
    bottom = levels[max(0,len(levels)-occupied-1)]["riseM"]
    reference = fields["radius"]["value"]
    profile = sheet["profile"]
    assert math.isclose(profile["radiusRatio"]*bulk, reference+(z+bottom)/2, rel_tol=1e-10)
    assert math.isclose(profile["thicknessRatio"]*bulk, z-bottom, rel_tol=1e-10)
    shares = profile["fractions"]
    assert len(shares) == 4 and min(shares) >= 0 and math.isclose(sum(shares),1,rel_tol=1e-12)
    for i in range(1,5):
        edge = bottom + i*(z-bottom)/4
        cumulative = 0
        for a,b in zip(levels,levels[1:]):
            t = min(1,max(0,(edge-a["riseM"])/(b["riseM"]-a["riseM"])))
            q, dq = a["iceMassFraction"], b["iceMassFraction"]-a["iceMassFraction"]
            cumulative += (a["pressurePa"]-b["pressurePa"])/g * (t*q+t*t*dq/2)
        assert math.isclose(mass*sum(shares[:i]), cumulative, rel_tol=1e-10)


for water, count, limit in ((.0001, 5, "top"), (.002, 9, "moment"), (.005, 9, "base")):
    check_slab(5775, "p5", (pressure, "level-radius=65650000 m"), 2.3, water, count, limit)
check_slab(276, "p1", (), 28, .001, 1, None)
check_slab(276, "p1", (), 28, .003, 3, "top")

# The lower face would coincide with the bulk radius. Keep the optical
# depth and the centre but omit a width outside the supported interval.
_, touching = column(5775, "p5", pressure, "level-radius=65646784 m", *temperature,
                     *trace(.005, .01), molar, "level-dry-exponent=0.28", east, "level-ice-extinction=1 m2/kg")
sheet = touching["ice-sheet"]
assert sheet["value"] > 0 and "thicknessRatio" not in sheet and "radius range" in sheet["validity"]

# A moment-matched slab can fit above the surface even when the actual
# pressure interval starts at the surface. Do not move the lower boundary.
_, touching = column(5775, "p5", pressure, "level-radius=65646784 m", *temperature,
                     *trace(.002, .004), molar, "level-dry-exponent=0.28", east, "level-ice-extinction=1 m2/kg")
assert "thicknessRatio" in touching["ice-sheet"] and "profile" not in touching["ice-sheet"]
for option in ("level-ice-slip=1", "level-ice-taper=0.5"):
    _, unresolved = column(5775, "p5", pressure, "level-radius=65646784 m", *temperature,
                           *trace(.002, .004), molar, "level-dry-exponent=0.28", east,
                           "level-ice-extinction=1 m2/kg", option)
    assert unresolved["ice-sheet"]["status"] == "unsupported" and "profile" in unresolved["ice-sheet"]["none"]
