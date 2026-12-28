"""Stated local wind survives graph serialization and capability negotiation."""
import json
import subprocess
import sys

system, looks, scenes = sys.argv[1:]
forms = "planet sea bare ice\nmaterial liquid density tension ior\nsea-wind at offset toward speed"
fields = {"wind-latitude": "42.0543450", "wind-longitude": "131.4098924",
          "wind-toward": 65, "wind-speed": 0}


def resolve(values):
    args = [arg for key, value in values.items() for arg in ("--set", f"p4.{key}={value}")]
    data = subprocess.check_output([system, "23", "--with", "climate", *args])
    return list(map(json.loads, data.splitlines()))


def scene(rows, declarations=forms):
    data = "\n".join(map(json.dumps, rows))
    return json.loads(subprocess.check_output(
        [looks, "--ray-forms", declarations, "--scenes", scenes, "p4"], text=True, input=data))


assert "(sea-wind " not in scene(resolve({}))["scene"]
rows = resolve(fields)
assert "(offset 0 0) (toward 65) (speed 0)" in scene(rows)["scene"]
assert "(sea-wind " not in scene(rows, forms.removesuffix(" speed"))["scene"]
incomplete = scene(resolve(dict(fields, **{"wind-east": 900})))
assert "(sea-wind " not in incomplete["scene"] and "wind-north" in str(incomplete["said"])
rows = resolve(dict(fields, **{"wind-east": 900, "wind-north": 0, "wind-speed": 9}))
assert "(offset 900 0) (toward 65) (speed 9)" in scene(rows)["scene"]
p = next(row for row in rows if row.get("id") == "p4")
assert p["wind-longitude"]["value"] == 131.4098924
p["wind-speed"]["unit"] = "km/h"
assert "(sea-wind " not in scene(rows)["scene"]
p["wind-speed"]["unit"] = "m/s"
p["sea-phase"]["value"] = "solid"
assert "(sea-wind " not in scene(rows)["scene"]
