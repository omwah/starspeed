"""Checks the ledgers: every listed file has the hash written, and nothing is unlisted.

    python3 tools/check_ledger.py [area ... | assets]

With no arguments every ledger/*.toml and ASSETS.toml are checked. A ledger may name `directories`: every
file under one of them must be listed in it. `assets` checks ASSETS.toml, the provenance ledger: every art
and audio file (tools/art_and_audio.toml says which) is listed once with the hash it has, and a listed file
is there, is art or audio, and has a generator and an allowed licence. Files that are not art or audio
(tests, tools, documents, layouts, rules, words) are not in it and are not looked at. Standard library
only. Exits 1 on any failure.
"""

import hashlib
import os
import sys

sys.dont_write_bytecode = True
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import art_and_audio  # noqa: E402

PROVENANCE = "ASSETS.toml"
NEEDED = ("path", "generator", "command", "inputs", "sha256", "licence")
# The files under a licence other than CC0 1.0 (see LICENSE): the General MIDI bank, cut down from
# MuseScore's MS Basic, keeps that bank's MIT licence, and so do the composed pieces' recordings, which
# are played on MS Basic's samples.
LICENCES = {"music/ebb.sf2": "MIT", "audio/title_gm.ogg": "MIT", "audio/talk_vellid_gm.ogg": "MIT",
            "audio/talk_orrow_gm.ogg": "MIT", "audio/talk_sesh_gm.ogg": "MIT", "audio/talk_warden_gm.ogg": "MIT",
            "audio/ending_wintering_gm.ogg": "MIT", "audio/ending_cast_off_gm.ogg": "MIT",
            "audio/ending_fair_wind_gm.ogg": "MIT", "audio/flight_early_gm.ogg": "MIT",
            "audio/flight_middle_gm.ogg": "MIT", "audio/flight_late_gm.ogg": "MIT",
            "audio/fight_early_gm.ogg": "MIT", "audio/fight_middle_gm.ogg": "MIT",
            "audio/fight_late_gm.ogg": "MIT"}


def check(area):
    problems = []
    with open(os.path.join(ROOT, "ledger", area + ".toml"), "rb") as f:
        ledger = tomllib.load(f)
    listed = set()
    for entry in ledger.get("file", []):
        missing = [k for k in NEEDED if k not in entry]
        if missing:
            problems.append("%s: no %s" % (entry.get("path", "?"), ", ".join(missing)))
            continue
        path = entry["path"]
        if path in listed:
            problems.append(path + ": listed twice")
        listed.add(path)
        full = os.path.join(ROOT, path)
        if not os.path.isfile(full):
            problems.append(path + ": missing")
            continue
        with open(full, "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() != entry["sha256"]:
                problems.append(path + ": hash differs")
        # (a file written by hand has no script: its generator is "hand-written", and it names its author)
        by_hand = entry["generator"] == "hand-written"
        if by_hand and not entry.get("author"):
            problems.append(path + ": written by hand, with no author")
        for needed in ([] if by_hand else [entry["generator"]]) + list(entry["inputs"]):
            if not os.path.isfile(os.path.join(ROOT, needed)):
                problems.append("%s: needs %s, which is missing" % (path, needed))
        if entry["licence"] != LICENCES.get(path, "CC0-1.0"):
            problems.append("%s: licence is not %s" % (path, LICENCES.get(path, "CC0-1.0")))
    for directory in ledger.get("directories", []):
        for where, _, names in os.walk(os.path.join(ROOT, directory)):
            for name in names:
                path = os.path.relpath(os.path.join(where, name), ROOT).replace(os.sep, "/")
                if path not in listed:
                    problems.append(path + ": not listed")
    print("%s: %d files, %s" % (area, len(listed), "ok" if not problems else "%d problems" % len(problems)))
    return [area + ": " + p for p in problems]


def check_assets():
    """ASSETS.toml against the art and audio files that are there now."""
    problems = []
    with open(os.path.join(ROOT, PROVENANCE), "rb") as f:
        ledger = tomllib.load(f)
    allowed = ledger.get("ledger", {}).get("allowed", [])
    table = art_and_audio.rules()
    listed = {}
    for entry in ledger.get("file", []):
        path = entry.get("path", "?")
        if path in listed:
            problems.append(path + ": listed twice")
        listed[path] = entry
        if not art_and_audio.is_art_or_audio(path, table):
            problems.append(path + ": listed, and is not art or audio")
        full = os.path.join(ROOT, path)
        if not os.path.isfile(full):
            problems.append(path + ": listed, and not there")
        else:
            with open(full, "rb") as f:
                if hashlib.sha256(f.read()).hexdigest() != entry.get("sha256"):
                    problems.append(path + ": hash differs from the ledger")
        if not entry.get("generator"):
            problems.append(path + ": says nothing of what made it")
        if entry.get("licence") not in allowed:
            problems.append(path + ": licence is not one the ledger allows")
        elif entry.get("licence") != LICENCES.get(path, "CC0-1.0"):
            problems.append("%s: licence is not %s" % (path, LICENCES.get(path, "CC0-1.0")))
    for path in art_and_audio.files(ROOT):
        if path not in listed:
            problems.append(path + ": art or audio, and not listed")
    print("%s: %d files, %s" % (PROVENANCE, len(listed), "ok" if not problems else "%d problems" % len(problems)))
    return ["%s: %s" % (PROVENANCE, p) for p in problems]


def main():
    areas = sys.argv[1:] or sorted(n[:-5] for n in os.listdir(os.path.join(ROOT, "ledger")) if n.endswith(".toml")) + ["assets"]
    problems = []
    for area in areas:
        problems += check_assets() if area == "assets" else check(area)
    for p in problems:
        print("FAIL", p)
    sys.exit(1 if problems else 0)


main()
