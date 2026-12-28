"""Graph profiles and Standpoint responses agree across all generated kinds."""
import json
import subprocess
import sys

system, regions = sys.argv[1:]


def generate(*args):
    return subprocess.check_output([system, *args])


def profile(rows, name):
    return json.loads(subprocess.check_output([regions, name], input=rows))["standpoint"]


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
retained = profile(generate("685713", "--with", "climate"), "p2")
assert retained["atmosphere"] == "retained" and retained["facts"]["water"]["value"] == "frozen"
assert retained["facts"]["sea"]["value"] is None and retained["facts"]["pressure"]["value"] > 2
assert "climate" not in retained["layers"] and "terrain" not in retained["layers"]

# A role name alone cannot establish ground or an envelope.
incomplete = {"kind": "planet", "id": "unknown", "class": {"value": "giant"},
              "radius": {"value": 200, "unit": "furlongs"}}
unknown = profile(json.dumps(incomplete).encode(), "unknown")
assert unknown["profile"] is None and unknown["surface"] == "unknown"
assert "radius" not in unknown["facts"] and unknown["limitations"]
