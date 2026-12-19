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

PALETTE = ["tools/palette.py"]
# (path, generator, command, inputs, licence, comment), tried in order; `*` stands for anything.
RULES = [
    ("pictures/*", "tools/backdrops.py", "python3 tools/backdrops.py", PALETTE + ["tools/layout.py"], "CC0-1.0", None),
    ("sprites/captain.*", "tools/figures.py", "python3 tools/figures.py", PALETTE, "CC0-1.0", None),
    ("sprites/maren.*", "tools/figures.py", "python3 tools/figures.py", PALETTE, "CC0-1.0", None),
    ("sprites/harbourmaster.ase", "tools/figures.py", "python3 tools/figures.py", PALETTE, "CC0-1.0", None),
    ("sprites/*", "tools/props.py", "python3 tools/props.py", PALETTE, "CC0-1.0", None),
    ("rooms/*.tmj", "tools/tiled_rooms.py", "python3 tools/tiled_rooms.py", ["tools/layout.py"], "CC0-1.0", None),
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
             "# packs/examples/small-rooms/ASSETS.toml`. Every picture, sprite and sound was drawn or made by the scripts",
             "# in tools/ for this pack; the font atlases are drawn from the DejaVu typefaces.",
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
