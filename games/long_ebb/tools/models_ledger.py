"""Writes ledger/models.toml: every shipped model file with its generator and SHA-256: the ships'
(tools/ships.py), their sets' lists (tools/fight_tables.py), and the systems' worlds' and suns' with their set's list
(tools/bodies3d.py), the three stations' among them, with the stations' record (content/stations.json).

    python3 tools/models_ledger.py
"""

import hashlib
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import detail_levels  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
BLENDER = "blender --background --factory-startup --python tools/ships.py --"
# The models of the systems' worlds, the place each belongs to and its seed (as tools/bodies3d.py has them), and
# of their suns (whose seeds are tools/suns.py's).
PLACES = ["harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater"]
BODIES = [("ark" + loans, "harbour", 211) for loans in ("", "_chart", "_weld", "_chart_weld", "_line", "_chart_line", "_weld_line",
                                                         "_chart_weld_line", "_unfurled")] + \
         [("margin", "margin", 252), ("lectern", "lectern", 293), ("anvil", "anvil", 334),
          ("slag", "slag", 375), ("shepherd", "shepherd", 416), ("shepherd_tail", "shepherd", 416),
          ("lowwater", "lowwater", 457)] + [(place + "_sun", place, 503 + 29 * at) for at, place in enumerate(PLACES)]
# The three stations (tools/stations.py: the same on every run), each made with its place.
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
                  "inputs = [\"tools/bodies.py\", \"tools/suns.py\", \"tools/ark.py\", \"tools/ark_mk2.py\", \"tools/stations.py\", \"tools/anvil_station.py\", \"tools/lectern_station.py\", "
                  "\"tools/palette.json\"%s]" % (", \"tools/lamp_glow.json\"" if path == "models/bodies.json" else ""),
                  "seed = %d" % seed,
                  "sha256 = \"%s\"" % digest(path),
                  "licence = \"CC0-1.0\"",
                  ""]
    # Harbour's world, and the world the ark is bound for and its sun (of the set `ships`)
    for name, tool, inputs in (("harbour_world", "harbour_world", ["tools/far_world.py", "tools/bodies.py"]), ("far_world", "far_world", []),
                               ("far_sun", "far_world", ["models/margin_sun.glb", "tools/glb_read.py"])):
        lines += ["[[file]]",
                  "path = \"models/%s.glb\"" % name,
                  "generator = \"tools/%s.py\"" % tool,
                  "command = \"python3 tools/%s.py .\"" % tool,
                  "inputs = [%s]" % ", ".join("\"%s\"" % i for i in inputs),
                  "seed = 31",
                  "sha256 = \"%s\"" % digest("models/%s.glb" % name),
                  "licence = \"CC0-1.0\"",
                  ""]
    # and the pictures the two worlds are painted from
    for name, tool, inputs in (("harbour_world", "harbour_world", ["tools/far_world.py", "tools/bodies.py"]),
                               ("far_world", "far_world", [])):
        lines += ["[[file]]",
                  "path = \"models/%s_ball.png\"" % name,
                  "generator = \"tools/%s.py\"" % tool,
                  "command = \"python3 tools/%s.py .\"" % tool,
                  "inputs = [%s]" % ", ".join("\"%s\"" % i for i in inputs),
                  "seed = 31",
                  "sha256 = \"%s\"" % digest("models/%s_ball.png" % name),
                  "licence = \"CC0-1.0\"",
                  ""]
    # and those the suns are painted from (the far sun's is Margin's)
    for at, place in enumerate(PLACES):
        lines += ["[[file]]",
                  "path = \"models/%s_sun_ball.png\"" % place,
                  "generator = \"tools/bodies3d.py\"",
                  "command = \"python3 tools/bodies3d.py . %s\"" % place,
                  "inputs = [\"tools/bodies.py\", \"tools/suns.py\", \"tools/far_world.py\", \"tools/palette.json\"]",
                  "seed = %d" % (503 + 29 * at),
                  "sha256 = \"%s\"" % digest("models/%s_sun_ball.png" % place),
                  "licence = \"CC0-1.0\"",
                  ""]
    # and the coarser forms of the models: those that are built, and those made from the models
    for name in detail_levels.BUILT:
        for level in detail_levels.levels_of(ROOT, name):
            lines += ["[[file]]",
                      "path = \"models/%s\"" % level["file"],
                      "generator = \"tools/bodies3d.py\"",
                      "command = \"python3 tools/bodies3d.py . %s\"" % name.split("_")[0],
                      "inputs = [\"tools/stations.py\", %s\"tools/palette.json\"]" % ("\"tools/lectern_station.py\", " if name == "lectern_station" else ""),
                      "seed = 0",
                      "sha256 = \"%s\"" % digest("models/" + level["file"]),
                      "licence = \"CC0-1.0\"",
                      ""]
    for name, levels in detail_levels.LEVELS.items():
        for level in detail_levels.levels_of(ROOT, name):
            path = "models/" + level["file"]
            lines += ["[[file]]",
                      "path = \"%s\"" % path,
                      "generator = \"tools/detail_levels.py\"",
                      "command = \"python3 tools/detail_levels.py .\"",
                      "inputs = [\"models/%s.glb\"]" % name,
                      "seed = 0",
                      "sha256 = \"%s\"" % digest(path),
                      "licence = \"CC0-1.0\"",
                      ""]
    os.makedirs(os.path.join(ROOT, "ledger"), exist_ok=True)
    with open(os.path.join(ROOT, "ledger", "models.toml"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("wrote ledger/models.toml,", sum(line == "[[file]]" for line in lines), "files")


main()
