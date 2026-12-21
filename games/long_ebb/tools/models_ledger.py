"""Writes ledger/models.toml: every shipped model file with its generator and SHA-256: the ships'
(tools/ships.py), their sets' lists (tools/fight_tables.py), and the systems' worlds' and suns' with their set's list
(tools/bodies3d.py), the three stations' among them, with the stations' record (content/stations.json).

    python3 tools/models_ledger.py
"""

import hashlib
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
BLENDER = "blender --background --factory-startup --python tools/ships.py --"
# The models of the systems' worlds, the place each belongs to and its seed (as tools/bodies3d.py has them), and
# of their suns (whose seeds are tools/suns.py's).
PLACES = ["harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater"]
BODIES = [("ark", "harbour", 211), ("ark_unfurled", "harbour", 211), ("margin", "margin", 252), ("lectern", "lectern", 293), ("anvil", "anvil", 334),
          ("slag", "slag", 375), ("shepherd", "shepherd", 416), ("shepherd_tail", "shepherd", 416),
          ("lowwater", "lowwater", 457)] + [(place + "_sun", place, 503 + 29 * at) for at, place in enumerate(PLACES)] + \
    [("harbour_world", "harbour", 101)]  # (Harbour's world has its picture's ground, and so its picture's seed)
# The three stations (tools/stations.py: nothing of theirs is random), each made with its place.
BODIES += [(place + "_station", place, 0) for place in ("lectern", "anvil", "shepherd")]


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
                  "inputs = [%s]" % ", ".join("\"%s\"" % i for i in (
                      ["tools/ships_colours.json", "tools/lamp_glow.json"] if (path, command) in tables
                      else ["tools/ships_colours.json"])),
                  "seed = 0",
                  "sha256 = \"%s\"" % digest(path),
                  "licence = \"CC0-1.0\"",
                  ""]
    made = [("models/%s.glb" % model, "python3 tools/bodies3d.py . %s" % place, seed) for model, place, seed in BODIES]
    made.append(("models/bodies.json", "python3 tools/bodies3d.py .", 0))
    made.append(("content/stations.json", "python3 tools/bodies3d.py .", 0))
    for path, command, seed in made:
        lines += ["[[file]]",
                  "path = \"%s\"" % path,
                  "generator = \"tools/bodies3d.py\"",
                  "command = \"%s\"" % command,
                  "inputs = [\"tools/bodies.py\", \"tools/suns.py\", \"tools/ark.py\", \"tools/ark_mk2.py\", \"tools/stations.py\", "
                  "\"tools/palette.json\"%s]" % (", \"tools/lamp_glow.json\"" if path == "models/bodies.json" else ""),
                  "seed = %d" % seed,
                  "sha256 = \"%s\"" % digest(path),
                  "licence = \"CC0-1.0\"",
                  ""]
    os.makedirs(os.path.join(ROOT, "ledger"), exist_ok=True)
    with open(os.path.join(ROOT, "ledger", "models.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote ledger/models.toml,", len(files) + len(tables) + len(made), "files")


main()
