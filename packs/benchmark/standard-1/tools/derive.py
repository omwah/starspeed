#!/usr/bin/env python3
"""Makes the art of Standard set 1 again from its sources: python3 tools/derive.py [part ...]

Parts: cockpit, effects, sky, ships, ladder, room (all of them when none is named), and `books`, which writes SET.json and
ASSETS.toml and is always done last. It needs Python 3.10 and nothing else, has no random number that is not from a
fixed seed, and gives the same files every time. The ladder and the room follow rays in plain Python on all
processors: some minutes each.

The sources are files of The Long Ebb (games/long_ebb, CC0-1.0) and sources/robot.glb (CC0-1.0, see ASSETS.toml).
Their SHA-256 are in tools/sources.json: a source that has changed since is said so, and the files made from it are then
another set, not this one.
"""

import hashlib
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SET = os.path.dirname(HERE)
EBB = os.path.normpath(os.path.join(SET, "../../../games/long_ebb"))
sys.path.insert(0, HERE)

import ark  # noqa: E402
import books  # noqa: E402
import cockpit  # noqa: E402
import effects  # noqa: E402
import heavens  # noqa: E402
import light  # noqa: E402
import mesh  # noqa: E402
import png  # noqa: E402
import ships  # noqa: E402

LADDER = ((2, 2000), (10, 10000), (50, 50000), (200, 200000), (800, 800000))
# The sun of the ark's light, in her own axes (+x left, +y up, +z the bow): high, from the right and the stern.
ARK_SUN = (-0.66, 0.62, -0.42)


class _All:
    def __contains__(self, name):
        return True


ALL = _All()   # Every material: the corners of a thing with no light of its own are shared.


def out(name):
    return os.path.join(SET, name)


def lists():
    """Writes models/*.json: each mesh's name, file, scale and radius, from the steps the models were written with."""
    with open(out("tools/steps.json"), encoding="utf-8") as f:
        steps = json.load(f)
    metre = 24
    glow = {"strength": 60, "reach": 70, "most": 12, "each": "lamp"}
    # The order of `ships` is the engine's: a craft, the ship flown, a missile, the bolts, the spark, the seven of a blast.
    sets = {
        "ships": [("craft", "dart", metre), ("tug", "tug", metre), ("missile", "bolt_amber", metre),
                  ("foe_bolt", "bolt_amber", metre * 1.5), ("own_bolt", "bolt_teal", metre * 1.5), ("spark", "spark", 6)]
        + [("blast_%d" % i, "spark", 24 + 16 * i) for i in range(7)]
        + [("probe", "bolt_teal", metre), ("craft_b", "dart", metre), ("craft_c", "dart", metre),
           ("craft_d", "dart", metre), ("heavy_bolt", "bolt_teal", metre * 2)],
        "fleet.talons": [("talon", "talon", metre * 1.6), ("dart", "dart", metre * 1.6),
                         ("world", "world", 270000), ("sky", "sky", 1500000)],
        "fleet.darts": [("dart", "dart", metre)],
        "fleet.crowd": [("hammer", "hammer", metre), ("kite", "kite", metre), ("skiff", "skiff", metre * 1.4)],
        "fleet.stage": [("ark", "ark_50k", 20000), ("world", "world", 270000), ("sky", "sky", 2000000)],
        "fleet.ladder": [("one_%dk" % k, "ark_%dk" % k, 20000) for k, _ in LADDER]
        + [("many_%dk" % k, "dart", 1100 / (n / 500 / 4) ** 0.5) for k, n in LADDER],
    }
    for name, rows in sets.items():
        meshes = []
        for mesh_name, file, units in rows:
            step, reach = steps[file]
            row = {"name": mesh_name, "file": file + ".glb", "scale": float("%.7g" % (step * units)),
                   "radius": min(32767, max(1, math.ceil(reach * units)))}
            meshes.append(row)
        cockpit.write_json(out("models/%s.json" % name),
                           {"meshes": meshes, "lamp_glow": {"strength": 0} if name == "fleet.ladder" else glow})


def put(name, faces, materials, smooth=()):
    """Writes a model and keeps its step (the length of one in its whole numbers) for the lists."""
    step = mesh.write(out("models/%s.glb" % name), faces, materials, smooth)
    reach = max(mesh.dot(p, p) for f in faces for p in f[0]) ** 0.5
    print("%-12s %7d triangles %4d parts %9d bytes" % (name, mesh.count(faces), len({m for _, m in faces}),
                                                       os.path.getsize(out("models/%s.glb" % name))), flush=True)
    path = out("tools/steps.json")
    steps = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            steps = json.load(f)
    steps[name] = [step, reach]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(dict(sorted(steps.items())), f, indent=1)
        f.write("\n")


def do_cockpit():
    cockpit.make(EBB, SET)


def do_effects():
    effects.make(png.read(os.path.join(EBB, "pictures/cockpit.png"))[3], SET)


def do_sky():
    put("sky", *heavens.sky(), smooth=ALL)
    put("world", *heavens.world(), smooth=ALL)


def do_ships():
    for name in ("dart", "talon"):
        put(name, getattr(ships, name)(), ships.materials(name))
    for name in ("tug", "hammer", "kite", "skiff"):
        put(name, *ships.regraded(os.path.join(EBB, "models/%s.glb" % name)))
    put("bolt_teal", *ships.bolt((96, 224, 240), (232, 255, 255)))
    put("bolt_amber", *ships.bolt((255, 150, 60), (255, 240, 200)))
    put("spark", *ships.spark((255, 214, 128)))


def do_ladder():
    path = os.path.join(EBB, "models/ark.glb")
    made = ark.details(ark.source(path), 20261223)
    for name, target in LADDER:
        faces = ark.build(path, target, made=made)
        put("ark_%dk" % name, *heavens.fewer(*light.bake(faces, ark.COLOURS, ark.LAMPS, ARK_SUN, 0.05,
                                                                     fill=(-0.4, -0.5, 0.4)), 96))


def do_room():
    import room
    room.make(EBB, SET)


PARTS = {"cockpit": do_cockpit, "effects": do_effects, "sky": do_sky, "ships": do_ships, "ladder": do_ladder, "room": do_room}


def main():
    names = sys.argv[1:] or list(PARTS)
    books.check_sources(EBB, SET)
    for name in names:
        if name != "books":
            PARTS[name]()
    lists()
    books.write(SET, EBB)


if __name__ == "__main__":
    main()
