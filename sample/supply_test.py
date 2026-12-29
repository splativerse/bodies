"""Compare the ice supply with both physical sources before assigning optics."""
import argparse
import json
import math
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("system")
parser.add_argument("sample")
args = parser.parse_args()
key = "bodies.column-ice-supply"
schema = json.loads(subprocess.check_output([args.sample, "--schema"]))
extension, = [e for e in schema["extensions"] if e["name"] == "bodies.atmosphere.ice-supply"]
assert {(r["kind"], r["name"], r["unit"]) for r in extension["requires"]} >= {
    (kind, "level-ice-latitude", "degree") for kind in ("planet", "moon")}
provider, = [p for p in schema["providers"] if p["name"] == key]
assert provider["unit"] == "kg/m2" and set(provider["kinds"]) == {"planet", "moon"}
assert not provider["footprints"] and not provider["acceptsResolution"]


def observe(seed, body, *settings, seconds=0, status="available"):
    flags = [arg for setting in settings for arg in ("--set", f"{body}.level-{setting}")]
    world = subprocess.check_output([args.system, str(seed), "--with", "climate", *flags], timeout=10)
    cmd = [args.sample, body, "0", "0", "1", str(seconds), "0", body]
    fields = json.loads(subprocess.check_output(cmd, input=world, timeout=10))["targets"][0]
    supply = fields[key]
    assert supply["status"] == status and supply["uncertainty"] is None, supply
    if status != "available":
        assert supply["value"] is None and supply["none"]
        assert not {"parcel", "band", "otherIceKgM2", "referenceM", "source"}.intersection(supply)
        return fields
    parcel = supply["parcel"]
    levels = parcel["levels"]
    ice = supply["value"]
    assert supply["referenceM"] > 0 and 0 <= ice == parcel["iceKgM2"] <= parcel["waterKgM2"]
    assert math.isclose(ice + parcel["vapourKgM2"], parcel["waterKgM2"])
    assert len(levels) == 9 and math.isclose(math.fsum(row["iceKgM2"] for row in levels), ice)
    assert all(a["pressurePa"] > b["pressurePa"] and a["riseM"] < b["riseM"]
               for a, b in zip(levels, levels[1:]))
    if ice:
        assert math.isclose(math.fsum(row["iceKgM2"] * row["riseM"] for row in levels) / ice,
                            parcel["centroidM"])
    return fields


observe(5775, "p5", status="unknown")
observe(10, "p3", status="inapplicable")
carrier = ("pressure=100000 Pa", "radius=65650000 m", "molar-mass=2.3 g/mol", "dry-exponent=0.28",
           "temperature-min=240 K", "temperature-max=250 K")


def giant(low, high, *extra, status="available"):
    return observe(5775, "p5", *carrier, f"water-fraction-min={low}", f"water-fraction-max={high}",
                   *extra, status=status)


deep = giant(0.0001, 0.0002)
stock = deep["bodies.column-ice-stock"]
supply = deep[key]
assert supply["source"] == stock["provider"] and supply["parcel"] == stock["cases"][0]
assert 0 < supply["value"] < supply["otherIceKgM2"] == stock["value"][1]
assert supply["referenceM"] == 65650000 and "band" not in supply
assert deep["bodies.column-ice-sheet"]["status"] == "unknown"
assert giant(0.0001, 0.0002, "ice-extinction=0 m2/kg")[key] == supply
assert giant(0, 0)[key]["value"] == 0
assert giant(0, 0.0002, status="unknown")["bodies.column-ice-stock"]["value"][0] == 0

# Probe at the equator while selecting a fixed high-latitude source.
latitude = "ice-latitude=80 degree"
values = []
for seconds, step in ((0, 9), (12957624, 21), (0, 9)):
    land = observe(704, "p2", latitude, seconds=seconds)
    band = land["bodies.column-band-ice"]
    supply = land[key]
    assert supply["source"] == band["provider"] and "otherIceKgM2" not in supply
    assert supply["band"] == {"latitudeDeg": 80, "step": step, "iceKgM2": band["value"]}
    assert supply["value"] == band["value"] and supply["resolutionM"] == band["resolutionM"]
    assert supply["parcel"]["levels"][0]["pressurePa"] == band["pressurePa"]
    assert supply["parcel"]["waterKgM2"] == band["waterKgM2"]
    values.append(supply)
assert values[0] == values[2] and values[0]["value"] > values[1]["value"] > 0
observe(704, "p2", latitude, "temperature-min=240 K", status="unsupported")
observe(704, "p2", "ice-latitude=0 degree", status="unsupported")

# Apply loss after choosing the seasonal source. The sheet reports the
# original source mass while its peak uses the remaining suspended mass.
history = []
for seconds in (0, 12957624, 0):
    fields = observe(704, "p2", latitude, "ice-retained=0.5", "ice-particles=1000000 1/m2",
                     "east-wind=25 m/s", seconds=seconds)
    optics = fields["bodies.column-ice-optics"]
    sheet = fields["bodies.column-ice-sheet"]
    assert optics["resolutionM"] == sheet["resolutionM"] == fields[key]["resolutionM"]
    assert sheet["band"] == fields[key]["band"]
    assert optics["optics"]["retainedKgM2"] == sheet["band"]["iceKgM2"]/2
    assert sheet["value"] > optics["value"] > 0
    history.append((optics, sheet))
assert history[0] == history[2] and history[1][0]["value"] < history[0][0]["value"]

# A tapered band has geometric bounds even outside its source latitude.
outside = observe(704, "p2", latitude, "ice-extinction=0.25 m2/kg", "east-wind=25 m/s", "ice-taper=0.5")
sheet = outside["bodies.column-ice-sheet"]
assert sheet["taper"] == .5 and sheet["probe"]["insetFraction"] > 0
assert sheet["probe"]["opticalDepth"] == sheet["probe"]["resolvedDepth"] == 0
