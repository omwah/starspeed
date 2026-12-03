"""Checks the ship models against content/ships.json.

    python3 tools/check_models.py

For each model: gltf_validator reports no errors or warnings; trimesh reads it; it has under 2,000
triangles (the tug under 3,000: see tools/models.md), as many as ships.json says; its bounds are the written bounds; every point is inside
one of its written boxes; every colour is one of the shared colours. Needs trimesh, numpy and
gltf_validator on the path. Exits 1 on any failure.
"""

import json
import os
import subprocess
import sys

sys.dont_write_bytecode = True

import numpy as np
import trimesh

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import glb_read  # noqa: E402

NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
NEAR = 2e-4
# The most triangles a model may have, less one: 2,000, and for the tug, which is five bays, three launch bays and
# a hull of 43 m, 3,000.
LIMIT = 2000
LIMITS = {"tug": 3000}


def main():
    with open(os.path.join(ROOT, "content", "ships.json"), encoding="utf-8") as f:
        written = json.load(f)
    with open(os.path.join(HERE, "ships_colours.json"), encoding="utf-8") as f:
        colours = json.load(f)["colours"]
    failures = []
    # (Every colour is an entry of the shared palette: tools/colours.py --check.)
    if subprocess.run([sys.executable, os.path.join(HERE, "colours.py"), "--check"], capture_output=True).returncode:
        failures.append("the colours of ships_colours.json are not the palette's: run tools/colours.py")
    if list(written["ships"]) != NAMES:
        failures.append("ships.json does not list exactly the ten models in order")
    # (The lists of the sets, models/<set>.json, stand beside the models: tools/fight_tables.py writes the fleets'.)
    found = sorted(n for n in os.listdir(os.path.join(ROOT, "models")) if n.endswith(".glb"))
    if found != sorted(n + ".glb" for n in NAMES):
        failures.append("models/ holds %s" % found)
    for name in NAMES:
        path = os.path.join(ROOT, "models", name + ".glb")
        entry = written["ships"][name]
        bad = []
        report = json.loads(subprocess.run(["gltf_validator", "-o", path], capture_output=True, text=True).stdout)
        issues = report["issues"]
        if issues["numErrors"] or issues["numWarnings"]:
            bad.append("validator: %d errors, %d warnings" % (issues["numErrors"], issues["numWarnings"]))
        if any(r.get("storage") != "glb" for r in report["info"].get("resources", [])):
            bad.append("names data outside the file")
        mesh = trimesh.load(path, force="mesh")
        mesh.merge_vertices()
        triangles = len(mesh.faces)
        if triangles >= LIMITS.get(name, LIMIT) or triangles != entry["triangles"]:
            bad.append("%d triangles, ships.json says %d" % (triangles, entry["triangles"]))
        lo, hi = mesh.bounds
        if not (np.allclose(lo, entry["bounds"]["min"], atol=NEAR) and np.allclose(hi, entry["bounds"]["max"], atol=NEAR)):
            bad.append("bounds %s %s differ from ships.json" % (lo, hi))
        radius = float(np.linalg.norm(mesh.vertices, axis=1).max())
        if abs(radius - entry["radius"]) > NEAR:
            bad.append("radius %.4f, ships.json says %.4f" % (radius, entry["radius"]))
        inside = np.zeros(len(mesh.vertices), dtype=bool)
        for b in entry["boxes"]:
            inside |= np.all((mesh.vertices >= np.array(b["min"]) - NEAR) & (mesh.vertices <= np.array(b["max"]) + NEAR), axis=1)
        if not inside.all():
            bad.append("%d points outside every box" % int((~inside).sum()))
        box_lo = np.min([b["min"] for b in entry["boxes"]], axis=0)
        box_hi = np.max([b["max"] for b in entry["boxes"]], axis=0)
        if not (np.allclose(box_lo, lo, atol=NEAR) and np.allclose(box_hi, hi, atol=NEAR)):
            bad.append("the boxes together do not span the bounds")
        if abs(lo[0] + hi[0]) > NEAR:
            bad.append("not centred across")
        for part in glb_read.read(path):
            want = colours.get(part["name"])
            got = "#%02x%02x%02x" % tuple(round(c * 255) for c in part["colour"])
            if want is None or want.lower() != got:
                bad.append("colour %s is %s, not %s" % (part["name"], got, want))
        print("%-10s %4d triangles  size %-28s radius %7.3f  boxes %d  closed %s  %s" % (
            name, triangles, np.round(hi - lo, 2).tolist(), radius, len(entry["boxes"]),
            "yes" if mesh.is_watertight else "no", "FAIL: " + "; ".join(bad) if bad else "ok"))
        failures += [name + ": " + b for b in bad]
    for f in failures:
        print("FAIL", f)
    sys.exit(1 if failures else 0)


main()
