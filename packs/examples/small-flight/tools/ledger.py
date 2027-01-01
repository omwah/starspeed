"""Writes ASSETS.toml: every file of the pack with what made it, its SHA-256 and its licence.

    python3 tools/ledger.py            # writes ASSETS.toml
    python3 tools/ledger.py --check    # exits 1 if ASSETS.toml is not what this would write

Run it last, after the other scripts, since it hashes what they wrote. The form is the one
`starspeed-pack check --provenance ASSETS.toml` reads. Standard library only.
"""
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LEDGER = "ASSETS.toml"
ALLOWED = ["CC0-1.0", "Bitstream-Vera"]

with open(os.path.join(HERE, "prompts.json"), encoding="utf-8") as f:
    PROMPTS = json.load(f)

GENERATED = "generated for this pack with an image-generation tool, then converted by tools/pictures.py"
# The painted pictures: the prompt each was generated from.
PAINTED = {
    "pictures/cockpit.png": "cockpit",
    "pictures/systems/haven.png": "depot",
}
PICTURES = "python3 tools/pictures.py <folder of the four generated pictures>"
IMPORT = "starspeed-pack sprite import"
IMPORT_COMMAND = "starspeed-pack sprite import sprites/warden.ase"
# (path, generator, command, inputs, licence), tried in order; `*` stands for anything.
RULES = [
    ("tools/palette.json", "tools/pictures.py", PICTURES, ["tools/prompts.json"], "CC0-1.0"),
    ("pictures/title.png", "tools/title.py", "blender --background --factory-startup --python tools/title.py",
     ["models/courier.glb", "models/raider.glb", "models/dart.glb", "models/missile.glb", "content/model_looks.json",
      "textures/panels.png", "textures/paint.png", "textures/chevron.png", "textures/claws.png", "textures/textures.json",
      "tools/palette.json"], "CC0-1.0"),
    ("pictures/room_*.png", "tools/room.py", PICTURES, ["tools/palette.json"], "CC0-1.0"),
    ("pictures/chart_table.png", "tools/chart_table.py", "python3 tools/chart_table.py", ["tools/palette.json"], "CC0-1.0"),
    ("pictures/berth.png", "tools/berth.py", "python3 tools/berth.py", ["tools/palette.json"], "CC0-1.0"),
    ("layouts/engine_room.json", "tools/room.py", PICTURES, [], "CC0-1.0"),
    ("sprites/*.ase", "tools/sprites.py", "python3 tools/sprites.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    # (The warden is brought in from her Aseprite file; the JSON keeps the mouth layer and "hit" written by hand.)
    ("sprites/warden.json", IMPORT, IMPORT_COMMAND, ["sprites/warden.ase"], "CC0-1.0"),
    ("sprites/warden.png", IMPORT, IMPORT_COMMAND, ["sprites/warden.ase"], "CC0-1.0"),
    ("pictures/suns/ashgate.png", "tools/suns.py", "blender --background --factory-startup --python tools/suns.py", [],
     "CC0-1.0"),
    ("tools/kenney/*.glb", "made by Kenney (www.kenney.nl) and published under CC0 1.0; see tools/kenney/LICENSE.txt", None, [],
     "CC0-1.0"),
    ("tools/kenney/LICENSE.txt", "hand-written", None, [], "CC0-1.0"),
    ("models/courier.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/craft_speederA.glb"], "CC0-1.0"),
    ("models/raider.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/craft_miner.glb"], "CC0-1.0"),
    ("models/dart.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/craft_racer.glb"], "CC0-1.0"),
    ("models/missile.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/ammo_rocketModern.glb"], "CC0-1.0"),
    ("models/buoy.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/buoy.glb"], "CC0-1.0"),
    ("models/depot.glb", "tools/models.py", "python3 tools/models.py", ["tools/kenney/satelliteDish_detailed.glb"],
     "CC0-1.0"),
    ("models/*", "tools/models.py", "python3 tools/models.py", [], "CC0-1.0"),
    ("textures/*.png", "tools/textures.py", "python3 tools/textures.py", [], "CC0-1.0"),
    ("content/hit_boxes.json", "tools/models.py", "python3 tools/models.py", [], "CC0-1.0"),
    ("fonts/LICENSE-DejaVu.txt", "hand-written", None, [], "Bitstream-Vera"),
    ("fonts/*.png", "tools/fonts.py", "python3 tools/fonts.py", [], "Bitstream-Vera"),
    ("fonts/*.json", "tools/fonts.py", "python3 tools/fonts.py", [], "CC0-1.0"),
]


def match(pattern, path):
    head, star, tail = pattern.partition("*")
    return path == pattern if not star else path.startswith(head) and path.endswith(tail)


def digest(path):
    with open(os.path.join(ROOT, path), "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def shipped():
    out = []
    for where, dirs, names in os.walk(ROOT):
        dirs.sort()
        for name in names:
            path = os.path.relpath(os.path.join(where, name), ROOT).replace(os.sep, "/")
            if path != LEDGER:
                out.append(path)
    return sorted(out)


def entry(path):
    """(generator, command, inputs, licence, comments) of a file."""
    if path in PAINTED:
        key = PAINTED[path]
        return (GENERATED, PICTURES, ["tools/prompts.json"], "CC0-1.0", ["prompt: " + PROMPTS[key]])
    for pattern, generator, command, inputs, licence in RULES:
        if match(pattern, path):
            return generator, command, inputs, licence, []
    return "hand-written", None, [], "CC0-1.0", []


def text():
    lines = ["# Every file of this pack, with what made it (\"hand-written\" for what no script made), its SHA-256 and its",
             "# licence. Written by tools/ledger.py; read by `starspeed-pack check packs/examples/small-flight --provenance",
             "# packs/examples/small-flight/ASSETS.toml`.",
             "#",
             "# The two painted pictures were generated for this pack with an image-generation tool, each from the prompt",
             "# written above its files below and kept in tools/prompts.json. The originals are not shipped (they are far",
             "# larger than the pack); tools/pictures.py converts them to the 640 by 360 (and 320 by 180) palette pictures",
             "# the pack holds. They are released under CC0-1.0 with the rest of the pack.",
             "", "[ledger]", "version = 1", "allowed = %s" % json.dumps(ALLOWED), ""]
    for path in shipped():
        generator, command, inputs, licence, comments = entry(path)
        lines += ["# " + c for c in comments]
        lines += ["[[file]]", "path = %s" % json.dumps(path), "generator = %s" % json.dumps(generator)]
        if command:
            lines.append("command = %s" % json.dumps(command))
        if inputs:
            lines.append("inputs = %s" % json.dumps(inputs))
        lines += ["sha256 = %s" % json.dumps(digest(path)), "licence = %s" % json.dumps(licence), ""]
    return "\n".join(lines)


def main():
    path = os.path.join(ROOT, LEDGER)
    want = text()
    if "--check" in sys.argv:
        have = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        if have != want:
            print(LEDGER + " is not what ledger.py writes")
            sys.exit(1)
        print(LEDGER + " is as written")
        return
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(want)
    print("wrote", LEDGER, "with", want.count("[[file]]"), "files")


if __name__ == "__main__":
    main()
