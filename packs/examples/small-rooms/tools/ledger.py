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

SHEETS = ("tools/sheets.py", "python3 tools/sheets.py <renders>", ["tools/render/render.py", "tools/render/people.py",
          "tools/render/workshop.py", "tools/render/quay.py", "tools/render/view.py"], "CC0-1.0")
BACKDROPS = ("tools/backdrops.py", "python3 tools/backdrops.py <renders>", ["tools/palette.py", "tools/render/render.py",
             "tools/render/quay.py", "tools/render/overview.py", "tools/render/view.py"], "CC0-1.0")
KENNEY = "rendered from Kenney's CC0 kits (kenney.nl), which LICENSE lists, and shapes of the scripts' own"
# (path, generator, command, inputs, licence, comment), tried in order; `*` stands for anything.
RULES = [
    ("pictures/quay.png", "starspeed-pack room import", "starspeed-pack room import rooms/quay.tmj",
     ["rooms/quay.tmj", "rooms/tiles/quay.png"], "CC0-1.0", "the backdrop, drawn from the map's tiles"),
    ("pictures/chandlery.png", "starspeed-pack room import", "starspeed-pack room import rooms/chandlery.tmj",
     ["rooms/chandlery.tmj", "rooms/tiles/chandlery.png"], "CC0-1.0", "the backdrop, drawn from the map's tiles"),
    ("pictures/workshop.png", "starspeed-pack room import", "starspeed-pack room import rooms/workshop.tmj",
     ["rooms/workshop.tmj", "rooms/tiles/chandlery.png", "rooms/tiles/workshop.png"], "CC0-1.0",
     "the backdrop, drawn from the map's tiles"),
    ("pictures/*", *BACKDROPS, KENNEY),
    ("sprites/*.json", *SHEETS, None),
    ("sprites/*", *SHEETS, KENNEY),
    ("rooms/tiles/*.tsj", *SHEETS, None),
    ("rooms/tiles/*", *SHEETS, KENNEY),
    ("tools/palette.json", *BACKDROPS, None),
    ("tools/pieces.json", *SHEETS, None),
    ("rooms/*.tmj", "tools/tiled_rooms.py", "python3 tools/tiled_rooms.py", ["tools/pieces.json"], "CC0-1.0", None),
    ("rooms/quay.json", "starspeed-pack room import", "starspeed-pack room import rooms/quay.tmj",
     ["rooms/quay.tmj"], "CC0-1.0", None),
    ("rooms/chandlery.json", "starspeed-pack room import", "starspeed-pack room import rooms/chandlery.tmj",
     ["rooms/chandlery.tmj"], "CC0-1.0",
     "the states of the tide clock and of Maren were written once by hand; each import keeps them"),
    ("rooms/workshop.json", "starspeed-pack room import", "starspeed-pack room import rooms/workshop.tmj",
     ["rooms/workshop.tmj"], "CC0-1.0",
     "the states of the signal lantern and of the fire were written once by hand; each import keeps them"),
    ("audio/*.wav", "tools/sounds.py", "python3 tools/sounds.py", [], "CC0-1.0", None),
    ("fonts/LICENSE-DejaVu.txt", "hand-written", None, [], "Bitstream-Vera", None),
    ("fonts/*.png", "tools/fonts.py", "python3 tools/fonts.py", [], "Bitstream-Vera", None),
    ("fonts/*.json", "tools/fonts.py", "python3 tools/fonts.py", [], "CC0-1.0", None),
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
    for pattern, generator, command, inputs, licence, comment in RULES:
        if match(pattern, path):
            return generator, command, inputs, licence, comment
    return "hand-written", None, [], "CC0-1.0", None


def text():
    lines = ["# Every file of this pack, with what made it (\"hand-written\" for what no script made), its SHA-256 and its",
             "# licence. Written by tools/ledger.py; read by `starspeed-pack check packs/examples/small-rooms --provenance",
             "# packs/examples/small-rooms/ASSETS.toml`. The rooms' tiles, their sprites and the menus' pictures are rendered from",
             "# Kenney's CC0 kits (kenney.nl; LICENSE lists them) by the scripts in tools/; every other picture and sound",
             "# was made by the scripts in tools/ for this pack; the font atlases are drawn from the DejaVu typefaces.",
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
