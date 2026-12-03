"""Checks a ledger of the game against its files.

    check_ledger_pictures.py [area ...]      (default: every ledger/*.toml)

For each ledger: every file it lists must be there with the SHA-256 it gives, and every file in
the directories the ledger names (`dirs`) must be listed. Fails, naming each fault. Standard
library only (tomllib: Python 3.11 or later).
"""
import glob
import hashlib
import os
import sys

sys.dont_write_bytecode = True
import tomllib

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def check(area):
    faults = []
    with open(os.path.join(GAME, "ledger", area + ".toml"), "rb") as f:
        doc = tomllib.load(f)
    listed = set()
    for entry in doc.get("file", []):
        path = entry["path"]
        listed.add(path)
        full = os.path.join(GAME, path)
        if not os.path.isfile(full):
            faults.append("%s: listed but missing" % path)
            continue
        with open(full, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        if digest != entry["sha256"]:
            faults.append("%s: hash %s, ledger says %s" % (path, digest[:12], entry["sha256"][:12]))
        if entry.get("licence") != "CC0-1.0":
            faults.append("%s: no CC0-1.0 licence line" % path)
        if not os.path.isfile(os.path.join(GAME, entry["generator"])):
            faults.append("%s: generator %s is missing" % (path, entry["generator"]))
        for needed in entry.get("inputs", []):
            if not os.path.isfile(os.path.join(GAME, needed)):
                faults.append("%s: input %s is missing" % (path, needed))
    for d in doc.get("dirs", []):
        for root, _, files in os.walk(os.path.join(GAME, d)):
            for name in files:
                rel = os.path.relpath(os.path.join(root, name), GAME).replace(os.sep, "/")
                if rel not in listed:
                    faults.append("%s: in a ledger directory but not listed" % rel)
    return len(listed), faults


def main():
    areas = sys.argv[1:] or sorted(os.path.splitext(os.path.basename(p))[0]
                                   for p in glob.glob(os.path.join(GAME, "ledger", "*.toml")))
    failed = False
    for area in areas:
        count, faults = check(area)
        for fault in faults:
            print("%s: %s" % (area, fault))
        print("%s: %d files, %s" % (area, count, "%d faults" % len(faults) if faults else "all as the ledger says"))
        failed = failed or bool(faults)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
