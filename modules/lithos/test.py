"""Compare the C++ expression with the independent v1 observations."""
import argparse
import itertools
import json
import math
import subprocess

from recipe import CATALOG, FIELDS, records, specimen, sweep, validate


def inputs(case):
    p = CATALOG["defaults"] | case["patch"]
    validate(case["seed"], p)
    fields = ("material", "origin", "fabric", "size", "form", "joints", "bedding",
              "pores", "exposure", "transport", "wind", "stress", "solution", "impact")
    values = [p["world"], case["seed"], *(p[k] for k in fields)]
    return " ".join(map(json.dumps, values))


def live_cases(root):
    """Optional comparison with an external study. No mesh construction."""
    params = []
    for case in records("arrays"):
        stone = specimen(case["study"], CATALOG["seed"], {})
        array = sweep(stone, case["axes"], case["n"], case["survey"])
        params.extend(p for row in array["rows"] for p in row if p)
    keys = ("world", "material", "origin")
    for values in itertools.product(*(FIELDS[k]["items"] for k in keys)):
        params.append(CATALOG["defaults"] | dict(zip(keys, values)))
    script = """
        import { derive, grade } from './src/model.js'
        import { readFileSync } from 'node:fs'
        for (const p of JSON.parse(readFileSync(0, 'utf8'))) {
            const {w, r, ...resolved} = derive(p)
            console.log(JSON.stringify({resolved, grade: grade(p.size)}))
        }
    """
    result = subprocess.run(["node", "--input-type=module", "-e", script], cwd=root,
                            input=json.dumps(params), text=True, stdout=subprocess.PIPE, check=True)
    lines = result.stdout.splitlines()
    if len(lines) != len(params):
        raise ValueError("Wrong number of reference expressions")
    return [dict(label="external", seed=CATALOG["seed"], patch=p, roughness=None,
                 metalness=None, **json.loads(line)) for p, line in zip(params, lines)]


def compare(executable, reference_root):
    fixtures = records("specimens")
    if len(fixtures) != 137:
        raise ValueError("Incomplete Lithos fixtures")
    if reference_root:
        fixtures.extend(live_cases(reference_root))
    data = ['""', *map(inputs, fixtures)]
    result = subprocess.run([executable, "--replay"], input="\n".join(data) + "\n",
                            text=True, stdout=subprocess.PIPE, check=True)
    lines = result.stdout.splitlines()
    if len(lines) != len(data):
        raise ValueError("Wrong number of native results")
    maximum = 0.
    for case, line in zip([fixtures[0], *fixtures], lines):
        p = CATALOG["defaults"] | case["patch"]
        resolved = case["resolved"]
        key = (case["label"], case["seed"], case["patch"])
        material, origin, grade, seed, *numeric = line.split("\t")
        if (material, origin, grade, int(seed)) != (resolved["material"], resolved["origin"],
                                                  case["grade"], case["seed"]):
            raise ValueError(f"{key} identity mismatch: {line}")
        expected = dict(axisM=p["size"] / 1000, fabric=p["fabric"], form=p["form"],
                        density=CATALOG["materials"][material]["density"],
                        roughness=case["roughness"], metalness=case["metalness"])
        for k in ("size", "roll", "cut", "cracks", "dissolve", "scars", "pores",
                  "layers", "joint", "rounding", "relief", "coat"):
            expected[k] = resolved[k]
        if len(numeric) != len(expected):
            raise ValueError(f"{key} incomplete native result")
        for (field, reference), actual in zip(expected.items(), map(float, numeric)):
            if reference is None:  # The live expression excludes mesh material properties.
                continue
            error = abs(reference - actual)
            if not math.isfinite(error) or error > 1e-12:
                raise ValueError(f"{key} {field} expected {reference}, got {actual}")
            maximum = max(error, maximum)
    print(f"Matched native defaults and {len(fixtures)} recipes, max absolute error {maximum:.3g}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("executable")
    cli.add_argument("--reference", help="also compare against a separate Lithos reference checkout")
    args = cli.parse_args()
    compare(args.executable, args.reference)
