"""Writes ASSETS.toml: the provenance of the game's art and audio, with the hash of each file.

    python3 tools/assets_ledger.py            # writes ASSETS.toml
    python3 tools/assets_ledger.py --check    # exits 1 if ASSETS.toml is not what this would write

The ledger lists the pictures, scenes, font atlases, models, sounds and music, and nothing else: which files
those are is defined once, in tools/art_and_audio.toml (read through tools/art_and_audio.py). Tests, tools,
documents, layouts, rules, words, scripts, tables and the C++ module are not in it, so editing one of them
leaves it as it was. The form is the one `starspeed-pack check --provenance` reads
(docs/modding/experimental/pack-tool.md), but that command asks for every file of a pack to be listed: for
this game the check is `python3 tools/check_ledger.py` and the unit test in tests/long_ebb_pack_test.cpp,
which ask for every art and audio file.

Each entry is taken from the area ledgers (ledger/*.toml) with the hash of the file as it is now: the
script that made it, the command that makes it again, the files that command reads, its seed and its
licence. An art or audio file that no area ledger lists is an error (run the area's ledger script). `author`
of a hand-written entry stays in its area ledger: the provenance form has no place for it. The `recordings` of an
entry (the CC0 field recordings a sound layers, with their authors) are written as `# recording:` comments over
its `[[file]]`, since the form refuses any other key and a comment carries the credit. Standard library
only (Python 3.11 or later).
"""

import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)  # (python3 -I leaves the script's own directory out)
import art_and_audio  # noqa: E402

ROOT = os.path.dirname(HERE)
LEDGER = "ASSETS.toml"
ALLOWED = ["CC0-1.0", "MIT"]  # (MIT: the General MIDI bank, music/ebb.sf2, and the recordings on its samples; see LICENSE)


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


def text():
    areas = area_entries()
    lines = ["# The art and the audio of this game, with the script that made each (or \"hand-written\"), its SHA-256 and its licence.",
             "# Only those files: tools/art_and_audio.toml says which. Written by tools/assets_ledger.py from ledger/*.toml;",
             "# checked by tools/check_ledger.py and by the unit test in tests/long_ebb_pack_test.cpp.",
             "", "[ledger]", "version = 1", "allowed = %s" % json.dumps(ALLOWED), ""]
    for path in art_and_audio.files(ROOT):
        if path not in areas:
            raise SystemExit("%s: art or audio that no ledger/*.toml lists: run its area's ledger script" % path)
        entry = areas[path]
        generator, command, inputs = entry["generator"], entry.get("command"), entry.get("inputs", [])
        seed, licence = entry.get("seed"), entry["licence"]
        # (The recordings a file layers, credited as comments: the provenance form refuses any key of its own.)
        lines += ["# recording: %s" % credit for credit in entry.get("recordings", [])]
        lines += ["# origin: %s" % origin for origin in entry.get("origin", [])]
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
