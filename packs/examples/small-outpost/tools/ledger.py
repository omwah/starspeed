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

ARMADA = "Pocket Hearth, Space Armada Sampler (https://pocket-heart.itch.io/space-armada-sampler)"
ADVENTURER = "Dawn to Dusk Games, 3D Anime Female Adventurer (https://dawn-to-dusk-games.itch.io/3d-anime-female-adventurer)"
SURVIVAL = "Kenney, Survival Kit (https://kenney.nl/assets/survival-kit)"
IMPACT = "Kenney, Impact Sounds (https://kenney.nl/assets/impact-sounds)"
SCI_FI = "Kenney, Sci-Fi Sounds (https://kenney.nl/assets/sci-fi-sounds)"
# (path, generator, command, inputs, licence, comment), tried in order; `*` stands for anything.
FONTS = ("packs/examples/small-flight/tools/fonts.py", "python3 packs/examples/small-flight/tools/fonts.py", [])
RULES = [
    ("tools/space-armada/*", ARMADA, None, [], "CC0-1.0", "as its maker released it"),
    ("tools/survival-kit/*", SURVIVAL, None, [], "CC0-1.0", "as its maker released it"),
    ("audio/step.ogg", IMPACT, None, [], "CC0-1.0", "footstep_concrete_000.ogg, as its maker released it"),
    ("audio/knock.ogg", IMPACT, None, [], "CC0-1.0", "impactMetal_light_000.ogg, as its maker released it"),
    ("audio/latch.ogg", IMPACT, None, [], "CC0-1.0", "impactMetal_medium_000.ogg, as its maker released it"),
    ("audio/door.ogg", SCI_FI, None, [], "CC0-1.0", "doorOpen_000.ogg, as its maker released it"),
    ("audio/LICENSE-impact-sounds.txt", IMPACT, None, [], "CC0-1.0", None),
    ("audio/LICENSE-sci-fi-sounds.txt", SCI_FI, None, [], "CC0-1.0", None),
    ("pictures/title.png", "starspeed", "starspeed --data packs/examples/small-outpost --scene3d outpost "
     "--video title.png --shot-tick 250", [], "CC0-1.0", "the scene itself, made smaller"),
    ("pictures/hangar.png", "tools/room.py", "python3 tools/room.py", [], "CC0-1.0", None),
    ("pictures/bay.png", "tools/bay.py", "blender -b --factory-startup --python tools/bay.py",
     ["models/base_airlock.glb", "models/cargo_crate.glb", "models/repair_bot.glb"], "CC0-1.0", None),
    ("fonts/LICENSE-DejaVu.txt", "hand-written", None, [], "Bitstream-Vera", None),
    ("fonts/*.png", *FONTS, "Bitstream-Vera", None),
    ("fonts/*.json", *FONTS, "CC0-1.0", None),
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


# The sprites drawn from the models: the model, what was asked for, and what else they are made from.
RENDER = "starspeed-pack sprite render"
SPRITES = {
    "astronaut": ("models/astronaut.glb", "--clip Idle=stand --clip Walk=walk --once Wave=wave --ways s,e,n,w --down 12 "
                  "--scale 100 --fps 12 --feet", ["models/crew_moves.glb", "models/ships.json"]),
    "crate": ("models/cargo_crate.glb", "--name crate --still crate --turn 25 --down 12 --scale 55 --fps 12 --feet", []),
    "repair_bot": ("models/repair_bot.glb", "--clip Idle=rest --clip Work=work --turn 50 --down 12 --scale 100 --fps 12 "
                   "--feet", []),
}


def entry(path):
    if path == "models/officer.glb":
        return ("tools/officer.py", "blender -b --factory-startup --python tools/officer.py -- <download>/Model", [],
                "CC0-1.0", "made from " + ADVENTURER)
    if path.startswith("sprites/"):
        model, asked, beside = SPRITES[path[8:].rsplit(".", 1)[0]]
        return RENDER, " ".join([RENDER, model, asked]), [model] + beside, "CC0-1.0", None
    if path.startswith("models/") and path.endswith(".glb"):
        made_from = {"models/hammer.glb": ["tools/survival-kit/tool-hammer.glb", "tools/survival-kit/colormap.png"],
                     "models/crew_moves.glb": ["tools/space-armada/astronaut.glb"]}
        return ("tools/models.py", "python3 tools/models.py",
                made_from.get(path, ["tools/space-armada/" + path[7:]]), "CC0-1.0", None)
    for pattern, generator, command, inputs, licence, comment in RULES:
        if match(pattern, path):
            return generator, command, inputs, licence, comment
    return "hand-written", None, [], "CC0-1.0", None


def text():
    lines = ["# Every file of this pack, with what made it (\"hand-written\" for what no script made), its SHA-256 and its",
             "# licence. Written by tools/ledger.py; read by `starspeed-pack check packs/examples/small-outpost --provenance",
             "# packs/examples/small-outpost/ASSETS.toml`. The models are Pocket Hearth's, but for Kenney's hammer and",
             "# the officer, who is Dawn to Dusk Games', and the sounds are Kenney's, all CC0 1.0; the font atlases are drawn from the DejaVu typefaces.",
             "", "[ledger]", "version = 1", "allowed = %s" % json.dumps(ALLOWED), ""]
    for path in shipped():
        generator, command, inputs, licence, comment = entry(path)
        if comment:
            lines.append("# " + comment)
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
