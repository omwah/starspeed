"""Writes the pack's ship models with the Python standard library alone: no Blender, no other tool.

    python3 tools/models.py

It writes, from the models in tools/kenney/ and the lists of parts below:

  models/<name>.glb        a binary glTF 2 file for each model (flat colours, no pictures: the textures that
                           lie on them are the pack's, content/model_looks.json)
  models/ships.json        the player's side: the list of meshes the cockpit and the fight draw by number
  models/fleet.raiders.json  the Raiders' own list (their species.json entry names it: "fleet_files")
  content/hit_boxes.json   the boxes shots are tested against, of the courier and the raider (tools/craft.py, `boxes`)
  models/bodies.json       the bodies of a star system (content/cockpit.json, `scenery`): Haven's moon and depot

Some parts are nodes of their own in their file (`node`, and MOVING for where each turns), and the lists say what they do
in flight (`MOVES`): the depot's dish turns, its shutters and clasps open and close, and a raider's guns kick back.

The courier, the raider, the dart, the missile, the buoy and the depot's dish are Kenney's models (tools/kenney/), which tools/craft.py
turns into parts. The rest is built here of parts that are each a "frustum": a box whose far end (along the nose) may be a
different size from its near end. glTF's axes are used as they are: +x to the
ship's left, +y up, +z forward (the nose). Sizes are metres; models/*.json says `scale`: 24 game units to the metre.
The game's own axes are x across, y ahead, z up, so a box is written with y and z exchanged (see `game_box`).

Every face has its own four points and its own normal, so the painter shades each face flat.
"""
import json
import math
import os
import struct
import sys

sys.dont_write_bytecode = True

import craft

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCALE = 24  # game units to the metre

# Colours, as the display values (0 to 1; no conversion to linear light: the game's painter uses them as they are).
COLOURS = {
    "hull": (0.62, 0.66, 0.74),
    "dark": (0.20, 0.23, 0.30),
    "trim": (0.95, 0.70, 0.22),
    "glass": (0.30, 0.78, 0.86),
    "iron": (0.30, 0.26, 0.28),
    "ember": (0.92, 0.36, 0.20),
    "bolt": (1.0, 0.92, 0.45),
    "foe_bolt": (1.0, 0.35, 0.25),
    "fire": (1.0, 0.62, 0.18),
    "rock": (0.56, 0.55, 0.60),
    "rock_dark": (0.40, 0.40, 0.46),
}
# A colour in this set is a lamp: the painter draws it lit, whatever the light.
LAMPS = {"glass", "bolt", "foe_bolt", "fire", "ember"}

# The colours of the models made from Kenney's, and which of those are lamps.
CRAFT_COLOURS = {
    # The courier's side: pale plates, greyer ones, orange paint, a dark canopy and the fire in the engines.
    "hull": (0.80, 0.83, 0.88),
    "steel": (0.56, 0.60, 0.68),
    "dark": (0.20, 0.23, 0.30),
    "trim": (0.93, 0.58, 0.18),
    "glass": (0.10, 0.20, 0.29),
    "burn": (1.0, 0.74, 0.36),
    # The raiders': iron, soot, red paint gone dull, a red visor and the heat of guns and engines.
    "iron": (0.56, 0.53, 0.55),
    "soot": (0.36, 0.34, 0.38),
    "rust": (0.66, 0.21, 0.13),
    "visor": (0.26, 0.05, 0.05),
    "ember": (0.92, 0.36, 0.20),
}
CRAFT_LAMPS = {"burn", "ember"}


def frustum(colour, z0, z1, near, far=None, y=0.0, x=0.0, node=None):
    """A part from z0 to z1 (along the nose). `near` and `far` are (width, height) at z0 and z1 (`far` defaults to
    `near`, a plain box); the part's middle is at (x, y). `node`: the moving part it belongs to."""
    far = far or near
    part = {"colour": colour, "z": (z0, z1), "near": near, "far": far, "x": x, "y": y}
    return {**part, "node": node} if node else part


def corners(part):
    """The eight corners: four at z0, then four at z1, each (x, y, z), going round the end the same way."""
    out = []
    for z, (w, h) in zip(part["z"], (part["near"], part["far"])):
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            out.append((part["x"] + sx * w / 2, part["y"] + sy * h / 2, z))
    return out


# Each model: its name and its parts. The player's courier is 11.5 m long and as wide, the raider 9.4 m by 6.5.
MODELS = {
    # Model 0 of the player's side: a craft the ship has launched (this pack launches none, but the table needs it).
    "dart": craft.parts_of("dart"),
    # Model 1: the player's courier. Seen only from a craft, or from the outside in the ship viewer. (The mast is ours: it
    # carries the lamp that content/model_looks.json lights over the deck.)
    "courier": craft.parts_of("courier") + [frustum("dark", -2.62, -2.38, (0.16, 1.2), (0.1, 1.2), y=2.4)],
    # Model 2: the missile.
    "missile": craft.parts_of("missile"),
    # Models 3, 4 and 5: the raiders' bolt, the courier's bolt and the spark of a glancing blow. Lamps, so thin.
    "foe_bolt": [frustum("foe_bolt", -1.2, 1.2, (0.35, 0.35), (0.1, 0.1))],
    "bolt": [frustum("bolt", -1.5, 1.5, (0.3, 0.3), (0.08, 0.08))],
    "spark": [frustum("bolt", -0.3, 0.3, (0.4, 0.4))],
    # Models 6 to 12: the seven sizes of an explosion.
    "burst": [frustum("fire", -1.0, 1.0, (2.0, 2.0), (0.6, 0.6))],
    # Model 13: the buoy a probe leaves.
    "buoy": craft.parts_of("buoy"),
    # The Raiders' ship (their fleet's model 0x100): a miner's craft with guns in its two booms.
    "raider": craft.parts_of("raider"),
}
# The player's side, in the order the game numbers them: 0 the launched craft, 1 the player's ship, 2 the missile, 3 a
# raider's bolt, 4 the courier's bolt, 5 a spark, 6 to 12 the explosions (small to large), 13 the buoy.
# (Each entry is a model and how many times the model's own size it is drawn: the seven explosions are one model.)
SHIPS = [("dart", 1), ("courier", 1), ("missile", 1), ("foe_bolt", 1), ("bolt", 1), ("spark", 1)]
SHIPS += [("burst", 0.5 + 0.7 * i) for i in range(7)] + [("buoy", 1)]
FLEET = [("raider", 1)]


def ball(radius, rings=12, sides=24):
    """A moon: a ball of flat quadrilaterals round the origin, in two greys so that it does not look flat."""
    def point(i, j):
        lat, lon = math.pi * (i / rings - 0.5), 2 * math.pi * j / sides
        return (radius * math.cos(lat) * math.sin(lon), radius * math.sin(lat), radius * math.cos(lat) * math.cos(lon))

    patches = {"rock": [], "rock_dark": []}
    for i in range(rings):
        for j in range(sides):
            p = [point(i, j), point(i, j + 1), point(i + 1, j + 1), point(i + 1, j)]
            u = [p[2][k] - p[0][k] for k in range(3)]
            v = [p[3][k] - p[1][k] for k in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            length = sum(a * a for a in n) ** 0.5 or 1.0
            colour = "rock_dark" if (i * 7 + j * 5) % 11 < 3 else "rock"
            patches[colour].append((p, [a / length for a in n]))
    return [{"colour": colour, "faces": quads} for colour, quads in patches.items()]


def moved(parts, by):
    """Parts that are lists of faces, moved by `by`."""
    return [{**part, "faces": [([tuple(p[k] + by[k] for k in range(3)) for p in points], n) for points, n in part["faces"]]}
            for part in parts]


def clasp(side):
    """One of the two arms that take hold of a ship at the port: at rest it lies back along the docking arm."""
    name = "clasp_left" if side > 0 else "clasp_right"
    return [frustum("iron", -31.0, -17.0, (0.9, 1.2), (0.5, 0.8), x=4.4 * side, node=name),
            frustum("trim", -17.0, -15.0, (0.8, 2.6), x=4.3 * side, node=name)]


# The bodies of Haven. The depot's docking arm points back down the line the courier arrives on (-z), and its port
# (content/cockpit.json, `ports`) is 8 m beyond the arm's collar.
BODIES = {
    "moon": ball(100.0),
    "depot": [
        frustum("hull", -6.0, 12.0, (14.0, 10.0)),                             # the hub
        frustum("dark", -30.0, -6.0, (3.0, 3.0)),                              # the docking arm
        frustum("trim", -32.0, -30.0, (7.0, 7.0)),                             # its collar
        frustum("glass", -6.2, -6.0, (6.0, 1.6), y=2.5),          # a lit window over the arm
        frustum("iron", -3.0, 9.0, (5.0, 6.0), x=9.5),                         # a fuel tank
        frustum("iron", -3.0, 9.0, (5.0, 6.0), x=-9.5),                        # and another
        frustum("ember", -32.3, -32.0, (1.0, 1.0), y=4.0),        # the arm's lamp
        frustum("glass", -3.2, -3.0, (3.0, 2.2), x=9.5, y=-0.9),               # a guide light on each tank
        frustum("glass", -3.2, -3.0, (3.0, 2.2), x=-9.5, y=-0.9),
        # What moves: the shutters of the guide lights, the clasps, and the dish on a tank (its foot stands still).
        frustum("hull", -3.5, -3.25, (3.4, 2.6), x=9.5, y=-0.9, node="shutter_left"),
        frustum("hull", -3.5, -3.25, (3.4, 2.6), x=-9.5, y=-0.9, node="shutter_right"),
    ] + clasp(1) + clasp(-1) + moved(craft.parts_of("dish"), (9.5, 3, 3)),
}
# The moving parts of each model, and the point each turns about.
MOVING = {
    "raider": {"guns": (0, 0, 0)},
    "depot": {"shutter_left": (0, 0, 0), "shutter_right": (0, 0, 0), "dish": (9.5, 3, 3),
              "clasp_left": (4.4, 0, -31), "clasp_right": (-4.4, 0, -31)},
}
# The clips of each model: for each part, its turn about the upright axis in degrees at each of the moments (seconds).
# The clasps come round to the front, past straight, where the ship's nose is.
CLIPS = {"depot": {"Clasp": {"clasp_left": [(0, 0), (0.6, 40), (2.4, 185), (2.6, 180)],
                             "clasp_right": [(0, 0), (0.6, -40), (2.4, -185), (2.6, -180)]}}}
# What the models do in flight, as the lists say it (docs/modding/experimental/ship-content.md). `slide` is in game units.
MOVES = {
    "raider": [{"part": "guns", "slide": [0, -18, 0], "ticks": 10, "ease": "out", "on": "fire"}],
    "depot": [
        {"part": "dish", "spin": [24, 0, 0]},
        {"part": "shutter_left", "slide": [0, 0, 65], "ticks": 140, "ease": "in_out", "while": "near_port"},
        {"part": "shutter_right", "slide": [0, 0, 65], "ticks": 140, "ease": "in_out", "while": "near_port"},
        {"clip": "Clasp", "while": "docked"},
        # (Begun by scripts/depot.lua.)
        {"id": "nod", "part": "dish", "turn": [0, -25, 0], "ticks": 50, "ease": "in_out", "on": "script"},
    ],
}
# The named moments of the clips, which a script is told of (`flight_mark`).
MARKS = {"depot.glb": {"Clasp": [{"at": 2.4, "name": "held"}]}}


def game_box(lo, hi):
    """The box between two corners (metres, glTF's axes) in the game's units and axes: x across, y ahead, z up. `from` is
    the corner with the smallest numbers and `size` how long the box is each way."""
    g = lambda v: round(v * SCALE)
    return {"from": [g(lo[0]), g(lo[2]), g(lo[1])], "size": [g(hi[0]) - g(lo[0]), g(hi[2]) - g(lo[2]), g(hi[1]) - g(lo[1])]}


def faces(part):
    """A part's faces, each as its points (counter-clockwise from outside) and its normal: a frustum's six, or those of
    a part that is a list of faces."""
    if "faces" in part:
        return part["faces"]
    c = corners(part)
    sides = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (3, 7, 6, 2), (0, 4, 7, 3), (1, 2, 6, 5)]
    out = []
    for quad in sides:
        p = [c[i] for i in quad]
        u = [p[1][k] - p[0][k] for k in range(3)]
        v = [p[3][k] - p[0][k] for k in range(3)]
        n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        length = sum(a * a for a in n) ** 0.5 or 1.0
        out.append((p, [a / length for a in n]))
    return out


def pad4(data, fill=b"\0"):
    return data + fill * (-len(data) % 4)


def glb(parts, colours, lamps, moving={}, clips={}):
    """A binary glTF 2 file of the parts: one mesh, a primitive and a material for each colour. Each of the parts in
    `moving` is a node of its own with a mesh of its own about the point it turns about, and `clips` turn them."""
    blob, views, accessors, materials, meshes = b"", [], [], [], []
    for node, colour in [(node, colour) for node in [None, *moving] for colour in colours]:
        if colour == next(iter(colours)):
            prims = []
            meshes.append({"primitives": prims})
        at = moving.get(node, (0, 0, 0))
        used = [pt for pt in parts if pt["colour"] == colour and pt.get("node") == node]
        if not used:
            continue
        points, normals, indices = [], [], []
        for part in used:
            for quad, n in faces(part):
                base = len(points)
                points += [tuple(p[k] - at[k] for k in range(3)) for p in quad] if node else quad
                normals += [n] * len(quad)
                for k in range(1, len(quad) - 1):
                    indices += [base, base + k, base + k + 1]
        flat = [a for p in points for a in p]
        lo = [min(p[i] for p in points) for i in range(3)]
        hi = [max(p[i] for p in points) for i in range(3)]
        entry = {}
        for name, data, kind, count, extra in (
            ("POSITION", struct.pack("<%df" % len(flat), *flat), 5126, len(points), {"type": "VEC3", "min": lo, "max": hi}),
            ("NORMAL", struct.pack("<%df" % (3 * len(normals)), *[a for n in normals for a in n]), 5126, len(normals), {"type": "VEC3"}),
            ("indices", struct.pack("<%dH" % len(indices), *indices), 5123, len(indices), {"type": "SCALAR"}),
        ):
            views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": 34963 if name == "indices" else 34962})
            accessors.append({"bufferView": len(views) - 1, "componentType": kind, "count": count, **extra})
            blob += pad4(data)
            entry[name] = len(accessors) - 1
        material = {"name": colour, "pbrMetallicRoughness": {"baseColorFactor": list(colours[colour]) + [1.0], "metallicFactor": 0.0, "roughnessFactor": 1.0}}
        if colour in lamps:
            material["emissiveFactor"] = list(colours[colour])
        if material not in materials:
            materials.append(material)
        prims.append({"attributes": {"POSITION": entry["POSITION"], "NORMAL": entry["NORMAL"]}, "indices": entry["indices"], "material": materials.index(material)})
    nodes, names = [{"mesh": 0}], list(moving)
    if moving:
        nodes[0]["children"] = [1 + i for i in range(len(names))]
        nodes += [{"name": name, "mesh": 1 + i, "translation": list(moving[name])} for i, name in enumerate(names)]
    animations = []
    for clip, turns in clips.items():
        samplers, channels = [], []
        for name, keys in turns.items():
            for data, count, kind, extra in (
                ([t for t, _ in keys], len(keys), "SCALAR", {"min": [keys[0][0]], "max": [keys[-1][0]]}),
                ([v for _, turn in keys for v in (0, math.sin(math.radians(turn) / 2), 0, math.cos(math.radians(turn) / 2))],
                 len(keys), "VEC4", {}),
            ):
                raw = struct.pack("<%df" % len(data), *data)
                views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(raw)})
                accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": count, "type": kind, **extra})
                blob += pad4(raw)
            channels.append({"sampler": len(samplers), "target": {"node": 1 + names.index(name), "path": "rotation"}})
            samplers.append({"input": len(accessors) - 2, "output": len(accessors) - 1, "interpolation": "LINEAR"})
        animations.append({"name": clip, "samplers": samplers, "channels": channels})
    doc = {"asset": {"version": "2.0", "generator": "tools/models.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": nodes, "meshes": meshes, "materials": materials,
           "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    if animations:
        doc["animations"] = animations
    text = pad4(json.dumps(doc, separators=(",", ":")).encode(), b" ")
    total = 12 + 8 + len(text) + 8 + len(blob)
    return (struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(text), 0x4E4F534A) + text +
            struct.pack("<II", len(blob), 0x004E4942) + blob)


def radius_of(parts):
    """The farthest any corner is from the model's origin, in game units (the list's `radius`)."""
    far = max(sum(a * a for a in p) ** 0.5 for part in parts for points, _ in faces(part) for p in points)
    return max(1, round(far * SCALE))


def write_json(path, value):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(value, f, indent=1)
        f.write("\n")


def main():
    for name, parts in list(MODELS.items()) + list(BODIES.items()):
        path = os.path.join(ROOT, "models", name + ".glb")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(glb(parts, *((CRAFT_COLOURS, CRAFT_LAMPS) if name in craft.MODELS else (COLOURS, LAMPS)),
                        MOVING.get(name, {}), CLIPS.get(name, {})))

    def listing(entries):
        """The list of meshes: a mesh is a model's file, its `scale` (what each point is multiplied by to be in game
        units) and its `radius`. A mesh used for several sizes (the explosions) is listed once for each. `closed`: the
        surface is whole, so the faces turned away from the eye need not be drawn."""
        out = []
        for i, (name, times) in enumerate(entries):
            label = "explosion_%d" % (i - 6) if name == "burst" else name
            mesh = {"name": label, "file": name + ".glb", "scale": round(SCALE * times, 2),
                    "radius": max(1, round(radius_of(MODELS[name]) * times))}
            if craft.MODELS.get(name, {}).get("closed"):
                mesh["closed"] = True
            if name in MOVES:
                mesh["moves"] = MOVES[name]
            out.append(mesh)
        return {"meshes": out}

    write_json(os.path.join(ROOT, "models", "ships.json"), listing(SHIPS))
    write_json(os.path.join(ROOT, "models", "fleet.raiders.json"), listing(FLEET))
    write_json(os.path.join(ROOT, "models", "bodies.json"), {"meshes": [
        {"name": name, "file": name + ".glb", "scale": SCALE, "radius": radius_of(parts),
         **({"moves": MOVES[name]} if name in MOVES else {})}
        for name, parts in BODIES.items()], "marks": MARKS,
        # (A small glow to each lamp, so that the shutters of the guide lights hide them.)
        "lamp_glow": {"each": "lamp", "strength": 60, "reach": 70, "most": 12}})
    boxes = {
        "player": [[], [game_box(*b) for b in craft.boxes_of("courier")]],
        # (By the species' numbers from 0: 0 and 1 are nobody and the player's people; the Raiders are 2.)
        "species": [[], [], [[game_box(*b) for b in craft.boxes_of("raider")]]],
    }
    write_json(os.path.join(ROOT, "content", "hit_boxes.json"), boxes)
    print("wrote %d models" % (len(MODELS) + len(BODIES)))


if __name__ == "__main__":
    main()
