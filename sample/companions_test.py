"""Compare both resolved stars, orbital frames and unattenuated illumination."""
import json
import math
from pathlib import Path
import subprocess
import sys

sample, system, looks = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
profile = ["--with", "companions"]
au = 149597870700.


def run(*cmd, source=None):
    return subprocess.check_output(cmd, input=source, timeout=10)


def entries(raw):
    return {row["id"]: row for row in map(json.loads, raw.splitlines()) if "id" in row}


schema = json.loads(run(system, "--schema"))
module, = [m for m in schema["extensions"] if m["name"] == "bodies.stellar.companion"]
assert any(r["name"] == "mass" and r["unit"] == "earth" for r in module["requires"])
selected = run(system, *profile, "--find", "star.companions=1 kind=moon air=lost sea=0 light<0.00003", "--seeds", "406")
assert any(row.get("seed") == 406 and row["id"] == "p1.m1" for row in map(json.loads, selected.splitlines()))

flags = ["--with", "places", "--with", "climate"]
raw = run(system, "406", *profile, *flags)
binary = entries(raw)
single = entries(run(system, "406", *flags))
assert set(binary) - set(single) == {"s1"}
assert all({key: binary[id][key] for key in body} == body for id, body in single.items())
assert binary["star"]["companions"]["value"] == 1
assert entries(run(system, "1", *profile))["star"]["companions"]["value"] == 0
kept = (root / "system/kept-190.jsonl").read_bytes()
assert set(entries(run(system, "-", *profile, source=kept))) == set(entries(run(system, "-", source=kept)))
assert raw == run(system, "-", *profile, *flags, source=raw)
assert "s1" not in entries(run(system, "406", *profile, "--set", "star.companion-candidates=0"))
rejected = run(system, "406", *profile, *flags, "--set", "s1.orbit=2 au")
assert entries(rejected)["s1"]["room"]["value"] is None
assert entries(run(system, "406", *profile, "--set", "s1.period=2 day"))["s1"]["room"]["value"] is None

primary, secondary = binary["star"], binary["s1"]
assert secondary["kind"] == "star" and secondary["parent"] == "star"
assert secondary["to-nearest"]["value"] == [1, 0, 0] and secondary["ahead"]["value"] == [0, 0, -1]
assert not any(r.get("parent") == "s1" for r in binary.values())
assert secondary["age"]["value"] == primary["age"]["value"] <= secondary["life"]["value"]
assert secondary["metals"]["value"] == primary["metals"]["value"]
mass = primary["mass"]["value"] + secondary["mass"]["value"]
separation = secondary["orbit"]["value"]
period = secondary["period"]["value"] * 86400
expected = math.tau * math.sqrt((separation*au)**3 / (6.6743e-11 * mass * 5.9722e24))
assert math.isclose(period, expected, rel_tol=1e-5)
assert 6 * binary["p1"]["orbit"]["value"] < separation <= 5000
assert math.isclose(math.hypot(*secondary["barycenter"]["value"]),
                    separation * secondary["mass"]["value"] / mass, rel_tol=1e-5)


def posed(t, frame, *targets):
    response = run(sample, frame, "0", "0", "0", str(t), "0", *targets, source=raw)
    return {r["id"]:r for r in json.loads(response)["targets"]}


def view(t, body, source=raw):
    data = run(looks, "--quick", "--scenes", root/"looks/scenes", "--epoch", str(t), body, source=source)
    return json.loads(data)


assert [s["id"] for s in view(0, "p1.m1", rejected)["illumination"]] == ["star"]
assert posed(0, "s1", "s1")["s1"]["bodies.irradiance"]["value"] is None
for t in (0, period/4, -period/4):
    phase = math.radians(secondary["binary-phase"]["value"]) + math.tau*t/period
    expected = [separation*math.cos(phase), 0, -separation*math.sin(phase)]
    orbital = posed(t, "star", "s1")["s1"]["bodies.offset"]["value"]
    assert math.dist([x/au for x in orbital], expected) < 1e-10
    assert math.dist(view(t, "s1")["place"]["value"], expected) < 1e-10
    sources = view(t, "p1.m1")["illumination"]
    assert [s["id"] for s in sources] == ["star","s1"]
    survey = posed(t, "p1.m1", "star", "s1")
    for light in sources:
        src = survey[light["id"]]
        offset = src["bodies.offset"]["value"]
        distance = math.hypot(*offset)
        flux = 1361 * binary[light["id"]]["luminosity"]["value"] / (distance/au)**2
        assert math.dist([x/distance for x in offset], light["toward"]) < 1e-10
        assert src["bodies.irradiance"]["unit"] == "W/m2"
        assert math.isclose(src["bodies.irradiance"]["value"], flux)
        assert math.isclose(light["irradianceWm2"], flux)

# Source discovery belongs to the graph even when no visual adapter runs.
def selected(data, radius=0, options=("--sources=irradiance",)):
    return json.loads(run(sample, "p1.m1", "0", "0", "0", "-42", str(radius), *options,
                          "p1.m1", source=data))


ordinary = selected(raw, options=())
expanded = selected(raw)
lights = expanded.pop("sources")
assert expanded == ordinary and [s["id"] for s in lights] == ["star", "s1"]
direct = posed(-42, "p1.m1", "star", "s1")
for source in lights:
    assert all(direct[source["id"]][k] == v for k,v in source.items())
assert [s["id"] for s in selected(rejected)["sources"]] == ["star"]
assert all(s["bodies.irradiance"]["status"] == "unsupported" for s in selected(raw, 100)["sources"])
