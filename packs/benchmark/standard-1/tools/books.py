"""The set's two lists of its files: ASSETS.toml (what made each, and its licence) and SET.json (the hash of every file)."""

import hashlib
import json
import os
import sys

# The files of The Long Ebb the set is made from (all CC0-1.0 in its own ASSETS.toml), as they were when it was made.
_HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(_HERE, "sources.json"), encoding="utf-8") as _f:
    SOURCES = json.load(_f)

VERSION, FROZEN = 1, False
SKIP = ("SET.json",)
EBB_MODELS = ("tug", "hammer", "kite", "skiff")


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def check_sources(ebb, set_):
    for name, was in sorted(SOURCES.items()):
        path = os.path.join(ebb, name)
        if not os.path.exists(path):
            sys.exit("derive: The Long Ebb has no " + name)
        if sha(path) != was:
            print("derive: %s has changed since the set was made: what is made from it will be another picture" % name,
                  file=sys.stderr)


def files(set_):
    out = []
    for folder, folders, names in os.walk(set_):
        folders[:] = sorted(f for f in folders if f != "__pycache__")
        for name in names:
            path = os.path.relpath(os.path.join(folder, name), set_).replace(os.sep, "/")
            if path not in SKIP:
                out.append(path)
    return sorted(out)


ROBOT = """# "RobotExpressive": model by Tomás Laulhé (Quaternius), changed by Don McCurdy; CC0-1.0, as its README there says.
# source: https://raw.githubusercontent.com/mrdoob/three.js/dev/examples/models/gltf/RobotExpressive/RobotExpressive.glb
# downloaded: 2026-12-23, unchanged
"""


def _made(path):
    """(comment, generator, part of derive.py, inputs, seed) of a file of the ledger."""
    kind, _, name = path.partition("/")
    stem = name.rsplit(".", 1)[0]
    if path == "sources/robot.glb":
        return ROBOT, "downloaded", None, [], None
    if kind == "fonts" and name.endswith(".png"):
        return "# source: games/long_ebb/%s, unchanged (drawn there by tools/font.py)\n" % path, "copied from The Long Ebb", None, [], None
    if path == "recordings/swarm_flight.input":
        return "", "hand-written", None, [], None
    if kind == "models" and name.endswith(".glb"):
        if stem in EBB_MODELS:
            return "# source: games/long_ebb/models/%s\n" % name, "tools/ships.py", "ships", ["tools/mesh.py"], None
        if stem.startswith("ark_"):
            return "# source: games/long_ebb/models/ark.glb\n", "tools/ark.py", "ladder", \
                ["tools/light.py", "tools/mesh.py", "tools/rays.py", "tools/heavens.py"], 20261223
        if stem in ("sky", "world"):
            return "", "tools/heavens.py", "sky", ["tools/mesh.py"], None
        return "", "tools/ships.py", "ships", ["tools/mesh.py"], None
    if kind == "pictures" and name.endswith(".png"):
        if stem == "hall":
            return "", "tools/room.py", "room", ["tools/mesh.py", "tools/rays.py", "tools/png.py"], None
        if stem == "hit_effects":
            return "", "tools/effects.py", "effects", ["tools/png.py"], None
        return "# source: games/long_ebb/pictures (cockpit.png and its sheets)\n", "tools/cockpit.py", "cockpit", ["tools/png.py"], None
    if kind == "sprites" and name.endswith(".png"):
        if stem in ("warden", "orrow", "sesh", "vellid"):
            return "# source: games/long_ebb/sprites/%s\n" % name, "tools/room.py", "room", ["tools/png.py"], None
        if stem in ("porter", "steward", "courier"):
            return "# The robot of sources/robot.glb (Tomás Laulhé, CC0-1.0), painted.\n", "tools/room.py", "room", \
                ["tools/robot.py", "tools/mesh.py", "tools/rays.py", "tools/png.py", "sources/robot.glb"], None
        return "", "tools/room.py", "room", ["tools/mesh.py", "tools/rays.py", "tools/png.py"], None
    if kind in ("sprites", "rooms"):
        return "", "tools/room.py", "room", [], None
    if kind == "models" or path == "tools/steps.json":
        return "", "tools/derive.py", "ships", ["tools/steps.json"] if kind == "models" else [], None
    if path in ("layouts/cockpit.json", "content/cockpit.json"):
        return "# source: games/long_ebb/%s\n" % path, "tools/cockpit.py", "cockpit", [], None
    if path == "pictures/hit_effects.cuts.json":
        return "", "tools/effects.py", "effects", [], None
    if path == "fonts/body.json" or kind == "rules":
        return "# begun from: games/long_ebb/%s\n" % path, "hand-written", None, [], None
    return "", "hand-written", None, [], None


def write(set_, ebb):
    rows = ["# The set's files, with what made each file, its SHA-256 and its licence. Written by tools/derive.py.",
            "", "[ledger]", "version = 1", 'allowed = ["CC0-1.0"]', ""]
    for path in files(set_):
        if path == "ASSETS.toml":
            continue
        note, generator, part, inputs, seed = _made(path)
        rows.append(note + "[[file]]")
        rows.append('path = "%s"' % path)
        rows.append('generator = "%s"' % generator)
        if part:
            rows.append('command = "python3 tools/derive.py %s"' % part)
        if inputs:
            rows.append("inputs = [%s]" % ", ".join('"%s"' % i for i in inputs))
        if seed is not None:
            rows.append("seed = %d" % seed)
        rows += ['sha256 = "%s"' % sha(os.path.join(set_, path)), 'licence = "CC0-1.0"', ""]
    with open(os.path.join(set_, "ASSETS.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(rows))
    listed = {path: sha(os.path.join(set_, path)) for path in files(set_)}
    with open(os.path.join(set_, "SET.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"format": 1, "set": "standard", "version": VERSION, "frozen": FROZEN, "files": listed}, f, indent=1)
        f.write("\n")
