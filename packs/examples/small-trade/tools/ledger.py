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
    "pictures/title.png": "title",
    "scenes/2d/ending_picture.png": "ending",
    "pictures/systems/quay.png": "station",
    "scenes/2d/quay.png": "station",
    "pictures/systems/wick.png": "moon",
    "scenes/2d/wick.png": "moon",
    "pictures/systems/lantern.png": "lantern",
    "pictures/systems/tallow.png": "tallow",
    "pictures/systems/ember.png": "ember",
    "pictures/chart_table.png": "navmap",
}
# (path, generator, command, inputs, licence), tried in order; `*` stands for anything.
RULES = [
    ("tools/palette.json", "tools/pictures.py", "python3 tools/pictures.py <folder of the eight generated pictures>",
     ["tools/prompts.json"], "CC0-1.0"),
    ("pictures/ending.png", "tools/art.py", "python3 tools/art.py", ["tools/palette.json"], "CC0-1.0"),
    ("pictures/frame.png", "tools/art.py", "python3 tools/art.py", ["tools/palette.json"], "CC0-1.0"),
    ("pictures/trade_*.png", "tools/art.py", "python3 tools/art.py", ["tools/palette.json"], "CC0-1.0"),
    ("pictures/talk_buttons.png", "tools/art.py", "python3 tools/art.py", ["tools/palette.json"], "CC0-1.0"),
    ("scenes/2d/quayfolk.json", "tools/speakers.py", "python3 tools/speakers.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    ("scenes/2d/wickers.json", "tools/speakers.py", "python3 tools/speakers.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    ("sprites/quayfolk.*", "tools/speakers.py", "python3 tools/speakers.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    ("sprites/wickers.*", "tools/speakers.py", "python3 tools/speakers.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    ("pictures/lamp_hall.png", "tools/room_art.py", "python3 tools/room_art.py", ["tools/palette.json"], "CC0-1.0"),
    ("pictures/store_room.png", "tools/room_art.py", "python3 tools/room_art.py", ["tools/palette.json"], "CC0-1.0"),
    ("rooms/store_room.tmj", "tools/tiled_rooms.py", "python3 tools/tiled_rooms.py", [], "CC0-1.0"),
    ("rooms/store_room.json", "starspeed-pack room import", "starspeed-pack room import rooms/store_room.tmj",
     ["rooms/store_room.tmj"], "CC0-1.0"),
    ("sprites/lamp_wheel.*", "tools/room_art.py", "python3 tools/room_art.py", ["tools/soft.py", "tools/palette.py"], "CC0-1.0"),
    ("sprites/captain.*", "tools/actor_art.py", "python3 tools/actor_art.py", ["tools/soft.py"], "CC0-1.0"),
    ("sprites/keeper.*", "tools/actor_art.py", "python3 tools/actor_art.py", ["tools/soft.py"], "CC0-1.0"),
    ("fonts/LICENSE-DejaVu.txt", "hand-written", None, [], "Bitstream-Vera"),
    ("fonts/*.png", "tools/fonts.py", "python3 tools/fonts.py", [], "Bitstream-Vera"),
    ("fonts/*.json", "tools/fonts.py", "python3 tools/fonts.py", [], "CC0-1.0"),
    ("audio/*.wav", "tools/sounds.py", "python3 tools/sounds.py", [], "CC0-1.0"),
    ("layouts/talk.json", "tools/talk_layout.py", "python3 tools/talk_layout.py", [], "CC0-1.0"),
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
        return (GENERATED, "python3 tools/pictures.py <folder of the eight generated pictures>", ["tools/prompts.json"],
                "CC0-1.0", ["prompt: " + PROMPTS[key]])
    for pattern, generator, command, inputs, licence in RULES:
        if match(pattern, path):
            return generator, command, inputs, licence, []
    if path.endswith(".py"):
        return "hand-written", None, [], "CC0-1.0", []
    return "hand-written", None, [], "CC0-1.0", []


def text():
    lines = ["# Every file of this pack, with what made it (\"hand-written\" for what no script made), its SHA-256 and its",
             "# licence. Written by tools/ledger.py; read by `starspeed-pack check packs/examples/small-trade --provenance",
             "# packs/examples/small-trade/ASSETS.toml`.",
             "#",
             "# The eight painted pictures were generated for this pack with an image-generation tool, each from the prompt",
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
