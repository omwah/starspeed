#!/usr/bin/env python3
"""Checks the ledger of the sounds and the music, ledger/audio.toml.

    python3 tools/check_ledger_audio.py [--update]

Fails if a listed file is missing or its SHA-256 is not the ledger's, if a file in audio/
or music/ is not listed, if a generator or an input named is missing, or if
cues.json names a file that is not there. `--update` writes the files' present hashes into
the ledger first. Standard library only.
"""
import hashlib
import json
import os
import re
import sys

sys.dont_write_bytecode = True
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
LEDGER = os.path.join(ROOT, "ledger", "audio.toml")
DIRECTORIES = ("audio", "music")
CUES = os.path.join(ROOT, "cues.json")
# (The General MIDI bank is cut down from MuseScore's MS Basic and keeps its MIT licence, and so do the
# composed pieces' recordings, played on that bank's samples: see LICENSE.)
LICENCES = {"music/ebb.sf2": "MIT", "audio/title_gm.ogg": "MIT", "audio/talk_vellid_gm.ogg": "MIT",
            "audio/talk_orrow_gm.ogg": "MIT", "audio/talk_sesh_gm.ogg": "MIT", "audio/talk_warden_gm.ogg": "MIT",
            "audio/ending_wintering_gm.ogg": "MIT", "audio/ending_cast_off_gm.ogg": "MIT",
            "audio/ending_fair_wind_gm.ogg": "MIT", "audio/flight_early_gm.ogg": "MIT",
            "audio/flight_middle_gm.ogg": "MIT", "audio/flight_late_gm.ogg": "MIT",
            "audio/fight_early_gm.ogg": "MIT", "audio/fight_middle_gm.ogg": "MIT",
            "audio/fight_late_gm.ogg": "MIT"}


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def update():
    """Writes each listed file's present hash after its path."""
    with open(LEDGER, encoding="utf-8") as f:
        lines = f.read().split("\n")
    path = None
    for index, line in enumerate(lines):
        named = re.match(r'path = "([^"]+)"', line)
        if named:
            path = named.group(1)
        elif line.startswith("sha256 = ") and path:
            lines[index] = f'sha256 = "{sha256(os.path.join(ROOT, path))}"'
    with open(LEDGER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))


def main(argv):
    if "--update" in argv:
        update()
    with open(LEDGER, "rb") as f:
        entries = tomllib.load(f)["file"]
    faults = []
    listed = set()
    for entry in entries:
        path = entry["path"]
        listed.add(path)
        whole = os.path.join(ROOT, path)
        if entry.get("licence") != LICENCES.get(path, "CC0-1.0"):
            faults.append(f"{path}: its licence is not {LICENCES.get(path, 'CC0-1.0')}")
        for needed in [entry["generator"]] + entry.get("inputs", []):
            if not os.path.isfile(os.path.join(ROOT, needed)):
                faults.append(f"{path}: {needed} is missing")
        if not os.path.isfile(whole):
            faults.append(f"{path}: is missing")
        elif sha256(whole) != entry["sha256"]:
            faults.append(f"{path}: its hash is not the ledger's")
    for directory in DIRECTORIES:
        for base, _, names in os.walk(os.path.join(ROOT, directory)):
            for name in names:
                path = os.path.relpath(os.path.join(base, name), ROOT).replace(os.sep, "/")
                if path not in listed:
                    faults.append(f"{path}: is not in the ledger")
    with open(CUES, encoding="utf-8") as f:
        cues = json.load(f)
    named = [cues["soundfont"]]
    for name, cue in cues["cues"].items():
        for source in cue["sources"]:
            if "driver" not in source:
                named.append(source.get("recording") or source.get("midi") or source.get("mt32"))
    for name in cues["numbers"].values():
        if name not in cues["cues"]:
            faults.append(f"cues: a number names {name}, which is no cue")
    for path in named:
        if path not in listed:
            faults.append(f"cues: {path} is not a listed file")
    for fault in faults:
        print("FAULT: " + fault, file=sys.stderr)
    if not faults:
        print(f"{len(entries)} files: all as the ledger has them")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
