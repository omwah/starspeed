"""Builds the world and the sun of each system of the Shoal as models: what the cockpit could show in
its window in place of the two flat discs, the world turning and lit from its sun.

    bodies3d.py <game dir> [name ...]

Writes <game dir>/models/<name>.glb for the nineteen models of the seven places (or the named ones):
each place's world (Harbour's is `harbour_world`; Shepherd's has its tails as a second model), its
sun (`<place>_sun`), the ark (`ark`), which lies at Harbour's world as a second body of that
place, and the stations of Lectern, Anvil and Shepherd (`<place>_station`: tools/stations.py); and one
model more that is not of the set and that the game does not read, `ark_unfurled`, the ark with her four
sails spread out of the ring (BESIDE);
<game dir>/models/bodies.json (the list of the set `bodies`);
<game dir>/tools/scenery_next.json (the keys the cockpit's `scenery` takes for a world and a sun in
every system, and the staged ones for a place's second body: tools/bodies_pair.md); and
<game dir>/content/stations.json (the stations' record: tools/stations.md). The game draws
the models only where a pack's `scenery` has `models`; a second body is placed only in the fight's own space. How the models are
made, what they hold and what draws them is in tools/bodies3d.md.

Blender is not used. A body is worked out here: a sphere of flat triangles whose points are moved
(craters, a hollow, a lump), with rings, hoops, lanterns and tails built beside it; the ark's shape
comes from ark_mk2.py (her pictures are still ark.py's: bodies3d.md) and the stations' from stations.py. A world's ball is cut fine (some fifteen thousand faces), so that its ground,
its cloud, its seams and the lamps of its night side are drawn by its faces. Every face is given
its colours from the palette by the same noise as the pictures (bodies.py, with a seed for each
place): a colour run, which the game steps through as the face turns to the light, the first entry
the face's colour by night. The file is written directly, so a run gives the same files again. Needs numpy, and scipy and Pillow through bodies.py.
"""
import json
import os
import struct
import sys

sys.dont_write_bytecode = True

import numpy as np

import ark as A
import ark_mk2 as A2
import bodies as B
import detail_levels
import stations as T
import far_world as F
import suns as S

P = B.P
PLACES = B.PLACES
# The models, in the order of the set's list: the ark (Harbour's second body), each other place's
# world (Shepherd's comet has its tails as a second model, which does not turn with it), each
# place's sun, Harbour's world (added after the others, so that their numbers in the set stay what
# they were), and last the three stations (tools/stations.py), one a people.
MODELS = ("ark", "ark_chart", "ark_weld", "ark_chart_weld", "ark_line", "ark_chart_line", "ark_weld_line",
          "ark_chart_weld_line", "margin", "lectern", "anvil", "slag", "shepherd", "shepherd_tail", "lowwater") + \
    tuple(place + "_sun" for place in PLACES) + ("harbour_world",) + \
    tuple(T.BODIES[place]["model"] for place in T.NAMES)
# The ark's models, by the loans brought home to her (ark_mk2.py's LOANS): the first is her as she was found, and the
# place of each is the sum of 1 for the chart, 2 for the weld and 4 for the line, as the game's script counts them.
ARKS = {name: tuple(name.split("_")[1:]) for name in MODELS[:8]}
# Models written beside the set's: not in its list (models/bodies.json), not read by the game. The ark with her
# sails spread, for the day she spreads them.
BESIDE = ("ark_unfurled",)
# The model of the set's list that is not made here: Harbour's world (harbour_world.py), which is round and has colours
# of its own.
ROUND = ("harbour_world",)
# The model of each place's world.
WORLDS = {place: "harbour_world" if place == "harbour" else place for place in PLACES}
# A model's points are in units of the picture's circle: nothing lies further than 1 from the
# origin. The set's list gives the game 100 units to 1 (see bodies3d.md for why that few).
SCALE = 100
# Under this many triangles a model, as the ships are; a world's ball is cut far finer, so that its
# ground is drawn by its faces (WORLD_LIMIT); and the ark, whose rows of windows are a window each, has a
# number of her own (ARK_LIMIT, ark_mk2.py's).
LIMIT = 2000
WORLD_LIMIT = 20000
ARK_LIMIT = A2.LIMIT
# The Orrow's forge is a crowd of boxes on one long foundation, each radiator with its fins (tools/anvil_station.py).
FORGE_LIMIT = 16000
# The Sesh's station has twelve domes, each with a thousand panes of glass and a country in it, which are drawn only near by
# (detail_levels.py's BUILT: a quarter of them where the tug arrives, and fewer from farther off).
DOMES_LIMIT = 120000
# The Vellid's station is three rings with a window for each window, and gardens on them; near by only, as the Sesh's.
RINGS_LIMIT = 200000
# How often each edge of the twenty-sided solid is cut for a world's ball: 20 x FINE x FINE faces,
# each some 3 units across where the world rests in the window.
FINE = 28
# No more colours (materials, each a draw of its own) a model than this.
MOST_COLOURS = 64
# The ramps each place's models are coloured from.
RAMPS = {
    "harbour": ("steel", "paint", "grey", "glow", "dust", "sesh"),
    "margin": ("vellid", "dust", "glow"),
    "lectern": ("vellid", "dust", "glow", "grey", "paint", "go", "ice"),
    "anvil": ("grey", "orrow", "glow", "paint"),
    "slag": ("orrow", "grey", "glow", "ice"),
    "shepherd": ("ice", "sesh", "signal", "glow", "paint", "grey"),
    "lowwater": ("ice", "warden", "steel"),
}
# The seed of each place's noise.
SEEDS = {name: 211 + 41 * at for at, name in enumerate(PLACES)}
# How each place's world is turned and lit, as the ship sees it when it is level and faces it: x to
# the right, y up, z towards the ship. `axis` is the way the model's +y (what it turns about)
# points; `light` is the way to the place's sun, the picture's own (bodies.py: from the left);
# `turn_seconds` is how long one turn takes (0: it lies still); `turned` is how far it is turned
# already when the turn begins, as a share of a whole turn; `still` is a second model that keeps
# its place while the first turns.
LOOKS = {
    "harbour": {"axis": B.HARBOUR_AXIS, "turn_seconds": 480},
    "margin": {"axis": (-0.18, 0.95, 0.25), "turn_seconds": 300},
    "lectern": {"axis": (0.2, 0.9, 0.36), "turn_seconds": 240},
    "anvil": {"axis": (0.1, 0.97, 0.2), "turn_seconds": 360},
    "slag": {"axis": (-0.1, 0.98, 0.15), "turn_seconds": 600},
    "shepherd": {"axis": (0.16, 0.9, 0.4), "turn_seconds": 120, "still": "shepherd_tail"},
    "lowwater": {"axis": (-0.3, 0.88, 0.34), "turn_seconds": 420},
}
for _place, _look in LOOKS.items():
    _look["light"] = B.LIGHTS[_place]
# A place's second body, which lies near its world: its model and how that is turned and lit (as
# LOOKS gives them), its radius in the units of a world's, and where its middle lies from the world's
# middle as a level ship that faces the world sees it: to the right, upward, and towards the ship, for
# a world PLACE_DISTANCE off (the game scales it to the world's distance). The ark's are ark.py's: she
# lies still. Her hit boxes and her dock are her model's (ark_mk2.py).
PLACE_DISTANCE = 50000
SECONDS = {
    "harbour": {"model": "ark", "body_radius": A.BODY["body_radius"],
                "place": A.BODY["place"], "axis": B.ARK_LIES["axis"], "light": B.ARK_LIES["light"],
                "turn_seconds": 0, "turned": B.ARK_LIES["turned"],
                # (her pull on a ship, tools/combat_feel.md; her own hit boxes and where the tug docks, ark_mk2.py)
                "body_mass": A.MASS, "hull": A2.hull(), "dock": A2.DOCK},
}
# The three stations are second bodies too, each at its own people's system (stations.py has their places, boxes
# and docks; tools/stations.md): no disc picture was made for them, and their boxes are in units of 16.
for _name, _body in T.record(B.LIGHTS).items():
    SECONDS[_name] = {"model": _body["model"], "body_radius": _body["body_radius"], "place": _body["place"],
                      "axis": _body["axis"], "light": B.LIGHTS[_name], "turn_seconds": _body["turn_seconds"],
                      "turned": _body["turned"] / 65536.0, "body_mass": _body["body_mass"],
                      "hull_unit": _body["hull_unit"], "hull": _body["hull"], "dock": _body["dock"]}
# How long a sun's one turn takes. A sun is lit from the ship ("eye"): bright in its middle, darker
# to its limb.
SUN_TURN_SECONDS = 900
# The pair: how many degrees the sun stands from the world, on the world's lit side (the ship's left
# when it is level), and the radius a sun and a world are given in the world's units (the disc's
# radius is that times the view's focal length over the distance).
SUN_OFFSET_DEGREES = 25
# A place whose sun stands nearer than that: Anvil's world lies so far to the left of a ship that
# has just arrived that its sun would be cut by the window's edge.
SUN_OFFSETS = {"anvil": 21}
SUN_RADIUS = 1700
WORLD_RADIUS = 5000
# A lit face's colours, darkest first: the entry it has turned from the light, then the four it
# steps through as it turns to face it. Each is this share of the face's own place on its ramp.
STEPS = (0.16, 0.4, 0.62, 0.82, 1.0)
# The same for a sun's face, lit from the ship: from its limb to its middle.
SUN_STEPS = (0.42, 0.56, 0.74, 0.88, 1.0)
# The same for each of the eight tones of a sun's picture, between which its light moves evenly.
SUN_TONES = tuple(np.interp((np.arange(8) - 0.5) / 7, (-0.07, 0.125, 0.375, 0.625, 0.875), SUN_STEPS))
# How many brightnesses the grain of a sun's picture has (a ball's picture has 32 grounds at most), and the pixels of
# each side of its cube.
SUN_GROUNDS, SUN_SIDE = 32, 512


def unit(v):
    v = np.asarray(v, dtype=np.float64)
    return v / np.sqrt((v * v).sum(-1, keepdims=True))


def whole(x):
    return int(np.floor(float(x) + 0.5))


class Frame:
    """A model's own axes as the ship sees them at the start of a turn: +y along `axis`, +z turned
    to the ship as far as that allows, +x to the right."""

    def __init__(self, axis):
        y = unit(axis)
        to_ship = np.array([0.0, 0.0, 1.0])
        z = unit(to_ship - (to_ship * y).sum() * y)
        self.axes = np.stack([np.cross(y, z), y, z])

    def model(self, seen):
        """A direction or place as the ship sees it, in the model's axes."""
        return np.asarray(seen, dtype=np.float64) @ self.axes.T

    def seen(self, model):
        """A direction or place of the model, as the ship sees it."""
        return np.asarray(model, dtype=np.float64) @ self.axes


# ---------------------------------------------------------------------------------------------
# Colours: the palette entries a face steps through
# ---------------------------------------------------------------------------------------------
def entry(name, t):
    """The palette entry a ramp has at `t` (0 its darkest, 1 its lightest)."""
    first, count = P["ramps"][name]
    return first + min(count - 1, max(0, whole(float(t) * (count - 1))))


def lit(name, t, night=None):
    """A face lit by the place's sun: its entry turned away (or `night`), and four in the light."""
    first, count = P["ramps"][name]
    top = min(count - 1, max(1, whole(float(t) * (count - 1))))
    out = tuple(first + whole(top * k) for k in STEPS)
    return (night,) + out[1:] if night is not None else out


def speckle(seed, count, amount=0.05):
    """A little noise for each of `count` faces' tones, the same every time: it breaks the edge
    between two entries of a ramp into a scatter of both."""
    return (B.numbers(seed, count)[:, 0].astype(np.float64) - 0.5) * amount


def steady(name, t):
    """A face that shows one colour however it is lit: a lamp, a fire, a tail, or a face whose
    light is worked out here because the game's one light is not the one it has."""
    return (entry(name, t),)


def lantern(mesh, name, t):
    """A lamp or a fire of `mesh` that gives light of its own: one colour however it is lit, with a
    soft glow about it in the game (its material is emissive)."""
    mat = steady(name, t)
    mesh.lamps.add(mat)
    return mat


def lamp(glow, ground):
    """A face that is a lit window by night and its ground by day."""
    return (entry("glow", glow), entry("glow", glow * 0.72)) + tuple(ground[2:])


def sun_face(name, t, dark, bright):
    """A sun's face, lit from the ship: `dark` and `bright` are the places on the ramp `name` of the
    dullest and brightest face's middle."""
    first, count = P["ramps"][name]
    t = whole(min(1.0, max(0.0, float(t))) * 10) / 10            # (eleven tones, to keep the colours few)
    top = (dark + (bright - dark) * t) * (count - 1)
    return tuple(first + min(count - 1, max(0, whole(top * k))) for k in SUN_STEPS)


# ---------------------------------------------------------------------------------------------
# Shapes
# ---------------------------------------------------------------------------------------------
class Mesh:
    """Triangles, each with the palette entries it steps through."""

    def __init__(self):
        self.tris = []
        self.mats = []
        self.lamps = set()          # (the colours of one entry that are lamps: they glow)

    def add(self, tris, mats, away_from=None, facing=None):
        """Adds triangles (... x 3 x 3), turned so that each faces away from the point `away_from`
        (one, or one a triangle) or the way `facing` points. `mats` is one colour run or one a
        triangle. A triangle with no area is left out."""
        tris = np.asarray(tris, dtype=np.float64).reshape(-1, 3, 3).copy()
        if isinstance(mats, tuple):
            mats = [mats] * len(tris)
        normal = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        if away_from is not None:
            out = tris.mean(axis=1) - np.asarray(away_from, dtype=np.float64)
        else:
            out = np.broadcast_to(np.asarray(facing, dtype=np.float64), normal.shape)
        flip = (normal * out).sum(-1) < 0
        tris[flip] = tris[flip][:, ::-1]
        for t, m, n in zip(tris, mats, normal):
            if np.sqrt((n * n).sum()) > 1e-9:
                self.tris.append(t)
                self.mats.append(tuple(int(e) for e in m))


def icosphere(freq):
    """The directions of a sphere's triangles (T x 3 x 3): each face of a twenty-sided solid cut
    into freq x freq, pushed out to the sphere. 20 x freq x freq triangles."""
    t = (1 + 5 ** 0.5) / 2
    v = np.array([(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
                  (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)], dtype=np.float64)
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
             (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
             (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    out = []
    for ia, ib, ic in faces:
        a, b, c = v[ia], v[ib], v[ic]

        def p(i, j):
            return a + (b - a) * (i / freq) + (c - a) * (j / freq)

        for i in range(freq):
            for j in range(freq - i):
                out.append((p(i, j), p(i + 1, j), p(i, j + 1)))
                if j < freq - i - 1:
                    out.append((p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)))
    return unit(np.array(out))


def parallels(rows, cols):
    """The directions of a sphere's triangles cut along its parallels and meridians about +y
    (T x 3 x 3), with each triangle's row (0 at the south pole) and its place along the row. A
    band round the axis is then a row of faces. 2 x (rows - 1) x cols triangles."""
    lat = np.linspace(-np.pi / 2, np.pi / 2, rows + 1)
    lon = np.linspace(0, 2 * np.pi, cols + 1)

    def p(i, j):
        return (np.cos(lat[i]) * np.sin(lon[j]), np.sin(lat[i]), np.cos(lat[i]) * np.cos(lon[j]))

    out, row, col = [], [], []
    for i in range(rows):
        for j in range(cols):
            a, b, c, d = p(i, j), p(i, j + 1), p(i + 1, j + 1), p(i + 1, j)
            for tri, there in (((a, b, d), i > 0), ((b, c, d), i < rows - 1)):
                if there:
                    out.append(tri)
                    row.append(i)
                    col.append(j)
    return unit(np.array(out)), np.array(row), np.array(col)


def middles(dirs):
    """The direction of each triangle's middle (T x 3), for the noise."""
    return unit(dirs.mean(axis=1)).astype(np.float32)


def craters(dirs, seed, count, small, large, depth=0.16):
    """Craters on a sphere: how far each direction's point is moved in or out, in radii (a bowl
    with a raised rim), and how much darker a floor is."""
    dirs = np.asarray(dirs, dtype=np.float64)
    moved = np.zeros(dirs.shape[:-1])
    floor = np.zeros(dirs.shape[:-1])
    for u, v, w, q in B.numbers(seed, count).astype(np.float64):
        z = 2 * u - 1
        a = 2 * np.pi * v
        c = np.array([np.sqrt(1 - z * z) * np.cos(a), np.sqrt(1 - z * z) * np.sin(a), z])
        size = small + (large - small) * w ** 3
        t = np.sqrt(((dirs - c) ** 2).sum(-1)) / size
        bowl = np.where(t < 0.8, -(1 - (t / 0.8) ** 2), 0.0)
        rim = np.where((t >= 0.8) & (t < 1.3), 0.4 * np.sin(np.pi * (np.clip(t, 0.8, 1.3) - 0.8) / 0.5), 0.0)
        moved += (bowl + rim) * size * depth * (0.6 + 0.8 * q)
        floor += B.smooth(1.0, 0.7, t) * (0.05 + 0.08 * q)
    return moved, floor


def solid(mesh, points, faces, mat):
    """A solid with flat faces that bulges everywhere, from its corners and its faces' corners."""
    points = np.asarray(points, dtype=np.float64)
    mesh.add([[points[i] for i in f] for f in faces], mat, away_from=points.mean(axis=0))


def bead(mesh, at, size, mat, up=(0.0, 1.0, 0.0), tall=1.0, sides=4):
    """A lantern: two pyramids base to base, `size` across and `tall` times that high."""
    up = unit(up)
    side = unit(np.cross(up, (0.3, 0.2, 0.9)))
    other = np.cross(up, side)
    at = np.asarray(at, dtype=np.float64)
    ring = [at + size * (np.cos(2 * np.pi * k / sides) * side + np.sin(2 * np.pi * k / sides) * other)
            for k in range(sides)]
    top, foot = at + up * size * tall, at - up * size * tall
    faces = []
    for k in range(sides):
        faces += [(ring[k], ring[(k + 1) % sides], top), (ring[(k + 1) % sides], ring[k], foot)]
    mesh.add(faces, mat, away_from=at)


def bulb(mesh, at, size, mat, tall=1.0, sides=8, rows=4):
    """A paper bulb: a small ball of `sides` by `rows` faces, `size` across its middle and `tall`
    times that high, its axis along +y."""
    at = np.asarray(at, dtype=np.float64)

    def p(i, j):
        lat = -np.pi / 2 + np.pi * i / rows
        lon = 2 * np.pi * j / sides
        return at + size * np.array([np.cos(lat) * np.sin(lon), tall * np.sin(lat), np.cos(lat) * np.cos(lon)])

    faces = []
    for i in range(rows):
        for j in range(sides):
            a, b, c, d = p(i, j), p(i, j + 1), p(i + 1, j + 1), p(i + 1, j)
            if i > 0:
                faces.append((a, b, d))
            if i < rows - 1:
                faces.append((b, c, d))
    mesh.add(faces, mat, away_from=at)


def hoop(mesh, axis, radius, tube, segments, mat_of, sides=3, present=None):
    """A hoop about the origin whose axis is `axis`: a tube of `sides` flat sides. `mat_of(angle)`
    gives a segment's colours."""
    a = unit(axis)
    e1 = unit(np.cross(a, (0.31, 0.17, 0.93)))
    e2 = np.cross(a, e1)
    rings, mids = [], []
    for i in range(segments):
        ang = 2 * np.pi * i / segments
        out = np.cos(ang) * e1 + np.sin(ang) * e2
        mids.append(radius * out)
        rings.append([radius * out + tube * (np.cos(2 * np.pi * j / sides + 0.5) * out
                                             + np.sin(2 * np.pi * j / sides + 0.5) * a) for j in range(sides)])
    for i in range(segments):
        if present is not None and not present(i):
            continue
        n = (i + 1) % segments
        mat = mat_of(2 * np.pi * (i + 0.5) / segments)
        for j in range(sides):
            k = (j + 1) % sides
            mesh.add([(rings[i][j], rings[n][j], rings[n][k]), (rings[i][j], rings[n][k], rings[i][k])], mat,
                     away_from=(mids[i] + mids[n]) / 2)
    return e1, e2


def streamer(mesh, path, widths, mats, sides=3):
    """A tail's streamer: a tube along `path` whose half width at each point is `widths` (the last
    0: it ends in a point), each stretch in its own colours."""
    path = np.asarray(path, dtype=np.float64)
    along = unit(path[-1] - path[0])
    u = unit(np.cross(along, (0.21, 0.93, 0.31)))
    v = np.cross(along, u)
    rings = [[c + w * (np.cos(2 * np.pi * j / sides) * u + np.sin(2 * np.pi * j / sides) * v) for j in range(sides)]
             for c, w in zip(path, widths)]
    mesh.add([(rings[0][0], rings[0][j], rings[0][j + 1]) for j in range(1, sides - 1)], mats[0], facing=-along)
    for i in range(len(path) - 1):
        for j in range(sides):
            k = (j + 1) % sides
            mesh.add([(rings[i][j], rings[i + 1][j], rings[i + 1][k]), (rings[i][j], rings[i + 1][k], rings[i][k])],
                     mats[i], away_from=(path[i] + path[i + 1]) / 2)


def ground(dirs, radius, moved=None):
    """A sphere's triangles from their directions: each point `radius` out, and `moved` radii more."""
    r = radius * (1 + (moved if moved is not None else 0.0))
    return dirs * (r[..., None] if np.ndim(r) else r)


# ---------------------------------------------------------------------------------------------
# The seven places
# ---------------------------------------------------------------------------------------------
def sun_tone(place, c):
    """How bright a place's sun is at each of the places c (N x 3, of length 1), 0 to 1: grained, with spots."""
    look, seed = S.SUNS[place], S.SEEDS[place]
    busy = look["busy"]
    f1, f2, _ = B.cells(c * 5.0 * busy + seed, seed + 1)
    grain = B.smooth(0.02, 0.24, f2 - f1)
    wash = B.fbm(c * 2.2 + seed, seed + 2, 3)
    tone = (0.8 + 0.2 * grain) + 0.3 * (wash - 0.5)
    for u, v, w, q in B.numbers(seed + 3, 2 * len(look["spots"])).astype(np.float64):
        z = 2 * u - 1
        a = 2 * np.pi * v
        at = np.array([np.sqrt(1 - z * z) * np.cos(a), np.sqrt(1 - z * z) * np.sin(a), z])
        size = 0.16 + 0.2 * w
        away = np.sqrt(((c - at) ** 2).sum(-1))
        tone = tone * (1 - 0.4 * B.smooth(size * 1.7, size * 1.1, away)) * (1 - 0.7 * B.smooth(size, size * 0.7, away))
    return np.clip(tone, 0, 1)


def sun_picture(place):
    """models/<place>_sun_ball.png: the picture the game paints a place's sun from, a smooth ball. A ground is a
    brightness of the grain, and its eight tones go from the limb to the middle, along the sun's ramp."""
    look = S.SUNS[place]
    runs = {}
    for k in range(SUN_GROUNDS):
        top = look["dark"] + (look["bright"] - look["dark"]) * k / (SUN_GROUNDS - 1)
        runs["t%02d" % k] = [[whole(v * 255) for v in B.ramp(look["ramp"], top * share)] for share in SUN_TONES]
    names = np.array(sorted(runs))
    return F.ball_picture(lambda p: names[np.round(sun_tone(place, p) * (SUN_GROUNDS - 1)).astype(int)], runs, SUN_SIDE)


def a_sun(place):
    """A place's sun: a ball as wide as the sun's own disc in its picture (suns.py), which swells
    and sinks a little, grained, with spots; its faces step from their limb colour to their middle
    colour as they turn to the ship. It has no corona: a model has nothing see-through. (The game takes
    its size from this, and paints it from sun_picture.)"""
    look, seed = S.SUNS[place], S.SEEDS[place]
    busy = look["busy"]
    dirs = icosphere(8)
    lumps = B.fbm(dirs.astype(np.float32) * 2.4 * busy + seed, seed + 7, 3).astype(np.float64)
    mesh = Mesh()
    tone = sun_tone(place, middles(dirs))
    mesh.add(ground(dirs, look["disc"], 0.04 * busy * (lumps - 0.5)),
             [sun_face(look["ramp"], t, look["dark"], look["bright"]) for t in tone], away_from=(0, 0, 0))
    return mesh


def near(c, at, size):
    """Which of the directions `c` lie within `size` of the direction `at`."""
    return ((c - np.asarray(at, dtype=np.float64)) ** 2).sum(-1) < size * size


def once_each(tris):
    """The triangles of `tris` with each place's triangle once: one whose corners are those of a triangle before it
    (a plate ark_mk2.py makes with a face each way, as the bulkheads and the stringers in her wound are) is left
    out, and the indices of those kept. The game's painters draw every face from both sides and keep, of two that
    lie in one place, the one drawn first, as her pictures do (bodies.py's `raster`): the second is never seen.
    On a GPU the two faces' depths can differ in their last bits, from pixel to pixel and from frame to frame, and
    the second, the other way lit, showed through the first by turns."""
    seen, kept = set(), []
    for k, t in enumerate(tris):
        key = tuple(sorted(tuple(np.round(np.asarray(p, dtype=np.float64), 9)) for p in t))
        if key not in seen:
            seen.add(key)
            kept.append(k)
    return np.array([tris[k] for k in kept]), kept


def harbour(frame, seed):
    """Harbour's second body, the ark Patient Hand (ark_mk2.py has her shape), as each set of loans leaves her: a face
    of hers is lit by the sun, a lamp shows one colour however it is lit. (The world she lies at is
    harbour_world.py's.)"""
    made = {}
    # (Her sails are spread only as she leaves, with all three loans home.)
    for name in tuple(ARKS) + BESIDE:
        parts = A2.build(1, sails=name in BESIDE, loans=ARKS.get(name, A2.LOANS))
        mesh = Mesh()
        tris, kept = once_each(parts.tris)
        mats = [colours_of(mesh, parts.mats[k]) for k in kept]
        mesh.add(tris, mats, facing=np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]))
        made[name] = mesh
    return made


def margin(frame, seed):
    """Margin: a small pale moon, pocked, with dark seas, and the lanterns of the Vellid copy
    houses: nine lit places joined by dotted lit walks, which are faces of its ground that are
    lamps by night and the ground's colour by day."""
    r = 0.8
    dirs = icosphere(FINE)
    moved, _ = craters(dirs, seed, 60, 0.07, 0.36)
    c = middles(dirs)
    _, floor = craters(c, seed, 60, 0.07, 0.36)
    rough = B.fbm(c * 5.0 + 3, seed + 1, 5)
    grain = B.fbm(c * 13.0 + 6, seed + 5, 3)
    seas = B.smooth(0.48, 0.62, B.fbm(B.turned(c, 20, 30) * 1.7 + 9, seed + 2, 4))
    tone = np.clip(0.93 - 0.34 * seas - floor + 0.1 * (rough - 0.5) + 0.08 * (grain - 0.5), 0, 1) \
        + speckle(seed + 7, len(c))
    # the lanterns of the copy houses: thirteen lit places on the side that is in the dark when
    # the turn begins, the nearer ones joined in pairs by a dotted lit walk
    c64 = c.astype(np.float64)
    houses = []
    for u, v, w, q in B.numbers(seed + 11, 40).astype(np.float64):
        x, y = 0.08 + 0.62 * u, -0.66 + 1.32 * v
        if x * x + y * y < 0.7 * 0.7 and all((x - hx) ** 2 + (y - hy) ** 2 > 0.15 ** 2 for hx, hy, _ in houses):
            houses.append((x, y, 0.03 + 0.03 * w))
        if len(houses) == 13:
            break
    at = [unit(frame.model((x, y, np.sqrt(r * r - x * x - y * y)))) for x, y, _ in houses]
    lamps = np.zeros(len(c))
    joined = set()
    for k, d in enumerate(at):
        away = [np.sqrt(((d - e) ** 2).sum()) if n != k else 9.0 for n, e in enumerate(at)]
        n = int(np.argmin(away))
        if away[n] < 0.4 and (n, k) not in joined and not any(k in pair or n in pair for pair in joined):
            joined.add((k, n))
            for t in np.linspace(0.2, 0.8, max(2, whole(away[n] / 0.07))):
                lamps = np.maximum(lamps, 0.72 * near(c64, unit(d + (at[n] - d) * t), 0.022))
    for d, (_, _, size) in zip(at, houses):
        lamps = np.maximum(lamps, 0.9 * near(c64, d, size))
    earth = lit("vellid", 0.8)
    mats = [lamp(g, earth) if g > 0 else lit("vellid", t, night=entry("dust", 0.1 if s > 0.5 else 0.14))
            for t, s, g in zip(tone, seas, lamps)]
    mesh = Mesh()
    mesh.add(ground(dirs, r, moved), mats, away_from=(0, 0, 0))
    return {"margin": mesh}


def lectern(frame, seed):
    """Lectern: the library-world banded in lilac cloud (a ball cut along its parallels, so a band
    is a row of faces), the lamps of the stacks ruled along its parallels, which show on its night
    side, the necklace of archive lanterns round its middle and the great lantern on it."""
    r = 0.6
    dirs, row, col = parallels(64, 128)
    c = middles(dirs)
    world = c[:, [0, 2, 1]]                                     # (the noise takes the axis as its z)
    swirl = B.fbm(world * (2.2, 2.2, 5.0) + 4, seed, 4) - 0.5
    lat = world[..., 2] + 0.1 * swirl
    bands = B.fbm(np.stack([lat * 9.0, world[..., 0] * 0.4, world[..., 1] * 0.4], -1) + 11, seed + 1, 3, gain=0.4)
    wisps = B.fbm(world * (3.5, 3.5, 16.0) + 2 * swirl[..., None], seed + 2, 4)
    ovals = B.smooth(0.7, 0.8, B.fbm(world * (3.0, 3.0, 7.0) + 9, seed + 6, 3))
    tone = np.clip(0.68 + 1.7 * (bands - 0.5) + 0.2 * (wisps - 0.5) + 0.25 * ovals, 0.25, 1) + speckle(seed + 7, len(c))
    tint = B.smooth(0.47, 0.55, B.fbm(np.stack([lat * 5.3, lat * 0 + 2, lat * 0 + 5], -1), seed + 3, 3))
    # the stacks: districts of the night side, ruled: every third row of faces is a row of lamps,
    # lit two faces in three along it
    patch = B.smooth(0.4, 0.56, B.fbm(world * 2.2 + 6, seed + 5, 3))
    cell = (row // 3) * 4096 + col // 4
    lot = B.numbers(seed + 4, int(cell.max()) + 1)[:, 0][cell]
    ruled = (row % 3 == 1) & (np.abs(world[..., 2]) < 0.9) & (col % 4 != 3)
    mats = []
    for t, k, p, q, on in zip(tone, tint, patch, lot, ruled):
        face = lit("dust", t * 0.92, night=entry("dust", 0.1)) if k > 0.5 else lit("vellid", t, night=entry("dust", 0.12))
        if on and q < 0.85 * p:                                 # (a lamp's day colours are one tone of its ground's)
            face = lamp((0.6, 0.78, 0.96)[whole(q * 997) % 3], lit("dust" if k > 0.5 else "vellid", 0.7))
        mats.append(face)
    mesh = Mesh()
    mesh.add(ground(dirs, r), mats, away_from=(0, 0, 0))
    beads = 26
    for k in range(1, beads):
        a = 2 * np.pi * k / beads
        big = k % 4 == 0
        bead(mesh, (0.87 * np.sin(a), 0, 0.87 * np.cos(a)), 0.02 if big else 0.014,
             lantern(mesh, "glow", 0.78 if big else 0.66))
    # the great lantern, where the necklace's first bead would be: three paper bulbs of one size,
    # one over another with a gap between, as on a cord
    for dy, glow in ((-0.12, 0.72), (0.0, 0.84), (0.12, 0.95)):
        bulb(mesh, (0, dy, 0.87), 0.045, lantern(mesh, "glow", glow), tall=0.86)
    return {"lectern": mesh}


def anvil(frame, seed):
    """Anvil: the Orrow's grey moon with a great hollow bitten out of it, the forge fire at the
    hollow's bottom, forge lights round its lip, and fire in the seams of the crust near it. The
    fire and the lights show one colour however they are lit, and glow."""
    r = 0.76
    bite_dir = unit(frame.model((0.74, 0.34, 0.5)))
    bite, bite_r = bite_dir * (r * 1.02), r * 0.47
    dirs = icosphere(FINE)
    moved, _ = craters(dirs, seed + 2, 30, 0.07, 0.28)
    pts = ground(dirs, r, moved)
    # a point inside the bite goes back along its own line to the bite's far wall
    inside = ((pts - bite) ** 2).sum(-1) < bite_r ** 2
    along = (dirs * bite).sum(-1)
    wall = along - np.sqrt(np.clip(along ** 2 - (bite * bite).sum() + bite_r ** 2, 0, None))
    pts = np.where(inside[..., None], dirs * wall[..., None], pts)
    hollow = inside.all(axis=1)
    at = pts.mean(axis=1)
    floor_at = bite_dir * (r * 1.02 - bite_r)
    heat = np.sqrt(((at - floor_at) ** 2).sum(-1))
    close = np.clip(1 - heat / (r * 1.45), 0, 1)
    c = middles(dirs)
    rough = B.fbm(c * 4.5 + 2, seed, 5)
    grain = B.fbm(c * 12.0 + 4, seed + 8, 3)
    p1, p2, plate = B.cells(c * 3.1 + 5, seed + 1)
    _, floor = craters(c, seed + 2, 30, 0.07, 0.28)
    seam = p2 - p1
    cracked = (seam < 0.012 + 0.035 * close) & (close > 0.3) & (B.fbm(c * 2.3 + 8, seed + 3, 3) + 0.5 * close > 0.62)
    forge = np.clip(1 - heat / (bite_r * 1.25), 0, 1)
    rills = B.fbm(at.astype(np.float32) * 14.0, seed + 4, 3)
    tone = np.clip(0.72 + 0.14 * (rough - 0.5) + 0.22 * (plate - 0.5) + 0.1 * (grain - 0.5) - floor, 0.1, 1) \
        + speckle(seed + 7, len(c))
    # the forge lights: fourteen places round the hollow's lip
    side = unit(np.cross(bite_dir, (0.2, 0.3, 0.93)))
    up = np.cross(bite_dir, side)
    lights = np.zeros(len(c), dtype=bool)
    c64 = c.astype(np.float64)
    for k, (u, v, w, q) in enumerate(B.numbers(seed + 6, 14).astype(np.float64)):
        a = 2 * np.pi * (k + u * 0.6) / 14
        lean = 0.52 + 0.1 * v
        lights |= near(c64, unit(bite_dir * np.cos(lean) + (side * np.cos(a) + up * np.sin(a)) * np.sin(lean)), 0.032)
    mesh = Mesh()
    mats = []
    for k in range(len(c)):
        if hollow[k]:
            if forge[k] > 0.72:
                mats.append(lantern(mesh, "glow", 0.3 + 0.68 * ((forge[k] - 0.42) / 0.58) ** 1.2 + 0.06 * (rills[k] - 0.5)))
            elif forge[k] > 0.42:
                mats.append(steady("orrow", 0.45 + 0.55 * (forge[k] - 0.42) / 0.3 + 0.1 * (rills[k] - 0.5)))
            else:
                mats.append(lit("orrow", 0.2 + 0.5 * forge[k], night=entry("orrow", 0.12 + 0.3 * forge[k])))
        elif lights[k]:
            mats.append(lantern(mesh, "glow", 0.9))
        elif cracked[k]:
            mats.append(steady("orrow", 0.7 + 0.3 * close[k]))
        elif 0.12 + 0.3 * plate[k] + 0.3 * close[k] > 0.52:
            mats.append(lit("orrow", tone[k] * 0.72, night=entry("grey", 0.04)))
        else:
            mats.append(lit("grey", tone[k] * 0.9, night=entry("grey", 0.06)))
    mesh.add(pts, mats, away_from=(0, 0, 0))
    return {"anvil": mesh}


def slag(frame, seed):
    """Slag: the Orrow's ore ground: a scorched world of iron-red and grey plates worked into pits,
    slag running in the seams between them (one colour however it is lit, so it shows by night,
    and it glows) and old ice at its pole."""
    r = 0.8
    dirs = icosphere(FINE)
    moved, _ = craters(dirs, seed + 24, 26, 0.07, 0.24)
    c = middles(dirs)
    _, floor = craters(c, seed + 24, 26, 0.07, 0.24)
    rough = B.fbm(c * 3.6 + 1, seed + 20, 5)
    grain = B.fbm(c * 12.0 + 3, seed + 26, 3)
    f1, f2, plate = B.cells(c * 3.4 + 2, seed + 21)
    pole = unit(frame.model((-0.42, 0.8, 0.42)))
    polar = (c * pole).sum(-1) + 0.12 * (rough - 0.5)
    cap = polar > 0.83
    shards = (polar > 0.7) & ~cap & (B.fbm(c * 9.0 + 5, seed + 25, 3) > 0.62)   # (the old ice, broken at its edge)
    hot = B.smooth(0.36, 0.6, B.fbm(c * 1.9 + 7, seed + 22, 3))
    tone = np.clip(0.62 + 0.3 * (rough - 0.5) + 0.2 * (plate - 0.5) + 0.12 * (grain - 0.5) - floor, 0.15, 1) \
        + speckle(seed + 27, len(c))
    mesh = Mesh()
    mats = []
    for k in range(len(c)):
        if cap[k] or shards[k]:
            mats.append(lit("ice", 0.66 + 0.3 * rough[k], night=entry("ice", 0.12)))
        elif f2[k] - f1[k] < 0.022 and hot[k] > 0.5:
            mats.append(lantern(mesh, "glow", 0.36 + 0.36 * B.smooth(0.022, 0.0, f2[k] - f1[k])))
        elif plate[k] > 0.45:
            mats.append(lit("orrow", tone[k] * 0.8, night=entry("grey", 0.04)))
        else:
            mats.append(lit("grey", tone[k] * 0.85, night=entry("grey", 0.06)))
    mesh.add(ground(dirs, r, moved), mats, away_from=(0, 0, 0))
    return {"slag": mesh}


def shepherd(frame, seed):
    """Shepherd: a lump of a comet in a Sesh riding-ring (three hoops, lamps round the outer one,
    which glow), and, keeping their place while it turns, its two tails going off away from the
    green sun (to the ship's right)."""
    dirs = icosphere(14)
    d32 = dirs.astype(np.float32)
    lump = 0.8 + 0.5 * (B.fbm(d32 * 1.3 + 2, seed + 3, 3).astype(np.float64) - 0.3) \
        + 0.16 * (B.fbm(d32 * 3.1 + 5, seed + 4, 3).astype(np.float64) - 0.5)
    moved, _ = craters(dirs, seed + 6, 7, 0.3, 0.6, depth=0.3)
    c = middles(dirs)
    rough = B.fbm(c * 3.2 + 4, seed + 4, 5)
    _, _, facet = B.cells(c * 2.6 + 1, seed + 5)
    dirt = B.smooth(0.52, 0.66, B.fbm(c * 2.1 + 9, seed + 7, 4))       # (dark dust lying on the ice)
    tone = np.clip(0.9 + 0.3 * (rough - 0.5) + 0.3 * (facet - 0.5) - 0.3 * dirt, 0.3, 1) + speckle(seed + 8, len(c))
    comet = Mesh()
    comet.add(dirs * (0.25 * (lump + moved))[..., None],
              [lit("ice", t, night=entry("sesh", 0.22 + 0.2 * f)) for t, f in zip(tone, facet)], away_from=(0, 0, 0))
    hoops = [((0.5, 0.78, 0.38), 0.36), ((-0.42, 0.8, 0.42), 0.46), ((0.16, 0.9, 0.4), 0.56)]
    for k, (axis, radius) in enumerate(hoops):
        e1, e2 = hoop(comet, frame.model(axis), radius, 0.014, 40, lambda a: lit("paint", 0.6 + 0.25 * np.cos(a * 2)),
                      sides=4)
        if k == 2:
            for n in range(14):
                a = 2 * np.pi * (n + 0.5) / 14
                bead(comet, radius * (np.cos(a) * e1 + np.sin(a) * e2), 0.02, lantern(comet, "glow", 0.82))
    # the tails, straight away from the sun: nine streamers of dust that spread and bend, and a
    # thin straight one of gas a little off them
    away = unit(frame.model(-np.asarray(LOOKS["shepherd"]["light"])))
    bend = unit(np.cross(unit(frame.model((0.0, 0.0, 1.0))), away))        # (up, as the picture's dust bends)
    out = np.cross(away, bend)
    tail = Mesh()
    count = 9
    rows = B.numbers(seed + 9, count).astype(np.float64)
    for k, (u, v, w, q) in enumerate(rows):
        a = 2 * np.pi * k / count
        spread = 0.05 + 0.22 * (0.4 + 0.6 * u)
        reach = 0.7 + 0.27 * v
        steps = np.linspace(0, 1, 11)
        path = []
        for s in steps:
            wide = spread * (0.25 + 0.75 * s)
            path.append(away * (0.1 + (reach - 0.1) * s) + bend * (np.cos(a) * wide + 0.3 * s * s)
                        + out * np.sin(a) * wide * 0.8)
        path = np.array(path)
        far = np.sqrt((path * path).sum(-1)).max()
        if far > 0.97:
            path = path * (0.97 / far)
        widths = [0.036 * (1 - s) ** 0.7 * (0.7 + 0.6 * w) for s in steps]
        mats = [steady("ice", 0.95), steady("ice", 0.88), steady("ice", 0.8), steady("ice", 0.7), steady("sesh", 0.92),
                steady("sesh", 0.84), steady("sesh", 0.76), steady("sesh", 0.68), steady("sesh", 0.6),
                steady("sesh", 0.5)]
        streamer(tail, path, widths, mats, sides=4)
    gas = unit(away * np.cos(np.radians(13)) - bend * np.sin(np.radians(13)))
    steps = np.linspace(0, 1, 9)
    streamer(tail, [gas * (0.1 + 0.84 * s) for s in steps], [0.014 * (1 - s) ** 0.6 for s in steps],
             [steady("signal", t) for t in (0.95, 0.9, 0.84, 0.78, 0.72, 0.66, 0.6, 0.54)], sides=4)
    return {"shepherd": comet, "shepherd_tail": tail}


def lowwater(frame, seed):
    """Lowwater: a world of cracked ice (plates with darker leads between them, and finer cracks
    across the plates), a broken ring round its middle (a third of it gone, in two bands) and five
    bergs of free ice. Nothing is built and no lamp burns."""
    r = 0.5
    dirs = icosphere(FINE)
    c = middles(dirs)
    f1, f2, plate = B.cells(c * 3.3 + 3, seed + 6)
    g1, g2, small = B.cells(c * 8.5 + 1, seed + 7)
    rough = B.fbm(c * 4.0 + 5, seed + 8, 5)
    grain = B.fbm(c * 12.0 + 2, seed + 9, 3)
    crack = np.maximum(B.smooth(0.05, 0.015, f2 - f1), 0.5 * B.smooth(0.03, 0.005, g2 - g1) * B.smooth(0.4, 0.6, rough))
    tone = np.clip((0.82 + 0.06 * (rough - 0.5) + 0.3 * (plate - 0.5) + 0.1 * (small - 0.5) + 0.08 * (grain - 0.5))
                   * (1 - 0.6 * crack), 0.15, 1) + speckle(seed + 10, len(c))
    mats = [lit("warden", t * 0.95, night=entry("steel", 0.12)) if k > 0.45 else lit("ice", t, night=entry("steel", 0.16))
            for t, k in zip(tone, crack)]
    mesh = Mesh()
    mesh.add(ground(dirs, r), mats, away_from=(0, 0, 0))
    # the ring: flat, round the world's middle, two bands with a gap between, each in two rows of
    # 120 pieces, of which those where the noise runs low are gone
    pieces, thick = 120, 0.006
    bands = ((0.66, 0.74), (0.74, 0.815), (0.845, 0.9), (0.9, 0.955))
    edge = [2 * np.pi * k / pieces for k in range(pieces + 1)]
    mid = np.array([2 * np.pi * (k + 0.5) / pieces for k in range(pieces)], dtype=np.float32)
    arcs = 0.12 + B.round_noise(mid, seed + 2, 1.1, 3, at=1.0)
    grains = [B.round_noise(mid, seed + 5 + 3 * n, 7.0 + 4.0 * n, 2, at=2.0 + n) for n in range(len(bands))]

    def at(radius, angle, y):
        return np.array([radius * np.sin(angle), y, radius * np.cos(angle)])

    for k in range(pieces):
        if arcs[k] < 0.44:
            continue
        a, b = edge[k], edge[k + 1]
        for n, (inner, outer) in enumerate(bands):
            if n >= 2 and grains[2][k] < 0.36:
                continue
            t = 0.5 + 0.45 * grains[n][k] + (0.12 if n < 2 else 0.0)
            mat = lit("ice", t, night=entry("steel", 0.2)) if (k // 2 + n) % 3 else lit("warden", t * 0.95, night=entry("steel", 0.2))
            for y, way in ((thick, (0, 1, 0)), (-thick, (0, -1, 0))):
                mesh.add([(at(inner, a, y), at(outer, a, y), at(outer, b, y)),
                          (at(inner, a, y), at(outer, b, y), at(inner, b, y))], mat, facing=way)
    # five bergs: shards, where the picture has them when the turn begins
    for x, y, size, lean in ((-0.62, 0.52, 0.085, 0.3), (0.5, 0.6, 0.06, -0.4), (0.7, -0.36, 0.05, 0.2),
                             (-0.42, -0.66, 0.07, -0.2), (-0.8, -0.08, 0.04, 0.5)):
        bead(mesh, frame.model((x, y, 0.0)), size * 0.62, lit("ice", 0.95, night=entry("warden", 0.3)),
             up=frame.model((np.sin(lean), np.cos(lean), 0.0)), tall=2.0, sides=5)
    return {"lowwater": mesh}


def colours_of(mesh, mat):
    """The colour run of a material as ark.py, ark_mk2.py and stations.py give one: `lit` by the place's sun, a
    `lamp` that gives light of its own, a `fire` (one colour however it is lit, with no glow about
    it), `night`: lit by the sun, and a lamp's colour where it is turned from it, or `run`: its colours told one by
    one."""
    if mat[0] == "run":
        return tuple(P["ramps"][name][0] + k for name, k in mat[1])
    if mat[0] == "lamp":
        return lantern(mesh, mat[1], mat[2])
    if mat[0] == "fire":
        return steady(mat[1], mat[2])
    if mat[0] == "night":
        return lamp(mat[3], lit(mat[1], mat[2]))
    return lit(mat[1], mat[2])


def station(place, detail=1):
    """A place's station (stations.py has its shape): a face of it is lit by the place's sun, a lamp
    shows one colour however it is lit, and paper or cloth with a lamp inside shows the lamp by night."""
    parts = T.build(place, detail)
    mesh = Mesh()
    tris = np.array(parts.tris)
    mesh.add(tris, [colours_of(mesh, mat) for mat in parts.mats],
             facing=np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]))
    return mesh


MAKERS = {"harbour": harbour, "margin": margin, "lectern": lectern, "anvil": anvil, "slag": slag,
          "shepherd": shepherd, "lowwater": lowwater}


def limit_of(model):
    """How many triangles a model stays under."""
    if model in BESIDE:
        return A2.SAILS_LOANS_LIMIT
    if model in ARKS:
        return ARK_LIMIT if model == "ark" else A2.LOANS_LIMIT
    if model == "anvil_station":
        return FORGE_LIMIT
    if model == "shepherd_station":
        return DOMES_LIMIT
    if model == "lectern_station":
        return RINGS_LIMIT
    return WORLD_LIMIT if model in WORLDS.values() else LIMIT


def place_of(model):
    """The place a model belongs to."""
    return "harbour" if model in ARKS or model in BESIDE else model.split("_")[0]


def ramps_of(model):
    """The ramps a model's colours may come from: its place's, or for a sun its sun's own."""
    place = place_of(model)
    return (S.SUNS[place]["ramp"],) if model.endswith("_sun") else RAMPS[place]


# ---------------------------------------------------------------------------------------------
# The file
# ---------------------------------------------------------------------------------------------
def name_of(mat):
    """A colour run's name: its palette entries, darkest first."""
    return "e" + "_".join(str(e) for e in mat)


def glb(name, mesh):
    """The bytes of a binary glTF file: one mesh, a primitive for each colour run in the order of
    their names, each triangle with its own three points and its own normal, a material for each
    whose base colour is the run's last entry (the palette's value over 255, as the ships have
    theirs) and whose `extras` hold the whole run: `ramp`, its palette entries, and `colours`,
    the same as red, green and blue of 0 to 255. A colour of the mesh's `lamps` (`lantern`) has an
    `emissiveFactor` of its colour: the game lays a soft glow about its faces."""
    tris = np.round(np.array(mesh.tris, dtype=np.float64), 5).astype(np.float32)
    normal = np.cross(tris[:, 1].astype(np.float64) - tris[:, 0], tris[:, 2].astype(np.float64) - tris[:, 0])
    normal = (normal / np.sqrt((normal * normal).sum(-1, keepdims=True))).astype(np.float32)
    names = sorted(set(mesh.mats), key=name_of)
    blob = bytearray()
    views, accessors, primitives, materials = [], [], [], []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    for at, mat in enumerate(names):
        mine = [k for k, m in enumerate(mesh.mats) if m == mat]
        points = tris[mine].reshape(-1, 3)
        normals = np.repeat(normal[mine], 3, axis=0)
        wide = len(points) > 65535
        order = np.arange(len(points), dtype=np.uint32 if wide else np.uint16)
        first = len(accessors)
        accessors.append({"bufferView": view(points.astype("<f4").tobytes(), 34962), "componentType": 5126,
                          "count": len(points), "type": "VEC3",
                          "min": [float(v) for v in points.min(axis=0)], "max": [float(v) for v in points.max(axis=0)]})
        accessors.append({"bufferView": view(normals.astype("<f4").tobytes(), 34962), "componentType": 5126,
                          "count": len(points), "type": "VEC3"})
        accessors.append({"bufferView": view(order.astype("<u4" if wide else "<u2").tobytes(), 34963),
                          "componentType": 5125 if wide else 5123,
                          "count": len(order), "type": "SCALAR"})
        primitives.append({"attributes": {"POSITION": first, "NORMAL": first + 1}, "indices": first + 2,
                           "material": at, "mode": 4})
        red, green, blue = P["colours"][mat[-1]]
        material = {"name": name_of(mat),
                    "pbrMetallicRoughness": {"baseColorFactor": [red / 255, green / 255, blue / 255, 1.0],
                                             "metallicFactor": 0.0, "roughnessFactor": 1.0},
                    "extras": {"ramp": list(mat), "colours": [list(P["colours"][e]) for e in mat]}}
        if mat in mesh.lamps:
            # (A lamp gives light of its own: the game draws a soft glow of this colour about it.)
            material["emissiveFactor"] = [red / 255, green / 255, blue / 255]
        materials.append(material)
    while len(blob) % 4:
        blob.append(0)
    doc = {"asset": {"version": "2.0", "generator": "tools/bodies3d.py"}, "scene": 0, "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0, "name": name}], "meshes": [{"name": name, "primitives": primitives}],
           "materials": materials, "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode("ascii")
    text += b" " * (-len(text) % 4)
    size = 12 + 8 + len(text) + 8 + len(blob)
    return struct.pack("<III", 0x46546C67, 2, size) + struct.pack("<II", len(text), 0x4E4F534A) + text + \
        struct.pack("<II", len(blob), 0x004E4942) + bytes(blob)


# How far in front of a face of a model a face lies and is drawn as on it (a mesh's `decal_gap`, in the model's own
# units): the ark's windows and lamps stand 0.4 to 2.6 thousandths of a unit out of her hull, which a distant view's
# depth cannot tell apart (tools/fight_tables.py gives her meshes of the set `ships` the same).
DECAL_GAP = {name: 0.004 for name in ARKS}
# (and the forge's windows, fins and painted lines, 0.6 to 4 thousandths)
DECAL_GAP["anvil_station"] = 0.004
# (and the windows, bands and lines on the Vellid's rings, 0.4 to 3 thousandths)
DECAL_GAP["lectern_station"] = 0.004


def closed(name):
    """Whether the surface of the model `name` closes on itself everywhere (a mesh's `closed`: its faces turned away
    are not drawn). The arks and stations have open parts; Lowwater's ring is one face thick; Harbour's world is open
    at its rift (the game paints it as a ball, which is closed). tools/check_models.py checks each."""
    return name not in ARKS and name != "lowwater" and not name.endswith("_station") and name != "harbour_world"


# The worlds that are meshes of their own colours, and the round white rings of the Vellid's station: the light moves
# evenly over them, with no bands (a mesh's `smooth`; a ball is always lit so).
SMOOTH = ("margin", "lectern", "anvil", "slag", "shepherd", "lowwater", "lectern_station")

# Harbour's world and the suns, painted as balls from a picture beside their model (<name>_ball.png).
BALLS = ("harbour_world",) + tuple(place + "_sun" for place in PLACES)


def levels(name):
    """The `levels` of the model `name` in a set's list: its coarser forms (tools/detail_levels.py), where it has any."""
    found = detail_levels.levels_of(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."), name)
    return ", \"levels\": " + json.dumps(found) if found else ""


def set_list():
    """models/bodies.json: the set's list, as the game reads a set of models, and how their lamps glow
    (tools/lamp_glow.json, as tools/fight_tables.py writes it into the other sets' lists)."""
    rows = ["  {\"name\": \"%s\", \"file\": \"%s.glb\", \"scale\": %.1f, \"radius\": %d%s}"
            % (m, m, SCALE, SCALE, (", \"decal_gap\": %s" % DECAL_GAP[m] if m in DECAL_GAP else "") +
               (", \"closed\": true" if closed(m) else "") +
               (", \"smooth\": true" if m in SMOOTH else "") +
               (", \"ball\": \"%s_ball.png\"" % m if m in BALLS else "") + levels(m)) for m in MODELS]
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "lamp_glow.json"), encoding="utf-8") as f:
        glow = json.load(f)
    return ("{\n \"meshes\": [\n" + ",\n".join(rows) + "\n ],\n \"lamp_glow\": " +
            json.dumps(glow, separators=(", ", ": ")) + "\n}\n")


def thousandths(v):
    return [whole(k * 1000) for k in unit(v)]


def looks():
    """tools/scenery_next.json: the keys the cockpit's `scenery` takes for a world and a sun in
    every system, and `second`, the keys of a place's second body (tools/bodies_pair.md says what
    each means)."""
    rows = []
    for place in PLACES:
        look = LOOKS[place]
        parts = ["\"model\": \"%s\"" % WORLDS[place]]
        if "still" in look:
            parts.append("\"still\": \"%s\"" % look["still"])
        parts.append("\"sun\": \"%s_sun\"" % place)
        parts.append("\"axis\": %s" % json.dumps(thousandths(look["axis"])))
        parts.append("\"light\": %s" % json.dumps(thousandths(look["light"])))
        parts.append("\"turn_seconds\": %d" % look["turn_seconds"])
        if look.get("turned"):
            parts.append("\"turned\": %d" % whole(look["turned"] * 65536))
        rows.append("    \"%s\": {%s}" % (place, ", ".join(parts)))
    seconds = []
    for place, look in SECONDS.items():
        parts = ["\"model\": \"%s\"" % look["model"], "\"body_radius\": %d" % look["body_radius"], "\"place\": %s" % json.dumps(list(look["place"])),
                 "\"axis\": %s" % json.dumps(thousandths(look["axis"])),
                 "\"light\": %s" % json.dumps(thousandths(look["light"])), "\"turn_seconds\": %d" % look["turn_seconds"]]
        if look.get("turned"):
            parts.append("\"turned\": %d" % whole(look["turned"] * 65536))
        if "body_mass" in look:
            parts.append("\"body_mass\": %d" % look["body_mass"])
        if look.get("hull_unit", 1) != 1:
            parts.append("\"hull_unit\": %d" % look["hull_unit"])
        if look.get("hull"):
            parts.append("\"hull\": [\n%s\n    ]" % ",\n".join("     " + json.dumps(box) for box in look["hull"]))
        if look.get("dock"):
            parts.append("\"dock\": %s" % json.dumps(look["dock"]))
        seconds.append("    \"%s\": {%s}" % (place, ", ".join(parts)))
    # (The sun stands on the side of the world its light comes from: on the world's picture x is to the right and y
    # down, where `sun_side` has y up.)
    side = [B.LIGHT_ON_PICTURE[0], -B.LIGHT_ON_PICTURE[1]]
    return ("{\n \"scenery\": {\n"
            "  \"world\": {\"body_radius\": %d, \"sun_side\": %s},\n"
            "  \"sun\": {\"body_radius\": %d, \"offset_degrees\": %d, \"offsets\": %s, \"turn_seconds\": %d},\n"
            "  \"second\": {\n   \"place_distance\": %d,\n   \"places\": {\n%s\n   }\n  },\n"
            "  \"models\": {\n   \"set\": \"bodies\",\n   \"places\": {\n" % (
                WORLD_RADIUS, json.dumps(side), SUN_RADIUS, SUN_OFFSET_DEGREES, json.dumps(SUN_OFFSETS),
                SUN_TURN_SECONDS, PLACE_DISTANCE, ",\n".join(seconds))) + \
        ",\n".join(rows) + "\n   }\n  }\n }\n}\n"


def build(place):
    """The models of a place, by name: its world's and its sun's."""
    made = MAKERS[place](Frame(LOOKS[place]["axis"]), SEEDS[place])
    made[place + "_sun"] = a_sun(place)
    if place in T.BODIES:
        made[T.BODIES[place]["model"]] = station(place)
    return made


def main():
    game = sys.argv[1]
    asked = sys.argv[2:] or PLACES
    for place in PLACES:
        if place not in asked:
            continue
        for name, mesh in build(place).items():
            with open(os.path.join(game, "models", name + ".glb"), "wb") as f:
                f.write(glb(name, mesh))
            print("%-14s %4d triangles, %2d colours" % (name, len(mesh.tris), len(set(mesh.mats))))
        # (the coarser forms of a station that is built coarser, and not simplified by detail_levels.py)
        for suffix, _, detail in detail_levels.BUILT.get(place + "_station", ()):
            mesh = station(place, detail)
            with open(os.path.join(game, "models", "%s_station_%s.glb" % (place, suffix)), "wb") as f:
                f.write(glb(place + "_station", mesh))
            print("%-14s %4d triangles (%s)" % (place + "_station", len(mesh.tris), suffix))
        with open(os.path.join(game, "models", place + "_sun_ball.png"), "wb") as f:
            f.write(sun_picture(place))
    for path, text in ((os.path.join(game, "models", "bodies.json"), set_list()),
                       (os.path.join(game, "tools", "scenery_next.json"), looks()),
                       (os.path.join(game, "content", "stations.json"), T.record_text(B.LIGHTS))):
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)


if __name__ == "__main__":
    main()
