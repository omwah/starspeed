"""Which files of the game are art or audio: the files the provenance ledger lists.

The definition is the table in art_and_audio.toml, and nothing else decides it. A file is art or audio when
its path (relative to the game's directory, written with `/`) is inside one of the table's directories and
its extension, in lower case, is one of that rule's extensions.

    python3 tools/art_and_audio.py       # prints the art and audio files, one to a line

Standard library only (Python 3.11 or later).
"""

import os
import sys

sys.dont_write_bytecode = True
import tomllib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TABLE = os.path.join(HERE, "art_and_audio.toml")


def rules():
    """The table's rules as (directory, extensions)."""
    with open(TABLE, "rb") as f:
        found = tomllib.load(f).get("rule", [])
    if not found:
        raise SystemExit("art_and_audio.toml has no rules")
    return [(r["directory"].strip("/"), tuple(e.lower() for e in r["extensions"])) for r in found]


def is_art_or_audio(path, table=None):
    """Whether the path, relative to the game's directory, is art or audio."""
    path = path.replace(os.sep, "/")
    for directory, extensions in table or rules():
        if path.startswith(directory + "/") and os.path.splitext(path)[1].lower() in extensions:
            return True
    return False


def files(root=ROOT):
    """Every art and audio file under `root`, as sorted paths relative to it."""
    table = rules()
    out = []
    for where, dirs, names in os.walk(root):
        dirs.sort()
        for name in names:
            path = os.path.relpath(os.path.join(where, name), root).replace(os.sep, "/")
            if is_art_or_audio(path, table):
                out.append(path)
    return sorted(out)


if __name__ == "__main__":
    for p in files():
        print(p)
