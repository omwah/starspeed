"""Writes ledger/textures.toml: the patterns and markings the models wear (tools/textures.py), with their list.

    python3 tools/textures_ledger.py
"""

import hashlib
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMMAND = ("blender --background --factory-startup --python tools/plates.py -- tools/build/plates && "
           "python3 tools/textures.py tools/build/plates .")
INPUTS = ["tools/plates.py", "tools/font.py", "tools/strokes/base.json"]


def main():
    lines = ["# The textures of the ships, the ark and the stations. Written by tools/textures_ledger.py.",
             "area = \"textures\"",
             "# Every file under these directories must be listed below.",
             "directories = [\"textures\"]",
             ""]
    names = sorted(os.listdir(os.path.join(ROOT, "textures")))
    for name in names:
        with open(os.path.join(ROOT, "textures", name), "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        lines += ["[[file]]",
                  "path = \"textures/%s\"" % name,
                  "generator = \"tools/textures.py\"",
                  "command = \"%s\"" % COMMAND,
                  "inputs = [%s]" % ", ".join("\"%s\"" % i for i in INPUTS),
                  "seed = 0",
                  "sha256 = \"%s\"" % digest,
                  "licence = \"CC0-1.0\"",
                  ""]
    with open(os.path.join(ROOT, "ledger", "textures.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote ledger/textures.toml,", len(names), "files")


main()
