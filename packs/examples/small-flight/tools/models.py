"""Writes the pack's ship models with the Python standard library alone: no Blender, no other tool.

    python3 tools/models.py

It writes, from the lists of parts below:

  models/<name>.glb        a binary glTF 2 file for each model (flat colours, no pictures)
  models/ships.json        the player's side: the list of meshes the cockpit and the fight draw by number
  models/fleet.raiders.json  the Raiders' own list (their species.json entry names it: "fleet_files")
  content/hit_boxes.json   the boxes shots are tested against, one for each solid part of a model
  models/bodies.json       the bodies of a star system (content/cockpit.json, `scenery`): Haven's moon and depot

A model is a list of parts, each a "frustum": a box whose far end (along the nose) may be a different size from
its near end, so a nose, a wing and a fin are all the same call. glTF's axes are used as they are: +x to the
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


def frustum(colour, z0, z1, near, far=None, y=0.0, x=0.0, solid=True):
    """A part from z0 to z1 (along the nose). `near` and `far` are (width, height) at z0 and z1 (`far` defaults to
    `near`, a plain box); the part's middle is at (x, y). `solid` parts get a hit box."""
    far = far or near
    return {"colour": colour, "z": (z0, z1), "near": near, "far": far, "x": x, "y": y, "solid": solid}


def corners(part):
    """The eight corners: four at z0, then four at z1, each (x, y, z), going round the end the same way."""
    out = []
    for z, (w, h) in zip(part["z"], (part["near"], part["far"])):
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            out.append((part["x"] + sx * w / 2, part["y"] + sy * h / 2, z))
    return out


# Each model: its name and its parts. The player's courier is 12 m long, the raider 9 m.
MODELS = {
    # Model 0 of the player's side: a craft the ship has launched (this pack launches none, but the table needs it).
    "dart": [frustum("hull", -0.8, 0.8, (0.6, 0.4), (0.1, 0.1))],
    # Model 1: the player's courier. Seen only from a craft, or from the outside in the ship viewer.
    "courier": [
        frustum("hull", -6.0, 3.0, (3.2, 2.0), (2.4, 1.6)),                   # the body
        frustum("hull", 3.0, 6.0, (2.4, 1.6), (0.3, 0.3)),                    # the nose
        frustum("glass", 0.5, 3.2, (1.6, 0.8), (1.0, 0.4), y=1.0, solid=False),  # the canopy
        frustum("dark", -3.5, 0.5, (9.0, 0.3), (7.0, 0.3), solid=True),        # the wings
        frustum("trim", -6.4, -6.0, (2.6, 1.4), solid=False),                  # the engine glow
        frustum("dark", -6.0, -3.5, (0.3, 2.6), (0.3, 1.0), y=1.6, solid=True),  # the fin
    ],
    # Model 2: the missile.
    "missile": [frustum("hull", -1.0, 0.6, (0.4, 0.4)), frustum("trim", 0.6, 1.2, (0.4, 0.4), (0.05, 0.05), solid=False)],
    # Models 3, 4 and 5: the raiders' bolt, the courier's bolt and the spark of a glancing blow. Lamps, so thin.
    "foe_bolt": [frustum("foe_bolt", -1.2, 1.2, (0.35, 0.35), (0.1, 0.1))],
    "bolt": [frustum("bolt", -1.5, 1.5, (0.3, 0.3), (0.08, 0.08))],
    "spark": [frustum("bolt", -0.3, 0.3, (0.4, 0.4))],
    # Models 6 to 12: the seven sizes of an explosion.
    "burst": [frustum("fire", -1.0, 1.0, (2.0, 2.0), (0.6, 0.6), solid=False)],
    # Model 13: the buoy a probe leaves.
    "buoy": [frustum("trim", -0.5, 0.5, (0.8, 0.8))],
    # The Raiders' ship (their fleet's model 0x100): a dark arrowhead with a hot gun in the nose.
    "raider": [
        frustum("iron", -4.5, 2.5, (3.0, 1.6), (2.0, 1.2)),                    # the body
        frustum("iron", 2.5, 4.5, (2.0, 1.2), (0.3, 0.3)),                     # the nose
        frustum("ember", -4.8, -4.5, (2.0, 1.0), solid=False),                 # the engine glow
        frustum("dark", -4.0, 0.0, (8.0, 0.3), (3.0, 0.3), solid=True),        # the swept wings
        frustum("ember", 3.0, 4.6, (0.4, 0.4), (0.2, 0.2), y=-0.5, solid=False),  # the gun
    ],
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


# The bodies of Haven. The depot's docking arm points back down the line the courier arrives on (-z), and its port
# (content/cockpit.json, `ports`) is 8 m beyond the arm's collar.
BODIES = {
    "moon": ball(100.0),
    "depot": [
        frustum("hull", -6.0, 12.0, (14.0, 10.0)),                             # the hub
        frustum("dark", -30.0, -6.0, (3.0, 3.0)),                              # the docking arm
        frustum("trim", -32.0, -30.0, (7.0, 7.0)),                             # its collar
        frustum("glass", -6.2, -6.0, (6.0, 1.6), y=2.5, solid=False),          # a lit window over the arm
        frustum("iron", -3.0, 9.0, (5.0, 6.0), x=9.5),                         # a fuel tank
        frustum("iron", -3.0, 9.0, (5.0, 6.0), x=-9.5),                        # and another
        frustum("ember", -32.3, -32.0, (1.0, 1.0), y=4.0, solid=False),        # the arm's lamp
    ],
}


def game_box(part):
    """The part's box in the game's units and axes: x across, y ahead, z up. `from` is the corner with the smallest
    numbers and `size` how long the box is each way."""
    pts = corners(part)
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    g = lambda v: round(v * SCALE)
    return {"from": [g(lo[0]), g(lo[2]), g(lo[1])], "size": [g(hi[0]) - g(lo[0]), g(hi[2]) - g(lo[2]), g(hi[1]) - g(lo[1])]}


def faces(part):
    """The six faces of a frustum, each as its four points (counter-clockwise from outside) and its normal."""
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


def centre_of(parts):
    pts = [p for part in parts for p in corners(part)]
    return [(min(q[i] for q in pts) + max(q[i] for q in pts)) / 2 for i in range(3)]


def pad4(data, fill=b"\0"):
    return data + fill * (-len(data) % 4)


def glb(parts):
    """A binary glTF 2 file of the parts: one mesh, a primitive and a material for each colour."""
    blob, views, accessors, prims, materials = b"", [], [], [], []
    for colour in COLOURS:
        used = [pt for pt in parts if pt["colour"] == colour]
        if not used:
            continue
        points, normals, indices = [], [], []
        for part in used:
            for quad, n in faces(part):
                base = len(points)
                points += quad
                normals += [n] * 4
                indices += [base, base + 1, base + 2, base, base + 2, base + 3]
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
        material = {"name": colour, "pbrMetallicRoughness": {"baseColorFactor": list(COLOURS[colour]) + [1.0], "metallicFactor": 0.0, "roughnessFactor": 1.0}}
        if colour in LAMPS:
            material["emissiveFactor"] = list(COLOURS[colour])
        materials.append(material)
        prims.append({"attributes": {"POSITION": entry["POSITION"], "NORMAL": entry["NORMAL"]}, "indices": entry["indices"], "material": len(materials) - 1})
    doc = {"asset": {"version": "2.0", "generator": "tools/models.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0}], "meshes": [{"primitives": prims}], "materials": materials,
           "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    text = pad4(json.dumps(doc, separators=(",", ":")).encode(), b" ")
    total = 12 + 8 + len(text) + 8 + len(blob)
    return (struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(text), 0x4E4F534A) + text +
            struct.pack("<II", len(blob), 0x004E4942) + blob)


def radius_of(parts):
    """The farthest any corner is from the model's origin, in game units (the list's `radius`)."""
    return max(1, round(max(sum(a * a for a in p) ** 0.5 for part in parts for p in corners(part)) * SCALE))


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
            f.write(glb(parts))

    def listing(entries):
        """The list of meshes: a mesh is a model's file, its `scale` (what each point is multiplied by to be in game
        units) and its `radius`. A mesh used for several sizes (the explosions) is listed once for each."""
        out = []
        for i, (name, times) in enumerate(entries):
            label = "explosion_%d" % (i - 6) if name == "burst" else name
            out.append({"name": label, "file": name + ".glb", "scale": round(SCALE * times, 2),
                        "radius": max(1, round(radius_of(MODELS[name]) * times))})
        return {"meshes": out}

    write_json(os.path.join(ROOT, "models", "ships.json"), listing(SHIPS))
    write_json(os.path.join(ROOT, "models", "fleet.raiders.json"), listing(FLEET))
    far = lambda parts: max(sum(a * a for a in p) ** 0.5 for part in parts for quad, _ in faces(part) for p in quad)
    write_json(os.path.join(ROOT, "models", "bodies.json"), {"meshes": [
        {"name": name, "file": name + ".glb", "scale": SCALE, "radius": round(far(parts) * SCALE)}
        for name, parts in BODIES.items()]})
    boxes = {
        "player": [[], [game_box(p) for p in MODELS["courier"] if p["solid"]]],
        # (By the species' numbers from 0: 0 and 1 are nobody and the player's people; the Raiders are 2.)
        "species": [[], [], [[game_box(p) for p in MODELS["raider"] if p["solid"]]]],
    }
    write_json(os.path.join(ROOT, "content", "hit_boxes.json"), boxes)
    print("wrote %d models" % (len(MODELS) + len(BODIES)))


if __name__ == "__main__":
    main()
