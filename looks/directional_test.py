"""A real binary produces two direct-light inputs with one display gain."""
import json
import math
import re
import subprocess
import sys
import tempfile

system, looks, scenes = sys.argv[1:]
single = ("planet ground bare height-map radius air cover-zero thermal ice\nsun toward\n"
          "distant light track focus\nfar-lights\nsurface-gravity\nepoch")
directional = "directional toward color intensity shadow"
forms = single + "\n" + directional
source = subprocess.check_output([system, "406", "--with", "companions", "--with", "climate", "--with", "places"])
rows = {r["id"]: r for r in map(json.loads, source.splitlines()) if "id" in r}
body = "p1.m1"


def visit(epoch=0, capabilities=forms, place="orbit", data=source, directory=None):
    command = [looks, "--ray-forms", capabilities, "--scenes", scenes, "--plate", "unused",
               "--maps", cache if directory is None else directory, "--place", place, body]
    if epoch is not None:
        command += ["--epoch", str(epoch)]
    return json.loads(subprocess.check_output(command, input=data, timeout=10))


def changed(entry, key, **values):
    records = [dict(row, **{key: dict(row[key], **values)}) if id == entry else row for id, row in rows.items()]
    return "\n".join(map(json.dumps, records)).encode()


def spectral(light):
    kelvin = light["temperatureK"]
    def planck(nm):
        c = 1.4388e7 / nm
        return math.expm1(c/5772) / math.expm1(c/kelvin) * (5772/kelvin)**4
    bands = list(map(planck, (612, 549, 465)))
    color = [t*b/max(bands) for b, t in zip(bands, (1., .83, .58))]
    return color, max(bands)*light["irradianceWm2"]/1361


def check(view):
    first, second = view["illumination"]
    assert "previewSun" not in first and "previewSun" not in second
    color, strength = spectral(first)
    tint, additional = spectral(second)
    sun, light = view["directionalLights"]
    assert [sun["id"], light["id"]] == ["star", "s1"]
    assert sun["slot"] == 0 and light["slot"] == 1
    assert sun["enabled"] and light["enabled"] and light["shadow"] == "local-hard"
    assert math.dist(color, sun["color"]) < .0001
    assert math.dist(tint, light["color"]) < 1e-10
    assert math.isclose(light["intensity"] / sun["intensity"], additional / strength)
    for tag, actual, star in [("sun", sun, first), ("directional", light, second)]:
        line, = [line for line in view["scene"].splitlines() if line.startswith("(" + tag + " ")]
        for key, expected in [("toward", star["toward"]), ("color", actual["color"]), ("intensity", [actual["intensity"]])]:
            group = re.search(r"\(" + key + r" ([.0-9 -]+)\)", line)[1]
            assert math.dist(list(map(float, group.split())), expected) < 1e-8
        assert actual["towardWorld"] == star["toward"]
    assert "(shadow on)" in line and "(thermal " in view["scene"]
    assert any("thermal heating" in msg for msg in view["said"])


def omitted(view):
    assert "(directional " not in view["scene"]
    assert len(view["illumination"]) == 2
    assert len(view.get("directionalLights", [])) < 2
    assert any("binds only the primary" in msg for msg in view["said"])


def schema(capabilities):
    spec = json.loads(subprocess.check_output([looks, "--schema", "--ray-forms", capabilities]))
    return {item["name"]: item["requires"] for item in spec["extensions"]}


name = "bodies.ray.directional"
requirements = schema(forms)[name]
for cap in requirements:
    if cap["type"] != "capability":
        continue
    keys = cap.get("fields", [None])
    for key in keys:
        lines = forms.splitlines()
        idx = next(i for i, line in enumerate(lines) if line.split()[0] == cap["name"])
        lines[idx] = lines[idx].replace(" " + key, "") if key else ""
        masked = "\n".join(lines)
        assert name not in schema(masked)

with tempfile.TemporaryDirectory() as cache:
    both = visit()
    check(both)
    live = forms + " epoch-lights"
    assert name + ".preview" in schema(live) and name + ".preview" not in schema(forms)
    assert "previewLights" not in both
    for seconds in (0, rows[body]["day"]["value"] * 900):
        quick = json.loads(subprocess.check_output(
            [looks, body, "--quick", "--scenes", scenes, "--ray-forms", live, "--epoch", str(seconds)],
            input=source, timeout=10))
        full = visit(seconds, live)
        pair = quick["previewLights"]
        assert pair == full["previewLights"] and "directionalLights" not in quick
        assert pair["directional"] == full["directionalLights"][1]
        for key in ("id", "color", "intensity"):
            assert pair["primary"][key] == full["directionalLights"][0][key]
        assert math.dist(pair["primary"]["towardWorld"], full["directionalLights"][0]["towardWorld"]) < 1e-8
    for unsupported in (visit(capabilities=live, directory=""), visit(epoch=None, capabilities=live),
                        visit(capabilities=live, data=changed(body, "pressure", value=1))):
        assert "previewLights" not in unsupported
    control = visit(capabilities=single)
    omitted(control)
    assert both["illumination"] == control["illumination"]
    assert both["directionalLights"][0] == control["directionalLights"][0]
    assert both["scene"].split("\n(directional ")[0] == control["scene"]
    later = visit(rows[body]["day"]["value"] * 900)
    check(later)
    assert math.dist(later["directionalLights"][1]["towardWorld"], both["directionalLights"][1]["towardWorld"]) > 1
    secondary = visit(data=changed("s1", "luminosity", value=1e-8))
    check(secondary)
    assert secondary["directionalLights"][1]["intensity"] < 1e-6
    legacy = visit(capabilities=forms.replace(" radius", ""))
    check(legacy)
    assert legacy["scene"].count("(cover 0)") == 1
    omitted(visit(epoch=None))
    omitted(visit(directory=""))
    omitted(visit(place="globe"))
    omitted(visit(data=changed(body, "cloud", value=.25)))
    omitted(visit(data=changed(body, "pressure", value=1)))
    omitted(visit(data=changed("s1", "luminosity", value=1e12)))
    bad = visit(data=changed("s1", "luminosity", unit="W"))
    omitted(bad)
    assert "irradianceWm2" not in bad["illumination"][1]
