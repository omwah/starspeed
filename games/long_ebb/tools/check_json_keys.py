"""Checks that no JSON file of the game has a key twice in one object.

    python3 tools/check_json_keys.py [game directory]

The engine's reader keeps the last of two equal keys without saying so, so a copy that was meant
to be changed is silently ignored. Every *.json file under the game directory (pictures and the
build directory are skipped) is read with a parser that refuses a repeated key and names the file.

Standard library only. Exits 1 on any repeat.
"""

import json
import os
import sys


def refuse_repeats(pairs):
    """Builds the object of a list of pairs, refusing a key that occurs twice."""
    seen = {}
    for key, value in pairs:
        if key in seen:
            raise ValueError('the key "%s" is given twice in one object' % key)
        seen[key] = value
    return seen


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(here)
    bad = 0
    count = 0
    for folder, names, files in os.walk(root):
        names[:] = [n for n in names if n not in ("build", "__pycache__", ".git")]
        for name in sorted(files):
            if not name.endswith(".json"):
                continue
            path = os.path.join(folder, name)
            with open(path, "rb") as f:
                head = f.read(64)
            if head.startswith(b"version https://git-lfs"):
                continue  # not checked out
            count += 1
            try:
                with open(path, encoding="utf-8") as f:
                    json.load(f, object_pairs_hook=refuse_repeats)
            except ValueError as problem:
                print("%s: %s" % (os.path.relpath(path, root), problem))
                bad += 1
    print("%d JSON files read, %d with a repeated key" % (count, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
