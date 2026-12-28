"""Builds the world the ark is bound for, far from the Shoal: seas, dry red land, ice at its poles and cloud over it;
and its sun.

    far_world.py <game dir>

Writes <game dir>/models/far_world.glb and far_sun.glb, and far_world_ball.png, the picture the game paints the
world from. They are seen in the last shot of a Fair wind (`landfall` in
scripts/scenes.lua), and the world as the light picture over the right-hand desk of the ark's bridge
(tools/bridge_planet.py). Both are of the set `ships`, as a scene's own bodies: no system of the Shoal has them.

A ball of small triangles, each of one ground: the ground is by the height of a sum of smooth noise, the ice by how
far from the middle it lies, the cloud by noise drawn out along the parallels. Each ground is a run of eight tones
from its night to full in the sun, and its colours are its own, not the shared palette's. The points of one ground
are shared by its triangles, and their normals are the ball's, so it is round.

The sun is Margin's (models/margin_sun.glb), each face at the one colour it has seen from the front (+z). The game takes
its size from it, and paints it from the picture of Margin's sun (models/margin_sun_ball.png). Standard library and numpy; the same on every run.
"""
import json
import math
import os
import random
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import glb_read  # noqa: E402

# (A scene's body is at most 32767 units in radius, and a mesh's scale at most 1000.)
RADIUS = 19.0
CUT = 60
SEED = 31
GROUNDS = {"deep": (26, 74, 110), "sea": (38, 112, 138), "shoal": (84, 160, 160), "sand": (206, 158, 104),
           "land": (168, 98, 58), "high": (118, 66, 48), "ice": (222, 230, 236), "cloud": (236, 232, 226)}
SHADES = (0.03, 0.16, 0.30, 0.44, 0.58, 0.72, 0.86, 1.0)
SHADOW, SUNLIT = (0.42, 0.62, 1.05), (1.10, 1.00, 0.88)


def tone(rgb, shade):
    """The colour of a ground at a shade from 0 to 1: cool and dark in the shadow, warm in the sun."""
    return [max(3, min(255, round(c * (dark + (bright - dark) * shade ** 0.8) * (0.10 + 0.98 * shade ** 0.85))))
            for c, dark, bright in zip(rgb, SHADOW, SUNLIT)]


def unit(v):
    return v / np.sqrt((v * v).sum(-1, keepdims=True))


class Noise:
    """Smooth noise in three dimensions, from -1 to 1, and its sum over octaves, at many places at once."""

    def __init__(self, seed):
        rng = random.Random(seed)
        p = list(range(256))
        rng.shuffle(p)
        self.p = np.array(p + p)
        self.g = unit(np.array([[rng.gauss(0, 1) for _ in range(3)] for _ in range(256)]))

    def at(self, q):
        cell = np.floor(q).astype(np.int64)
        f = q - cell
        cell &= 255
        s = f * f * f * (f * (f * 6 - 15) + 10)
        total = np.zeros(len(q))
        for a in (0, 1):
            for b in (0, 1):
                for c in (0, 1):
                    g = self.g[self.p[self.p[self.p[cell[:, 0] + a] + cell[:, 1] + b] + cell[:, 2] + c]]
                    share = 1.0
                    for axis, one in enumerate((a, b, c)):
                        share = share * (s[:, axis] if one else 1 - s[:, axis])
                    total += share * (g * (f - (a, b, c))).sum(-1)
        return total * 1.5

    def sum(self, q, octaves, scale):
        total, size, most = np.zeros(len(q)), 1.0, 0.0
        for _ in range(octaves):
            total += size * self.at(q * scale)
            most += size
            size *= 0.5
            scale *= 2.03
        return total / most


def globe(n):
    """The triangles of a unit ball (T x 3 x 3), each of an icosahedron's faces cut n ways."""
    g = (1 + math.sqrt(5)) / 2
    p = unit(np.array([(-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g), (0, 1, -g),
                       (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1)]))
    out = []
    for a, b, c in ((0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
                    (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
                    (6, 2, 10), (8, 6, 7), (9, 8, 1)):
        for i in range(n):
            for j in range(n - i):
                corners = [((i, j), (i + 1, j), (i, j + 1))]
                if i + j < n - 1:
                    corners.append(((i + 1, j), (i + 1, j + 1), (i, j + 1)))
                out += [[(p[a] * (n - u - v) + p[b] * u + p[c] * v) / n for u, v in t] for t in corners]
    return unit(np.round(np.array(out), 9))


def grounds_of(faces):
    """What each face is of, by its name in GROUNDS."""
    return grounds_at(unit(faces.sum(axis=1)))


def grounds_at(p):
    """What the ball is of at each of the places p (N x 3, of length 1), by its name in GROUNDS."""
    noise, warp, cloud = Noise(SEED), Noise(SEED + 1), Noise(SEED + 2)
    bent = np.stack([warp.sum(p + shift, 3, 2.0) for shift in ((0, 0, 0), (3, 0, 0), (0, 3, 0))], axis=1)
    height = noise.sum(p + bent * 0.35, 6, 1.6) * 1.9
    names = np.array(["deep", "sea", "shoal", "sand", "land", "high"])
    made = names[np.searchsorted((-0.25, 0.08, 0.16, 0.25, 0.62), height, side="right")]
    drawn = p * (1.0, 2.6, 1.0) + 0.6 * warp.sum(p, 4, 3.1)[:, None]
    made = np.where(np.abs(p[:, 1]) > 0.86 + 0.1 * noise.sum(p, 3, 6.0), "ice", made)
    return np.where(cloud.sum(drawn, 6, 1.9) * 1.7 > 0.36, "cloud", made)


# The side of each of the six squares of a ball's picture (see ball_picture).
BALL_SIDE = 1024


def cube_places(face, side):
    """The places on the unit ball (side*side x 3) the pixels of one side of a cube look at, row by row: the sides
    in the order +x, -x, +y, -y, +z, -z, each as a cube map's."""
    step = (np.arange(side) + 0.5) / side * 2 - 1
    u, v = (a.ravel() for a in np.meshgrid(step, step))
    one = np.ones_like(u)
    xyz = ((one, -v, -u), (-one, -v, u), (u, one, v), (u, -one, -v), (u, -v, one), (-u, -v, -one))[face]
    return unit(np.stack(xyz, axis=1))


def png(pixels, palette):
    """The bytes of a PNG of one byte a pixel into `palette`, a list of colours."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    height, width = pixels.shape
    rows = np.zeros((height, width + 1), np.uint8)
    rows[:, 1:] = pixels
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) + \
        chunk(b"PLTE", bytes(c for colour in palette for c in colour)) + \
        chunk(b"IDAT", zlib.compress(rows.tobytes(), 9)) + chunk(b"IEND", b"")


def ball_picture(at, runs, side=BALL_SIDE):
    """The picture the game paints a ball from (a mesh's "ball"): the six sides of a cube, one under another, each
    `side` pixels square. `at` says what the ball is of at many places, by name; `runs` gives each ground its run of
    eight tones. The palette holds the runs one after another, and a pixel is its ground's brightest tone, so that
    the picture shows the ball in full sun."""
    names = sorted(runs)
    pixels = np.empty((6 * side, side), np.uint8)
    for face in range(6):
        places = cube_places(face, side)
        made = np.concatenate([at(places[i:i + 200000]) for i in range(0, len(places), 200000)])
        for number, name in enumerate(names):
            pixels[face * side:(face + 1) * side].reshape(-1)[made == name] = number * 8 + 7
    return png(pixels, [tone_ for name in names for tone_ in runs[name]])


def sun_faces(path):
    """Margin's sun: its triangles (T x 3 x 3), and for each the colour it has seen from the front."""
    faces, made = [], []
    for part in glb_read.read(path):
        run = part["extras"]["colours"]
        for t in part["triangles"]:
            corners = np.array([part["points"][i] for i in t])
            facing = unit(corners.sum(0))[2]
            step = 0 if facing <= 0 else 1 + min(len(run) - 2, int(facing * (len(run) - 1)))
            faces.append(corners)
            made.append(tuple(run[step]))
    return np.array(faces), made


def glb(name, faces, made, runs, radius=None):
    """The bytes of a binary glTF file: one mesh, a primitive and a material for each of `runs`, a colour run by the
    name its faces have in `made`. With `radius`, how far out each
    ground lies, the mesh is a ball, round; without, its faces are flat."""
    blob, views, accessors, primitives, materials = bytearray(), [], [], [], []

    def view(data, target):
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    for ground in sorted(runs):
        corners = np.round(faces[made == ground].reshape(-1, 3), 6)
        if radius:
            points, order = np.unique(corners, axis=0, return_inverse=True)
            normals = unit(points)
            placed = normals * radius[ground]
        else:
            placed, order = corners, np.arange(len(corners))
            sides = corners.reshape(-1, 3, 3)
            normals = np.repeat(unit(np.cross(sides[:, 1] - sides[:, 0], sides[:, 2] - sides[:, 0])), 3, axis=0)
        first = len(accessors)
        for values, low in ((placed.astype("<f4"), True), (normals.astype("<f4"), False)):
            accessors.append({"bufferView": view(values.tobytes(), 34962), "componentType": 5126, "count": len(values),
                              "type": "VEC3"})
            if low:
                accessors[-1].update(min=[float(v) for v in values.min(0)], max=[float(v) for v in values.max(0)])
        accessors.append({"bufferView": view(order.reshape(-1).astype("<u4").tobytes(), 34963), "componentType": 5125,
                          "count": order.size, "type": "SCALAR"})
        run = runs[ground]
        primitives.append({"attributes": {"POSITION": first, "NORMAL": first + 1}, "indices": first + 2,
                           "material": len(materials), "mode": 4})
        materials.append({"name": ground, "extras": {"colours": run},
                          "pbrMetallicRoughness": {"baseColorFactor": [c / 255 for c in run[-1]] + [1.0],
                                                   "metallicFactor": 0.0, "roughnessFactor": 1.0}})
    doc = {"asset": {"version": "2.0", "generator": "tools/%s" % os.path.basename(sys.argv[0])}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0, "name": name}], "meshes": [{"name": name, "primitives": primitives}],
           "materials": materials, "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode("ascii")
    text += b" " * (-len(text) % 4)
    return struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + \
        text + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)


def main():
    models = os.path.join(sys.argv[1], "models")
    faces = globe(CUT)
    made = grounds_of(faces)
    runs = {name: [tone(rgb, shade) for shade in SHADES] for name, rgb in GROUNDS.items()}
    with open(os.path.join(models, "far_world.glb"), "wb") as f:
        f.write(glb("far_world", faces, made, runs, dict.fromkeys(GROUNDS, RADIUS)))
    with open(os.path.join(models, "far_world_ball.png"), "wb") as f:
        f.write(ball_picture(grounds_at, runs))
    print("far_world %d triangles: %s" % (len(faces), ", ".join("%s %d" % (g, (made == g).sum()) for g in GROUNDS)))
    faces, colours = sun_faces(os.path.join(models, "margin_sun.glb"))
    made = np.array(["c%02x%02x%02x" % c for c in colours])
    with open(os.path.join(models, "far_sun.glb"), "wb") as f:
        f.write(glb("far_sun", faces, made, {"c%02x%02x%02x" % c: [list(c)] for c in colours}))
    print("far_sun %d triangles, %d colours" % (len(faces), len(set(colours))))


if __name__ == "__main__":
    main()
