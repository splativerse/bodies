"""Exercise registration, physical controls and the opt-in boundary through the system CLI."""
import json
import subprocess
import sys

binary, enabled = sys.argv[1:]
part = ("--with", "biosphere")


def run(*args):
    return subprocess.check_output([binary, *args], text=True)


def inspect(seed, world, prop, *settings):
    args = [str(seed), *part, "--inspect", world + "." + prop]
    for setting in settings:
        args.extend(["--set", world + "." + setting])
    return json.loads(run(*args))


assert "biosphere" not in run("--rules")
assert "biosphere" not in run("--schema")
if enabled == "0":
    absent = subprocess.run([binary, *part, "--rules"], text=True, capture_output=True)
    assert absent.returncode and "there is no part biosphere" in absent.stderr
    sys.exit(0)

extensions = {ext["name"] for ext in json.loads(run(*part, "--schema"))["extensions"]}
assert {"life.occurrence", "bodies.biosphere.inputs"} <= extensions
assert "biosphere\tplanet\t" in run("--rules", *part)

# Test fixtures from a bounded search. All ordinary graph values must survive selection.
def rows(*options):
    return {row["id"]: row for row in map(json.loads, run("17305", "--with", "climate", *options).splitlines())}


original, selected = rows(), rows(*part)
assert original == {name: {k: v for k, v in row.items() if not k.startswith("biosphere")}
                    for name, row in selected.items()}
p2 = selected["p2"]
assert p2["biosphere-age"]["value"] == original["star"]["age"]["value"]
assert p2["biosphere-key"]["value"] == "12079061399828231746"
assert p2["biosphere-world"]["value"] == "p2"
assert p2["biosphere"]["value"] == "established"
assert p2["biosphere-draw"]["value"] == .25377
assert p2["biosphere-min-age"]["value"] == p2["biosphere-fraction"]["value"] == .5
assert inspect(5158, "p3", "biosphere")["value"] == "established"
assert inspect(9354, "p6", "biosphere-eligible")["value"] == 1
assert inspect(9354, "p6", "biosphere")["value"] == "sterile"

control = rows(*part, "--set", "p2.biosphere-fraction=0")["p2"]
assert control["biosphere"]["value"] == "sterile"
for key in ("biosphere-key", "biosphere-draw", "biosphere-eligible", "climate-pressure", "sea", "warmth"):
    assert control[key] == p2[key]

# At fixed mean temperature, the modeled pressure determines the reference phase.
for pressure, eligible in [(1, 1), (.04, 1), (.01, 0), (0, 0)]:
    assert inspect(17305, "p2", "biosphere-eligible", "warmth=294 K",
                   f"climate-pressure={pressure} bar")["value"] == eligible
for change in ("sea=0", "sea=1", "warmth=260 K", "warmth=500 K", "sea-of=methane"):
    assert inspect(17305, "p2", "biosphere-eligible", change)["value"] == 0
unknown = inspect(17305, "p2", "biosphere", "settled=no")
assert unknown["value"] is None and "converged" in unknown["none"]

# The broad generated water class cannot override a pressure/temperature
# control. A conflicting supplied class or explicit phase requires resolution.
for change in ("water=frozen", "water=boils away", "sea-phase=solid"):
    unknown = inspect(17305, "p2", "biosphere", change)
    assert unknown["value"] is None and "conflicts" in unknown["none"]
    assert rows(*part, "--set", "p2." + change)["p2"]["biosphere"]["value"] is None
assert inspect(17305, "p2", "biosphere", "sea-phase=liquid", "water=may be liquid")["value"] == "established"
assert inspect(17305, "p2", "biosphere", "warmth=260 K", "sea-phase=liquid")["value"] is None
assert inspect(17305, "p2", "biosphere", "warmth=260 K", "sea-phase=solid")["value"] == "sterile"
