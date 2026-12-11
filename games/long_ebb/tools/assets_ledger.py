"""Writes ASSETS.toml: every file the game ships, with its hash, its licence and what made it.

    python3 tools/assets_ledger.py            # writes ASSETS.toml
    python3 tools/assets_ledger.py --check    # exits 1 if ASSETS.toml is not what this would write

The form is the one `starspeed-pack check --provenance` reads (docs/modding/experimental/pack-tool.md), which
lists every file under the game's directory but the ledger itself. The files the four area ledgers
(ledger/*.toml) list are taken from them, with the hash of the file as it is now; every other file is given
its generator and licence by the rules in RULES below. The words in the content are dedicated to the public
domain (CC0-1.0); program code (the C++ module, its tests and the Python scripts) has the repository's licence
(MIT). `author` of a hand-written entry stays in its area ledger: the provenance form has no place for it.
Files that tools write and that are not shipped (`__pycache__`, `tools/build`) are left out. Standard
library only (Python 3.11 or later).
"""

import fnmatch
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LEDGER = "ASSETS.toml"
SKIP_DIRS = set()

# (pattern, generator, command, inputs, licence), tried in order. A pattern is matched against the
# path in the game's directory, with `*` standing for anything, `/` included.
RULES = [
    ("ledger/models.toml", "tools/models_ledger.py", "python3 tools/models_ledger.py", [], "CC0-1.0"),
    ("ledger/pictures.toml", "tools/pictures_ledger.py", "python3 tools/pictures_ledger.py", [], "CC0-1.0"),
    ("ledger/audio.toml", "tools/check_ledger_audio.py", "python3 tools/check_ledger_audio.py --update", [], "CC0-1.0"),
    ("cues.json", "tools/cues_merge.py", "python3 tools/cues_merge.py", ["tools/cues.fragment.json"], "CC0-1.0"),
    ("tools/ships_colours.json", "tools/colours.py", "python3 tools/colours.py", ["tools/palette.json"], "CC0-1.0"),
    ("log_words.lua", "tools/log_words.py", "python3 tools/log_words.py", ["words/screens.json", "clusters/1.json"], "CC0-1.0"),
    ("layouts/trade.json", "tools/layouts.py", "python3 tools/layouts.py", [], "CC0-1.0"),
    ("layouts/engine_room.json", "tools/layouts.py", "python3 tools/layouts.py", [], "CC0-1.0"),
    ("layouts/system_view.json", "tools/layouts.py", "python3 tools/layouts.py", [], "CC0-1.0"),
    ("layouts/cockpit.json", "tools/layouts.py", "python3 tools/layouts.py", [], "CC0-1.0"),
    ("tools/scenery_next.json", "tools/bodies3d.py", "python3 tools/bodies3d.py .", [], "CC0-1.0"),
    ("models/ships.json", "tools/fight_tables.py", "python3 tools/fight_tables.py",
     ["content/ships.json", "tools/ark.py", "tools/ark_mk2.py", "tools/stations.py"], "CC0-1.0"),
    ("models/fleet.*.json", "tools/fight_tables.py", "python3 tools/fight_tables.py", ["content/ships.json"], "CC0-1.0"),
    ("content/hit_boxes.json", "tools/fight_tables.py", "python3 tools/fight_tables.py", ["content/ships.json"], "CC0-1.0"),
    ("*.py", "hand-written", None, [], "MIT"),
    ("*.cpp", "hand-written", None, [], "MIT"),
    ("*.h", "hand-written", None, [], "MIT"),
    ("*", "hand-written", None, [], "CC0-1.0"),
]
ALLOWED = ["CC0-1.0", "MIT"]


def digest(path):
    with open(os.path.join(ROOT, path), "rb") as f:
        data = f.read()
    if data.startswith(b"version https://git-lfs"):
        sys.exit("%s is a Git LFS pointer: run `git lfs pull` first" % path)
    return hashlib.sha256(data).hexdigest()


def area_entries():
    """The entries of ledger/*.toml by path."""
    found = {}
    directory = os.path.join(ROOT, "ledger")
    for name in sorted(os.listdir(directory)):
        if not name.endswith(".toml"):
            continue
        with open(os.path.join(directory, name), "rb") as f:
            for entry in tomllib.load(f).get("file", []):
                if entry["path"] in found:
                    raise SystemExit("%s: %s is in two ledgers" % (name, entry["path"]))
                found[entry["path"]] = entry
    return found


def shipped():
    out = []
    for where, dirs, names in os.walk(ROOT):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
        for name in sorted(names):
            path = os.path.relpath(os.path.join(where, name), ROOT).replace(os.sep, "/")
            if path != LEDGER:
                out.append(path)
    return sorted(out)


def rule_for(path):
    for pattern, generator, command, inputs, licence in RULES:
        if fnmatch.fnmatchcase(path, pattern):
            return generator, command, inputs, licence
    raise SystemExit(path + ": no rule")


def text():
    areas = area_entries()
    lines = ["# Every file of this game, with the script that made it (or \"hand-written\"), its SHA-256 and its licence.",
             "# Written by tools/assets_ledger.py from ledger/*.toml and the rules in that script; read by",
             "# `starspeed-pack check games/long_ebb --provenance games/long_ebb/ASSETS.toml`.",
             "", "[ledger]", "version = 1", "allowed = %s" % json.dumps(ALLOWED), ""]
    for path in shipped():
        if path in areas:
            entry = areas[path]
            generator, command, inputs = entry["generator"], entry.get("command"), entry.get("inputs", [])
            seed, licence = entry.get("seed"), entry["licence"]
        else:
            generator, command, inputs, licence = rule_for(path)
            seed = None
        lines += ["[[file]]", "path = %s" % json.dumps(path), "generator = %s" % json.dumps(generator)]
        if command:
            lines.append("command = %s" % json.dumps(command))
        if inputs:
            lines.append("inputs = %s" % json.dumps(inputs))
        if seed is not None:
            lines.append("seed = %d" % seed)
        lines += ["sha256 = %s" % json.dumps(digest(path)), "licence = %s" % json.dumps(licence), ""]
    return "\n".join(lines)


def main():
    path = os.path.join(ROOT, LEDGER)
    want = text()
    if "--check" in sys.argv:
        have = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        if have != want:
            print(LEDGER + " is not what assets_ledger.py writes")
            sys.exit(1)
        print(LEDGER + " is as written")
        return
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(want)
    print("wrote", LEDGER, "with", want.count("[[file]]"), "files")


if __name__ == "__main__":
    main()
