#!/usr/bin/env python3
"""Puts into a benchmark's sequences what a run of them found, after their art or scripts change.

    starspeed --benchmark --benchmark-set DIR --benchmark-quick \
              --benchmark-paths software --benchmark-out found.json
    python3 tools/benchmark_expect.py found.json DIR

(For a pack's own sequences: `starspeed --benchmark --data DIR` in place of `--benchmark-set DIR`.)
Each entry of a sequence's "expect" keeps its tick and takes what was found there: the picture's
hash (from a software result only), the state's hash and the counts of what was drawn. A new entry
is written with its tick and any value of a key ("state": "0000000000000000"). Look at the
pictures before trusting them: the run says what was drawn, not that it is right. A set that lists
its files is then listed again (the set's tools/derive.py books).
"""

import json
import pathlib
import re
import subprocess
import sys

KEYS = ("picture", "state", "bodies", "draws", "triangles")


def found_of(results):
    """What was found of each scene, by tick: the software results over the others."""
    found = {}
    disagree = set()
    for result in sorted(results, key=lambda r: r.get("path") != "software"):
        for seen in result.get("seen", []):
            at = found.setdefault(result["scene"], {}).setdefault(seen["tick"], {})
            for key in KEYS:
                if key not in seen:
                    continue
                if at.setdefault(key, seen[key]) != seen[key]:
                    disagree.add((result["scene"], seen["tick"], key))
    return found, disagree


def written(entry):
    return "{" + ", ".join(f'"{key}": {json.dumps(value)}' for key, value in entry.items()) + "}"


def main(argv):
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    results = json.loads(pathlib.Path(argv[1]).read_text(encoding="utf-8"))["results"]
    folder = pathlib.Path(argv[2])
    found, disagree = found_of(results)
    for scene, tick, key in sorted(disagree):
        print(f"{scene}: the paths do not agree on {key} at tick {tick}: not written", file=sys.stderr)
    for result in results:
        if "error" in result:
            print(f"{result['scene']}: {result['error']}", file=sys.stderr)
    changed = 0
    for scene, ticks in sorted(found.items()):
        if any(name == scene for name, _, _ in disagree):
            continue
        path = folder / "benchmarks" / f"{scene}.json"
        text = path.read_bytes().decode("utf-8")
        entries = json.loads(text).get("expect", [])
        made = []
        for entry in entries:
            at = ticks.get(entry["tick"], {})
            merged = {"tick": entry["tick"]}
            for key in KEYS:
                if key in at or key in entry:
                    merged[key] = at.get(key, entry.get(key))
            made.append(merged)
        if made == entries:
            continue
        listed = "[" + ", ".join(written(entry) for entry in made) + "]"
        new, count = re.subn(r'("expect"\s*:\s*)\[[^\]]*\]', lambda m: m.group(1) + listed, text)
        if count != 1:
            print(f"{path}: its 'expect' was not found", file=sys.stderr)
            return 1
        path.write_bytes(new.encode("utf-8"))
        print(path)
        changed += 1
    print(f"{changed} changed")
    derive = folder / "tools" / "derive.py"
    if changed and (folder / "SET.json").is_file() and derive.is_file():
        subprocess.run([sys.executable, "-B", str(derive.resolve()), "books"], cwd=folder, check=True)
    return 1 if disagree else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
