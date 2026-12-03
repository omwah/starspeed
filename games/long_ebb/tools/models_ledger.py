"""Writes ledger/models.toml: every shipped model file with its generator and SHA-256.

    python3 tools/models_ledger.py
"""

import hashlib
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
BLENDER = "blender --background --factory-startup --python tools/ships.py --"


def digest(path):
    with open(os.path.join(ROOT, path), "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def main():
    files = [("models/%s.glb" % n, BLENDER + " " + n) for n in NAMES]
    files.append(("content/ships.json", BLENDER.rstrip(" -")))
    tables = [(t, "python3 tools/fight_tables.py") for t in
              ["models/ships.json", "models/fleet.kites.json", "models/fleet.hammers.json", "models/fleet.skiffs.json"]]
    lines = ["# The ship models and their collision boxes. Written by tools/models_ledger.py.",
             "area = \"models\"",
             "# Every file under these directories must be listed below.",
             "directories = [\"models\"]",
             ""]
    for path, command in files + tables:
        generator = "tools/fight_tables.py" if (path, command) in tables else "tools/ships.py"
        lines += ["[[file]]",
                  "path = \"%s\"" % path,
                  "generator = \"%s\"" % generator,
                  "command = \"%s\"" % command,
                  "inputs = [\"tools/ships_colours.json\"]",
                  "seed = 0",
                  "sha256 = \"%s\"" % digest(path),
                  "licence = \"CC0-1.0\"",
                  ""]
    os.makedirs(os.path.join(ROOT, "ledger"), exist_ok=True)
    with open(os.path.join(ROOT, "ledger", "models.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote ledger/models.toml,", len(files) + len(tables), "files")


main()
