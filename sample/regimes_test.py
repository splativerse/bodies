"""Generated bodies at body-fixed +Z, without a plate surface probe."""
import json
import os
import subprocess
import sys

sample, enabled = sys.argv[1:]
env = dict(os.environ, SPLATIVERSE_TERRAIN_PROBE="")


def survey(seed, host, radius, life=False):
    world = json.dumps(dict(id="star", seed=seed)) + "\n"
    profile = ["--with=biosphere"] if life else []
    options = ["--resolution=1"] if radius else []
    result = subprocess.check_output(
        [sample, *profile, host, "0", "0", "1", "0", str(radius), *options,
         f"--reality=generated-{seed}", "--revision=1", host],
        input=world, text=True, env=env, timeout=5)
    return json.loads(result)["targets"][0]


def check(row, key, status, value=None):
    obs = row["bodies." + key]
    assert obs["status"] == status, (seed, host, key, obs)
    if status != "available":
        assert obs["none"] and obs["value"] is None, obs
    else:
        assert obs["validity"] and obs["value"] == value, obs


# Material and phase need evidence independent of a solid-looking image.
for seed, host, status, material in (
    (10, "p9", "available", "mineral"),   # Airless
    (1, "p5.m1", "available", "ice"),     # Mixed ice and rock, unspecified ice
    (10, "p13", "available", "water"),    # Frozen sea
    (10, "p3", "unknown", None),          # Unresolved cold surface
    (5158, "p6", "unknown", None),        # Above dry solid model range
    (685713, "p2", "unknown", None),      # Unresolved methane inventory
    (278, "p7", "inapplicable", None),    # Deep envelope
):
    disk = survey(seed, host, 8)
    point = survey(seed, host, 0)
    check(disk, "substrate-material", status, material)
    check(disk, "substrate-phase", status, "solid" if material else None)
    if material in ("mineral", "ice"):
        slope = disk["bodies.substrate-slope"]
        assert slope["status"] == "available" and slope["resolutionM"] > 16
    else:
        check(disk, "substrate-slope", "unknown" if material else status)
    if status == "inapplicable":
        check(point, "envelope-level", "available", "visible-proxy")
    else:
        check(point, "envelope-level", "inapplicable")
    assert "life.cover" not in disk
    if enabled == "1":
        for radius, original in ((8, disk), (0, point)):
            with_life = survey(seed, host, radius, True)
            for key in original:
                if key.startswith(("bodies.substrate-", "bodies.envelope-", "bodies.site-")):
                    assert original[key] == with_life[key], (seed, host, key)
            assert with_life["life.cover"]["value"] is None, (seed, host)
