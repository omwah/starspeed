"""Writes ledger/models.toml: every shipped model file with its generator and SHA-256: the ships'
(tools/ships.py), their sets' lists (tools/fight_tables.py), and the far-off bodies' with their set's list
(tools/bodies3d.py).

    python3 tools/models_ledger.py
"""

import hashlib
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
BLENDER = "blender --background --factory-startup --python tools/ships.py --"
# The far-off bodies' models, the place each belongs to and its seed (as tools/bodies3d.py has them).
BODIES = [("harbour", "harbour", 211), ("margin", "margin", 252), ("lectern", "lectern", 293), ("anvil", "anvil", 334),
          ("slag", "slag", 375), ("slag_world", "slag", 375), ("shepherd", "shepherd", 416),
          ("shepherd_tail", "shepherd", 416), ("lowwater", "lowwater", 457)]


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
    made = [("models/%s.glb" % model, "python3 tools/bodies3d.py . %s" % place, seed) for model, place, seed in BODIES]
    made.append(("models/bodies.json", "python3 tools/bodies3d.py .", 0))
    for path, command, seed in made:
        lines += ["[[file]]",
                  "path = \"%s\"" % path,
                  "generator = \"tools/bodies3d.py\"",
                  "command = \"%s\"" % command,
                  "inputs = [\"tools/bodies.py\", \"tools/palette.json\"]",
                  "seed = %d" % seed,
                  "sha256 = \"%s\"" % digest(path),
                  "licence = \"CC0-1.0\"",
                  ""]
    os.makedirs(os.path.join(ROOT, "ledger"), exist_ok=True)
    with open(os.path.join(ROOT, "ledger", "models.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote ledger/models.toml,", len(files) + len(tables) + len(made), "files")


main()
