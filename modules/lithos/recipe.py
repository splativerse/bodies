"""Export a Lithos v1 specimen, deposit or array from the captured catalog."""
import argparse
import hashlib
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent
CATALOG = json.loads((HERE / "catalog.json").read_text(encoding="utf8"))
FIELDS = CATALOG["fields"]
STUDIES = CATALOG["studies"]
RESOLUTIONS = {2: (2, 3, 4, 6, 8), 3: (2, 3, 4, 5, 6), 6: (2, 3), 8: (2,)}
RESPONSES = {"transport": "roll", "wind": "cut", "stress": "cracks",
             "solution": "dissolve", "impact": "scars"}


def validate(seed, params):
    if type(seed) is not int or not 0 <= seed < 2**32:
        raise ValueError("seed must be an unsigned 32-bit integer")
    if params.keys() != FIELDS.keys():
        raise ValueError(f"unexpected or missing controls {params.keys() ^ FIELDS.keys()}")
    for key, field in FIELDS.items():
        v = params[key]
        if "items" in field:
            valid = v in field["items"]
        else:
            valid = type(v) in (int, float) and field["min"] <= v <= field["max"]
        if not valid:
            raise ValueError(f"invalid {key} value {v!r}")


def specimen(study, seed, patch, sorting=None):
    if not isinstance(patch, dict):
        raise ValueError("edits must be a JSON object")
    params = CATALOG["defaults"] | STUDIES[study]["overrides"] | patch
    validate(seed, params)
    output = dict(tool="Lithos", version=1, seed=seed, params=params)
    if sorting is not None:
        if type(sorting) not in (float, int) or not 0 <= sorting <= 100:
            raise ValueError("sorting must be between 0 and 100")
        output.update(deposit=True, sorting=sorting)
    return output


def categories(key):
    # Automatic material and formation are valid base settings only.
    items = FIELDS[key]["items"]
    return items if key == "world" else items[1:]


def samples(key, n):
    field = FIELDS[key]
    fractions = [i / (n - 1) for i in range(n)]
    if "items" in field:
        items = categories(key)
        return [items[math.floor(t * (len(items) - 1) + .5)] for t in fractions]
    lo, hi = field["min"], field["max"]
    if field.get("log"):
        values = [float(format(lo * (hi / lo)**t, ".5g")) for t in fractions]
        return [int(v) if v.is_integer() else v for v in values]
    return [math.floor(lo + t * (hi - lo) + .5) for t in fractions]


def sweep(stone, axes, n, survey):
    d = len(axes)
    if d not in RESOLUTIONS or len(set(axes)) != d or set(axes) - FIELDS.keys():
        raise ValueError("choose 2, 3, 6 or 8 different field names")
    if n not in RESOLUTIONS[d]:
        raise ValueError(f"choose a resolution from {RESOLUTIONS[d]}")
    if survey and (n != 4 or d != 2 or axes[0] not in ("world", "origin")):
        raise ValueError("survey needs two axes starting with world or origin and n=4")
    values = [samples(key, n) for key in axes]
    if survey:
        values[0] = categories(axes[0])
    panels = math.ceil(len(values[0]) / n) if survey else n**(d - 2)
    columns = math.ceil(math.sqrt(panels))
    base = stone["params"]
    rows = []
    for y in range(n * math.ceil(panels / columns)):
        line = []
        for x in range(n * columns):
            panel = (y // n) * columns + x // n
            if panel >= panels:
                line.append(None)
                continue
            indices = [x % n, y % n]
            if survey:
                indices[0] += panel * n
                if indices[0] >= len(values[0]):
                    line.append(None)
                    continue
            elif d == 3:
                indices.append(panel)
            else:
                for k in range(1, d // 2):
                    indices.extend((i // n**k) % n for i in (x, y))
            edits = {key: v[i] for key, v, i in zip(axes, values, indices)}
            line.append(base | edits)
        rows.append(line)
    return dict(tool="Lithos", version=1, seed=stone["seed"], base=base,
                axes=axes, n=n, survey=survey, rows=rows)


def records(name):
    return [json.loads(line) for line in (HERE / (name + ".jsonl")).read_text(encoding="utf8").splitlines()]


def require(condition, case):
    if not condition:
        raise ValueError(f"reference mismatch in {case}")


def check_arrays():
    count = 0
    cases = records("arrays")
    require(len(cases) == 28 and set(STUDIES) == {c["study"] for c in cases}, "study coverage")
    for case in cases:
        axes = case["axes"]
        base = specimen(case["study"], CATALOG["seed"], {})
        rows = sweep(base, axes, case["n"], case["survey"])["rows"]
        cells = []
        for i, line in enumerate(rows):
            for j, params in enumerate(line):
                if params is not None:
                    validate(base["seed"], params)
                    cells.append([i, j, *(params[k] for k in axes)])
        data = json.dumps(cells, separators=(",", ":"), ensure_ascii=False).encode()
        require(len(rows) == case["height"] and len(rows[0]) == case["width"]
                and len(cells) == case["count"]
                and hashlib.sha256(data).hexdigest() == case["sha256"], case["study"])
        count += len(cells)
    return count


def check_specimens():
    cases = records("specimens")
    require(len(cases) == 137, "specimen count")
    expected = [{}] + [s["overrides"] for s in STUDIES.values()]
    for key, f in FIELDS.items():
        expected.extend({key: v} for v in (f["items"] if "items" in f else [f["min"], f["max"]]))
    require([c["patch"] for c in cases[:96]] == expected, "coverage")
    for c in cases:
        p = CATALOG["defaults"] | c["patch"]
        validate(c["seed"], p)
        site = CATALOG["worlds"][p["world"]]
        material = site["native"] if p["material"] == "Local" else p["material"]
        rock = CATALOG["materials"][material]
        origin = site["nativeOrigin"] if material == site["native"] else rock["typical"]
        if p["origin"] != "Typical":
            origin = p["origin"]
        r = c["resolved"]
        require((r["material"], r["origin"]) == (material, origin), c["label"])
        grade = next(name for mm, name in [(256, "Boulder"), (64, "Cobble"), (4, "Pebble"),
                                           (2, "Granule"), (0, "Sand")] if p["size"] >= mm)
        require(grade == c["grade"] and math.isclose(1000 * max(c["sizeM"]), p["size"], rel_tol=1e-6),
                (c["label"], "size"))
        require(c["vertices"] == 10 * 4**c["level"] + 2 and c["triangles"] == 20 * 4**c["level"],
                (c["label"], "topology counts"))
        require(c["volume"] > 0 and math.isclose(c["volume"] * rock["density"], c["massKg"]),
                (c["label"], "mass"))
        sphere_area = (36 * math.pi * c["volume"]**2)**(1/3)
        require(0 < c["sphericity"] <= 1 and math.isclose(sphere_area, c["area"] * c["sphericity"]),
                (c["label"], "sphericity"))
        require(len(c["probes"]) == 3, (c["label"], "probe count"))
        for xyz, normal, rgb in c["probes"]:
            require(0 <= xyz[1] <= c["sizeM"][1] and math.isclose(math.hypot(*normal), 1, rel_tol=1e-6)
                    and all(0 <= x <= 1 for x in rgb), c["label"])
        if p["exposure"] == 0:
            require(r["coat"] == 0 and all(r[k] == 0 for k in RESPONSES.values()), c["label"])
    for control, response in RESPONSES.items():
        low, high = [c["resolved"] for c in cases if set(c["patch"]) == {control}]
        require(low[response] == 0 < high[response] and all(
            low[k] == high[k] for k in RESPONSES.values() if k != response), control)
    for world, site in CATALOG["worlds"].items():
        if site["wind"] == 0:
            pair = [c for c in cases if c["label"] == "still" and c["patch"]["world"] == world]
            require([c["patch"]["wind"] for c in pair] == [0, 100]
                    and (pair[0] | {"patch": pair[1]["patch"]}) == pair[1], world)
    fresh = [c for c in cases if c["label"] == "fresh"]
    require(len({tuple(c["sizeM"]) for c in fresh}) == 16, "fresh shape diversity")
    require([c["level"] for c in cases if c["label"] == "detail"] == list(range(1, 7)), "detail")
    seeds = {c["seed"]: c["probes"] for c in cases if c["label"] == "seed"}
    require(seeds.keys() == {0, 1, 2**32 - 1} and seeds[0] != seeds[1], "seed range")
    return len(cases)


def check_wear():
    wear = {(c["patch"]["world"], c["patch"]["exposure"]): c for c in records("wear")}
    for world in CATALOG["worlds"]:
        for exposure in (0, 33, 67, 100):
            c = wear[world, exposure]
            require(c["seeds"] == [7, 199, 1729] and c["patch"]["size"] == 450 and c["level"] == 5
                    and len(c["sphericity"]) == 3 and all(0 < v <= 1 for v in c["sphericity"]), world)
    fresh = wear["Titan", 0]["sphericity"]
    require(fresh == wear["Pluto", 0]["sphericity"] and all(
        a < b < c for a, b, c in zip(wear["Pluto", 100]["sphericity"], fresh,
                                    wear["Titan", 100]["sphericity"])), "ice exposure")
    return len(wear) * 3


def check_deposits():
    cases = records("deposits")
    require([c["sorting"] for c in cases] == [0, 50, 100], "sorting")
    for c in cases:
        members = c["members"]
        require(len(members) == 45 and members[0] == cases[0]["members"][0], "deposit center")
        p = CATALOG["defaults"] | c["patch"]
        disks = []
        for i, m in enumerate(members):
            validate(m["seed"], p | {"size": m["size"], "form": m["form"]})
            if i == 0:
                require((m["seed"], m["size"], m["form"]) == (c["seed"], p["size"], p["form"])
                        and m["x"] == m["z"] == m["yaw"] == 0, "central specimen")
            x, z = m["x"], m["z"]
            radius = math.hypot(m["sizeM"][0], m["sizeM"][2]) / 2
            require(m["level"] == (3 if i else 6)
                    and math.isclose(1000 * max(m["sizeM"]), m["size"], rel_tol=1e-6)
                    and all(math.hypot(x - a, z - b) >= radius + r for a, b, r in disks), f"deposit slot {i}")
            disks.append((x, z, radius))
    return len(cases)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("study", choices=STUDIES, nargs="?")
    cli.add_argument("--seed", type=int, default=CATALOG["seed"])
    cli.add_argument("--patch", default="{}", help="JSON object of control overrides")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--sorting", type=float, help="export a deposit with sorting in [0,100]")
    mode.add_argument("-n", type=int, help="export an array with n samples per axis")
    cli.add_argument("--axes", nargs="+", help="explicit array axes, disabling category survey")
    mode.add_argument("--check", action="store_true", help="check fixtures and compare array layouts")
    args = cli.parse_args()
    if args.check:
        print(f"Matched {check_arrays()} cells. Checked {check_specimens()} specimens, "
              f"{check_wear()} wear measurements and {check_deposits()} deposits.")
        return
    if args.study is None:
        cli.error("supply a study or --check")
    if args.axes and args.n is None:
        cli.error("--axes requires -n")
    try:
        output = specimen(args.study, args.seed, json.loads(args.patch), args.sorting)
        if args.n is not None:
            study = STUDIES[args.study]
            output = sweep(output, args.axes or study["axes"], args.n, study["survey"] and not args.axes)
    except ValueError as error:
        cli.error(str(error))
    print(json.dumps(output, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
