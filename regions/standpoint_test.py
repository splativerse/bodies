"""Graph profiles and Standpoint responses agree across all generated kinds."""
import json
from pathlib import Path
import subprocess
import sys

system, regions = sys.argv[1:]


def generate(*args):
    return subprocess.check_output([system, *args])


def mapped(rows, name):
    return json.loads(subprocess.check_output([regions, name], input=rows))


def profile(rows, name):
    return mapped(rows, name)["standpoint"]


schema = json.loads(generate("--schema"))
ext, = [e for e in schema["extensions"] if e["name"] == "bodies.standpoint"]
assert {(r["kind"], r["name"]) for r in ext["requires"] if r["type"] == "property"} == {
    (kind, key) for kind in ("planet", "moon") for key in ("ground", "air")}
prop, = [p for p in schema["properties"] if p["name"] == "standpoint"]
assert prop["part"] == "standpoint" and set(prop["kinds"]) == set(schema["kinds"])

# A single generated system includes both aggregate kinds and a giant.
plain = generate("3")
asked = generate("3", "--with", "standpoint")
old = [json.loads(row) for row in plain.splitlines()]
new = [json.loads(row) for row in asked.splitlines()]
assert all("standpoint" not in item for item in old)
assert [{k: v for k, v in item.items() if k != "standpoint"} for item in new] == old
seen = set()
for item in new:
    key = (item["kind"], item["standpoint"]["value"])
    if key in seen:
        continue
    seen.add(key)
    # Existing clients can send their old rows unchanged.
    descriptor = profile(plain, item["id"])
    assert descriptor["profile"] == item["standpoint"]["value"]
    assert descriptor["summary"] == item["standpoint"]["note"]
    facts = descriptor["facts"]
    assert all(item[k] == v for k, v in facts.items())
    if descriptor["profile"] == "photosphere":
        assert facts["temperature"]["unit"] == "K" and facts["luminosity"]["unit"] == "sun"
    if descriptor["profile"] == "annulus":
        assert facts["inner"]["unit"] == facts["outer"]["unit"] == "km"
    if descriptor["profile"] == "envelope":
        assert descriptor["atmosphere"] == "hydrogen" and facts["pressure"]["value"] is None
        assert facts["pressure"]["none"] and "gravity" in facts
    if descriptor["profile"] != "ground":
        assert descriptor["surface"] == "absent" and descriptor["layers"] == []
assert {kind for kind, _ in seen} == set(schema["kinds"])
assert ("planet", "envelope") in seen
observed = json.loads(generate("3", "--inspect", "p4.standpoint"))
assert observed["value"] == "envelope" and {r["property"] for r in observed["reads"]} == {"ground", "air"}

frozen = profile(generate("847291", "--with", "climate"), "p2")
assert frozen["atmosphere"] == "frozen" and frozen["facts"]["sea"]["value"] == 0
assert frozen["facts"]["pressure"]["value"] is None and "relief" in frozen["layers"]
methane = mapped(generate("685713", "--with", "climate"), "p2")
retained = methane["standpoint"]
assert retained["atmosphere"] == "retained" and retained["facts"]["water"]["value"] == "frozen"
assert retained["facts"]["sea"]["value"] is None and retained["facts"]["pressure"]["value"] > 2
assert "climate" not in retained["layers"] and "terrain" not in retained["layers"]
assert not methane["classes"] and "Sea coverage is unknown" in " ".join(methane["says"])
assert retained["facts"]["sea-of"]["value"] == "methane"

# Renderer caps are not physical coastlines.
ocean = mapped(generate("10", "--with", "climate"), "p13")
assert ocean["standpoint"]["facts"]["sea"]["value"] == 1
assert ocean["standpoint"]["facts"]["sea-phase"]["value"] == "solid"
assert ocean["standpoint"]["facts"]["sea-density"]["unit"] == "kg/m3"
assert ocean["standpoint"]["facts"]["sea-tension"]["value"] is None
slope = ocean["standpoint"]["facts"]["sea-rms-slope"]
assert slope["value"] == .015 and "assumption" in slope["note"]
only, = ocean["classes"]
assert only["phase"] == "solid" and only["letters"] == "sea" and only["words"] == "frozen sea" and only["share"] == 1
assert "coasts" not in ocean["standpoint"]["layers"] and not ocean["coasts"]["fine"]
assert "95%" not in " ".join(ocean["standpoint"]["limitations"])

# Mutate one resolved fact in an otherwise usable wet-world catalogue.
kept = Path(__file__).resolve().parents[1] / "system" / "kept-190.jsonl"
catalogue = subprocess.check_output([system, "-", "--with", "climate"], input=kept.read_bytes())


def variant(**facts):
    rows = list(map(json.loads, catalogue.splitlines()))
    next(r for r in rows if r.get("id") == "p12").update(facts)
    return mapped(b"\n".join(json.dumps(r).encode() for r in rows), "p12")


normal = variant()
assert "climate" in normal["standpoint"]["layers"]
liquid = normal["standpoint"]["facts"]
assert liquid["sea-phase"]["value"] == "liquid" and liquid["sea-density"]["value"] == 998.2
solid = liquid["sea-solid-density"]
assert solid["value"] == 917 and solid["unit"] == "kg/m3" and "Reference ice" in solid["note"]
assert retained["facts"]["sea-solid-density"]["value"] is None
assert normal["classes"][0]["color"] != only["color"]
for delta in ({"warmth": {"value": None, "unit": "K"}}, {"warmth": {"value": 22, "unit": "C"}},
              {"pressure": {"value": 1, "unit": "Pa"}}):
    result = variant(**delta)
    assert result["standpoint"]["layers"] == ["coasts"]
    assert {c["letters"] for c in result["classes"]} == {"sea", "land"}
    assert "No climate is known" in " ".join(result["says"])
missing = variant(ground={"value": None})
assert missing["standpoint"]["profile"] is None and not missing["standpoint"]["layers"] and not missing["classes"]

# A role name alone cannot establish ground or an envelope.
incomplete = {"kind": "planet", "id": "unknown", "class": {"value": "giant"},
              "radius": {"value": 200, "unit": "furlongs"}}
unknown = profile(json.dumps(incomplete).encode(), "unknown")
assert unknown["profile"] is None and unknown["surface"] == "unknown"
assert "radius" not in unknown["facts"] and unknown["limitations"]
