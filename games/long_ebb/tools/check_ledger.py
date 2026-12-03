"""Checks the ledgers: every listed file has the hash written, and nothing is unlisted.

    python3 tools/check_ledger.py [area ...]

With no areas every ledger/*.toml is checked. A ledger may name `directories`: every file under
one of them must be listed in it. Standard library only. Exits 1 on any failure.
"""

import hashlib
import os
import sys

sys.dont_write_bytecode = True
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NEEDED = ("path", "generator", "command", "inputs", "sha256", "licence")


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
        if entry["licence"] != "CC0-1.0":
            problems.append(path + ": licence is not CC0-1.0")
    for directory in ledger.get("directories", []):
        for where, _, names in os.walk(os.path.join(ROOT, directory)):
            for name in names:
                path = os.path.relpath(os.path.join(where, name), ROOT).replace(os.sep, "/")
                if path not in listed:
                    problems.append(path + ": not listed")
    print("%s: %d files, %s" % (area, len(listed), "ok" if not problems else "%d problems" % len(problems)))
    return [area + ": " + p for p in problems]


def main():
    areas = sys.argv[1:] or sorted(n[:-5] for n in os.listdir(os.path.join(ROOT, "ledger")) if n.endswith(".toml"))
    problems = []
    for area in areas:
        problems += check(area)
    for p in problems:
        print("FAIL", p)
    sys.exit(1 if problems else 0)


main()
