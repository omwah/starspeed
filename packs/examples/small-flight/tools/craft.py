"""Turns the six models of tools/kenney/ into the pack's own: the courier, the raider, the launched dart, the missile, the
buoy and the dish on Haven's depot. tools/models.py calls it (`parts_of`); it writes nothing itself. Standard library only.

The models are by Kenney (www.kenney.nl), released under CC0 1.0, and lie in tools/kenney/ as they were published:

  craft_speederA.glb, craft_miner.glb, craft_racer.glb   Space Kit 2.0
  satelliteDish_detailed.glb                             Space Kit 2.0
  ammo_rocketModern.glb                                  Weapon Pack 1.0
  buoy.glb                                               Watercraft Kit 2.1

None has a picture of its own to wear: the Space Kit's and the Weapon Pack's have plain colours, and the buoy's picture is
a card of plain swatches, a colour to a face. So what is made of a model is its triangles, each given one of the pack's
materials, and the pack's textures (tools/textures.py, content/model_looks.json) lie on those.
"""
import json
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
KIND = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}


def triangles(name):
    """The triangles of a model: (its material's name, its three points, its texture coordinates' middle)."""
    with open(os.path.join(HERE, "kenney", name + ".glb"), "rb") as f:
        data = f.read()
    length = struct.unpack_from("<I", data, 12)[0]
    doc, blob = json.loads(data[20:20 + length]), data[28 + length:]

    def read(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        form = "<%d%s" % (WIDTH[a["type"]], KIND[a["componentType"]])
        step = view.get("byteStride") or struct.calcsize(form)
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        return [struct.unpack_from(form, blob, start + i * step) for i in range(a["count"])]

    out = []
    # (The nodes' own places only set a model down on its page: each of these is one mesh, about its own middle.)
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            points, uvs = read(prim["attributes"]["POSITION"]), read(prim["attributes"]["TEXCOORD_0"])
            indices = [i[0] for i in read(prim["indices"])]
            for k in range(0, len(indices), 3):
                three = indices[k:k + 3]
                out.append((doc["materials"][prim["material"]]["name"], [points[i] for i in three],
                            tuple(sum(uvs[i][c] for i in three) / 3 for c in (0, 1))))
    return out


def normal_of(p):
    u, v = [p[1][k] - p[0][k] for k in range(3)], [p[2][k] - p[0][k] for k in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    length = sum(a * a for a in n) ** 0.5
    return [a / length for a in n] if length > 1e-9 else None


def guns(points):
    """The raider's: the last of each boom is a gun's barrel, which kicks back into the boom (models/fleet.raiders.json)."""
    return "guns" if all(p[2] < -0.99 for p in points) else None


def dish(points):
    """The dish turns on its stalk: what is above the foot, but for the stalk itself."""
    high = max(p[1] for p in points)
    about = max((p[0] ** 2 + p[2] ** 2) ** 0.5 for p in points)
    return "dish" if high > 0.13 and not (about < 0.075 and high < 0.351) else None


def place(point, model):
    """A point of Kenney's model in the pack's: its middle at the origin, metres, and the nose along +z (`turned`: the
    Space Kit's craft have theirs along -z)."""
    x, y, z = (point[k] - model["middle"][k] for k in range(3))
    return tuple(a * model["scale"] for a in ((-x, y, -z) if model.get("turned") else (x, y, z)))


# What each model is made of. `scale`: metres to one of Kenney's units. `middle`: the point that becomes the origin.
# `paint`: the pack's material for each of Kenney's. `pick`: names the material of a face the paint does not settle, from
# Kenney's name, the face's middle and its normal (Kenney's axes) and its texture coordinates; None leaves it to `paint`.
# `moves`: names the part of the model that a face belongs to and that can be moved by itself (None: the hull).
# `fire`: the material of its engines' fires. `boxes`: what a shot is tested against, each its two corners, in Kenney's
# axes, close about the hull.


def engines(burn, glass, depth):
    """The dark faces of a craft: the far wall of each engine's mouth burns, the walls about it stay dark, and what is
    left is the canopy. `depth` is how far aft the mouths begin."""
    def pick(name, middle, normal, _):
        if name != "dark":
            return None
        if middle[2] < depth:
            return glass
        return burn if normal[2] > 0.9 else "dark"
    return pick


def miner(name, middle, normal, uv):
    """The raider: the ends of the two booms are its guns' hot mouths."""
    if middle[2] < -1.29:
        return "ember"
    return engines("ember", "visor", 1.05)(name, middle, normal, uv)


def buoy(_, middle, normal, uv):
    """The buoy: its picture's red swatches are the paint, the grey one its foot and the pale one its cap, whose
    top is lit."""
    if uv[0] > 0.65:
        return "trim"
    if uv[1] > 0.9:
        return "dark"
    return "burn" if normal[1] > 0.9 else "steel"


CRAFT = {"metal": "hull", "metalDark": "steel", "metalRed": "trim"}
MODELS = {
    "courier": {"from": "craft_speederA", "scale": 5.5, "middle": (0, 0.35, 0), "turned": True, "closed": True, "paint": CRAFT,
                "pick": engines("burn", "glass", 0.8), "fire": "burn", "boxes": [
                    ((-0.25, 0.15, -1.05), (0.25, 0.6, -0.55)),   # the nose
                    ((-0.3, 0.1, -0.55), (0.3, 0.75, 0.15)),      # the cabin
                    ((-0.5, 0.0, 0.15), (0.5, 0.7, 1.05)),        # the body and the engines
                    ((-1.0, 0.08, 0.1), (1.0, 0.32, 0.65)),       # the wings
                ]},
    "raider": {"from": "craft_miner", "scale": 3.6, "middle": (0, 0.32, 0), "turned": True, "closed": True,
               "paint": {"metal": "iron", "metalDark": "soot", "metalRed": "rust"}, "pick": miner, "fire": "ember", "moves": guns,
               "boxes": [
                   ((-0.3, 0.05, -0.4), (0.3, 0.7, 0.0)),         # the cabin
                   ((-0.6, 0.05, 0.0), (0.6, 0.65, 1.3)),         # the body and the engines
                   ((-0.9, 0.3, 0.25), (0.9, 0.5, 0.9)),          # the pods at its sides
                   ((-0.7, 0.05, -1.3), (-0.4, 0.4, 0.0)),        # the booms
                   ((0.4, 0.05, -1.3), (0.7, 0.4, 0.0)),
               ]},
    "dart": {"from": "craft_racer", "scale": 0.8, "middle": (0, 0.35, 0), "turned": True, "closed": True, "paint": CRAFT,
             "pick": engines("burn", "glass", 0.7), "fire": "burn"},
    "missile": {"from": "ammo_rocketModern", "scale": 3.9, "middle": (0, 0.1, 0),
                "paint": {"green": "hull", "gold": "trim", "dark": "steel", "_defaultMat": "steel"}, "pick": None},
    "dish": {"from": "satelliteDish_detailed", "scale": 11.0, "middle": (0, 0, 0), "moves": dish,
             "paint": {"metal": "hull", "metalDark": "iron", "metalRed": "trim", "dark": "dark", "_defaultMat": "dark"}, "pick": None},
    "buoy": {"from": "buoy", "scale": 0.75, "middle": (0, 0.62, 0), "paint": {}, "pick": buoy},
}


def fires(faces, burn):
    """The far walls of a craft's engines, each a rectangle seen from astern, as a fire in the middle of a dark wall. (The
    game lays a glow about a lamp as large as the lamp: one of the whole wall would hide the stern.)"""
    out = {burn: [], "dark": []}
    for side in (-1, 1):
        points = [p for face, _ in faces for p in face if p[0] * side > 0]
        z = points[0][2]
        (x0, x1), (y0, y1) = ((min(p[k] for p in points), max(p[k] for p in points)) for k in (0, 1))
        dx, dy = (x1 - x0) / 4, (y1 - y0) / 4
        # (Corners from astern, going round anticlockwise as seen from there: right is -x.)
        ring = lambda i: [(x1 - i * dx, y0 + i * dy, z), (x0 + i * dx, y0 + i * dy, z), (x0 + i * dx, y1 - i * dy, z),
                          (x1 - i * dx, y1 - i * dy, z)]
        outer, inner = ring(0), ring(1)
        out[burn].append((inner, normal_of(inner)))
        for k in range(4):
            strip = [outer[k], outer[(k + 1) % 4], inner[(k + 1) % 4], inner[k]]
            out["dark"].append((strip, normal_of(strip)))
    return out


def parts_of(name):
    """The parts of the pack's model `name`, as tools/models.py takes them: a colour and its faces, and with `node` the
    part of the model that moves by itself."""
    model = MODELS[name]
    parts = {}
    for kenney, points, uv in triangles(model["from"]):
        normal = normal_of(points)
        if not normal:
            continue
        middle = [sum(p[k] for p in points) / 3 for k in range(3)]
        colour = model["pick"] and model["pick"](kenney, middle, normal, uv)
        placed = [place(p, model) for p in points]
        node = model["moves"](points) if model.get("moves") else None
        parts.setdefault((colour or model["paint"][kenney], node), []).append((placed, normal_of(placed)))
    burn = model.get("fire")
    if burn:
        # (Astern of the middle, that is; the raider's guns are of the same colour, at its bow.)
        hull = parts[burn, None]
        walls = [f for f in hull if f[0][0][2] < 0]
        parts[burn, None] = [f for f in hull if f[0][0][2] >= 0]
        for colour, faces in fires(walls, burn).items():
            parts.setdefault((colour, None), []).extend(faces)
    return [{"colour": colour, "faces": faces, **({"node": node} if node else {})}
            for (colour, node), faces in parts.items() if faces]


def boxes_of(name):
    """The hit boxes of a model: for each its lowest and its highest corner, placed as the model is."""
    out = []
    for ends in MODELS[name]["boxes"]:
        a, b = (place(end, MODELS[name]) for end in ends)
        out.append((tuple(map(min, a, b)), tuple(map(max, a, b))))
    return out
