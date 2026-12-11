"""The shape of the ark Patient Hand as she lies crippled at Harbour, as her pictures show her: triangles and
what each is made of.

    import ark
    parts = ark.build(detail=3)      # the picture's shape (round things rounder, every window)
    parts = ark.build(detail=1)      # the same with few sides and the lit windows only (her model, before)

This builder serves the picture of her that is a disc in the cockpit's window (tools/bodies.py:
pictures/bodies/harbour_ark.png) and Harbour's page (tools/systems.py). Her model of the set `bodies`
(models/ark.glb), her hit boxes and her dock are no longer built here: they are tools/ark_mk2.py's, the ship
as she was rebuilt, which takes her size, her place, her pull, her colours and the helpers from this file. The
pictures follow when that shape is approved (tools/bodies3d.md). What is here of a hall the tug flew into
(BAY, bay(), bay_box(), dock(), hull()) is this first shape's own and is used by nothing the game reads: the
rebuilt ark has an airlock in her flank. She lies at Harbour's world as a second body of
that place, smaller than the world and nearer to the ship: BODY says how large and where.
It follows the ark of the ending (tools/ending_art.py): a long drum of a hull with bands, a tapered bow
with a ball and a spike, the great ring on four spokes forward of the middle, the mast with the sail
furled on it under its lashings, a wide band and four drive bells astern. What is of this script's
own choosing is listed in tools/bodies_pair.md.

Axes are the ships' (tools/models.md): +y up (the mast), +z forward (the bow), so +x is her left.
The origin is on the hull's axis at the middle of her length. One unit is the radius of the picture's
circle, as for every model of the set; she is LENGTH units from the spike's tip to the bells' mouths.
A triangle's corners wind so that its face looks outward. Needs numpy only; the same on every run
(nothing is random: what varies is taken from fixed lists).
"""
import numpy as np

# One unit of tools/ending_art.py's ark (her hull's radius) in the model's units.
K = 0.13
# Where the model's origin is along that ark's axis: the middle of her length.
MID = -0.125
# Her length, bow spike to bells' mouths, in the model's units.
LENGTH = round((6.9 + 7.15) * K, 4)
# The wound amidships: where along the hull it lies, and the way it faces (to her right and up).
WOUND = (-3.7, -0.7)
WOUND_FACES = np.radians(140.0)
# A material: (kind, ramp, place on the ramp). `lit` is lit by the sun; `lamp` shines by itself.
HULL = ("lit", "steel", 0.62)
HULL_DARK = ("lit", "steel", 0.46)
PLATE = ("lit", "steel", 0.76)
BAND = ("lit", "paint", 0.5)
STERN = ("lit", "paint", 0.42)
DARK = ("lit", "grey", 0.14)
BELL = ("lit", "grey", 0.24)
SOOT = ("lit", "grey", 0.06)
FRAME = ("lit", "paint", 0.62)
FOIL = ("lit", "glow", 0.5)
FOIL_DARK = ("lit", "glow", 0.4)
PANE = ("lit", "grey", 0.1)
WINDOW = ("lamp", "glow", 0.84)
DOCK_LAMP = ("lamp", "glow", 0.95)
RIM_LAMP = ("lamp", "glow", 0.74)
# The ark as a body of Harbour's sky, the second one beside the world she lies at (tools/bodies_pair.md has
# the contract). `picture` is her disc's picture in pictures/bodies and `rest_radius` the radius that picture was
# made for, in the cockpit's units (the picture is twice that disc's width, as a world's is); `body_radius` is
# the radius of her picture's circle, and so of her model's unit, in the fight's units (so she is LENGTH times
# that long: 31,050 units, thirty of the tug's 1,040); `place` is where her middle lies from the world's middle
# as a level ship that faces the world from where it arrives sees it: to its right, upward, and towards the
# ship (under 0: she lies beyond the place the world is drawn at; the game halves the three).
BODY = {"picture": "harbour_ark", "rest_radius": 41, "body_radius": 17000, "place": (-56000, -5000, -1200)}
# Her pull on a ship (`body_mass` of content/cockpit.json): what gives the tug the pull at its arrival that she
# gave when she was a seventeenth of this and stood 10,115 units off (tools/bodies_pair.md).
MASS = 5650000
# The hall in her cradle (this first shape's), in the fight's units: how deep it goes in from the cradle's right face, how wide
# it is along her length, how high, and how thick the cradle's floor is under it. The tug is 1,040 long, 430
# wide and 373 high and lies in it nose inward.
BAY = {"deep": 2000, "wide": 900, "high": 800, "floor": 280}
# Which of the windows of a row are lit (most are dark), by their number along the row.
LIT = ((3, 4, 11, 26, 27, 33), (8, 19, 30, 31), (5, 22, 23, 36))
# The rim lamps of the great ring that still burn, of twelve.
RIM_LIT = (0, 1, 4, 7, 10)


class Parts:
    """Triangles in the model's axes, the material of each, and the lamps' middles for the
    picture's glow: (place, size, place on the glow ramp)."""

    def __init__(self):
        self.tris = []
        self.mats = []
        self.lamps = []

    def tri(self, a, b, c, out, mat):
        t = np.array([a, b, c], dtype=np.float64)
        n = np.cross(t[1] - t[0], t[2] - t[0])
        if np.sqrt((n * n).sum()) < 1e-12:
            return
        if (n * np.asarray(out, dtype=np.float64)).sum() < 0:
            t = t[::-1]
        self.tris.append(t)
        self.mats.append(mat)

    def quad(self, a, b, c, d, out, mat):
        self.tri(a, b, c, out, mat)
        self.tri(a, c, d, out, mat)


def at(along, across=0.0, up=0.0):
    """A place given as tools/ending_art.py gives it (along the hull from the middle of its drum,
    to her left, up), in the model's axes."""
    return np.array([across * K, up * K, (along - MID) * K])


def lathe(parts, profile, sides, mats, gap=None, turn=0.0):
    """A shape turned about the hull's axis: `profile` is (along, radius) points from stern to bow,
    `mats` a material for each stretch between two of them. `gap(along, angle)` is true where a
    stretch's plate is missing."""
    step = 2 * np.pi / sides
    for i, mat in enumerate(mats):
        (a0, r0), (a1, r1) = profile[i], profile[i + 1]
        for j in range(sides):
            t0, t1 = turn + j * step, turn + (j + 1) * step
            mid = (t0 + t1) / 2
            if gap and gap((a0 + a1) / 2, mid):
                continue
            out = np.array([np.cos(mid), np.sin(mid), 0.0]) * (a1 - a0) + np.array([0.0, 0.0, r0 - r1])
            if abs(a1 - a0) < 1e-9:
                out = np.array([0.0, 0.0, 1.0 if r0 > r1 else -1.0])
            p = [at(a0, r0 * np.cos(t0), r0 * np.sin(t0)), at(a1, r1 * np.cos(t0), r1 * np.sin(t0)),
                 at(a1, r1 * np.cos(t1), r1 * np.sin(t1)), at(a0, r0 * np.cos(t1), r0 * np.sin(t1))]
            parts.quad(p[0], p[1], p[2], p[3], out, mat)


def bar(parts, a, b, half, sides, mat, half_b=None, ends=False):
    """A straight bar from `a` to `b` (the model's axes), `half` thick at `a` and `half_b` at `b`."""
    a, b = np.asarray(a, dtype=np.float64), np.asarray(b, dtype=np.float64)
    half_b = half if half_b is None else half_b
    along = (b - a) / np.sqrt(((b - a) ** 2).sum())
    side = np.cross(along, (0.31, 0.17, 0.93))
    side = side / np.sqrt((side * side).sum())
    other = np.cross(along, side)
    ring = [np.cos(2 * np.pi * (k + 0.5) / sides) * side + np.sin(2 * np.pi * (k + 0.5) / sides) * other
            for k in range(sides)]
    for k in range(sides):
        n = (k + 1) % sides
        parts.quad(a + half * ring[k], b + half_b * ring[k], b + half_b * ring[n], a + half * ring[n],
                   ring[k] + ring[n], mat)
    if ends:
        for end, way, h in ((a, -along, half), (b, along, half_b)):
            for k in range(1, sides - 1):
                parts.tri(end + h * ring[0], end + h * ring[k], end + h * ring[k + 1], way, mat)


def box(parts, lo, hi, mat, skip=()):
    """A box between two corners given as `at` takes them; `skip` names faces left open (0 to 5:
    -across, +across, -up, +up, -along, +along)."""
    c = [[at(*(hi[k] if (n >> k) & 1 else lo[k] for k in range(3))) for n in range(8)]][0]
    faces = (((0, 1, 5, 4), (0, -1, 0)), ((2, 3, 7, 6), (0, 1, 0)), ((0, 1, 3, 2), (0, 0, -1)),
             ((4, 5, 7, 6), (0, 0, 1)), ((0, 2, 6, 4), (-1, 0, 0)), ((1, 3, 7, 5), (1, 0, 0)))
    # (the corners' bits are along, across, up; a face's outward way is given as `at` takes it)
    for n, (f, way) in enumerate(faces):
        if n in skip:
            continue
        out = np.array([way[1], way[2], way[0]], dtype=np.float64)
        parts.quad(c[f[0]], c[f[1]], c[f[2]], c[f[3]], out, mat)


def wound_gap(along, angle):
    """True where the hull's plate is torn away: widest in the wound's middle, ragged at its ends."""
    lo, hi = WOUND
    if not lo < along < hi:
        return False
    k = (along - lo) / (hi - lo)
    wide = np.radians(92.0) * np.sin(np.pi * k) ** 0.6 * (0.82 + 0.18 * np.cos(9.0 * k))
    off = (angle - WOUND_FACES + np.pi) % (2 * np.pi) - np.pi
    return abs(off) < wide


def bay():
    """The hall as `at` takes places: its two ends along her, from her right face inward (across), its floor
    and its roof. It is in the cradle's right face, at the middle of the cradle's length."""
    unit = K * BODY["body_radius"]
    wide, deep, high, floor = (BAY[k] / unit for k in ("wide", "deep", "high", "floor"))
    return (0.1 - wide / 2, 0.1 + wide / 2), (-0.5, -0.5 + deep), (-1.62 + floor, -1.62 + floor + high)


def build(detail=1):
    """The ark. `detail` 1 is the model (few sides, the lit windows only); 3 is the picture's
    (many sides, the dark windows too)."""
    fine = detail > 1
    sides = 48 if fine else 14
    parts = Parts()
    # the hull, stern to bow: the drive block, the wide band, the drum with its bands, the bow
    profile, mats = [(-6.8, 0.0), (-6.8, 1.1)], [SOOT]
    for along, radius, mat in ((-5.8, 0.82, DARK), (-5.8, 1.25, STERN), (-4.6, 1.25, STERN), (-4.5, 1.0, STERN)):
        profile.append((along, radius))
        mats.append(mat)
    bands = (-3.9, 0.1, 2.3, 3.6) if fine else (-3.9, 0.1, 3.6)
    cuts = 10 if fine else 4
    for k in range(1, cuts):                              # (the wound's stretch, in pieces, so that its edge is ragged)
        profile.append((WOUND[0] + (WOUND[1] - WOUND[0]) * k / cuts, 1.0))
        mats.append(HULL if k % 2 else HULL_DARK)
    for band in bands:
        for along, radius, mat in ((band - 0.2, 1.0, HULL), (band - 0.15, 1.08, BAND), (band + 0.15, 1.08, BAND),
                                   (band + 0.2, 1.0, BAND)):
            profile.append((along, radius))
            mats.append(mat)
    order = sorted(range(1, len(profile)), key=lambda n: profile[n][0])
    profile = [profile[0]] + [profile[n] for n in order]
    mats = [mats[n - 1] for n in order]
    # (a stretch of plain hull after a band is hull, not the band's colour)
    mats = [HULL if m is BAND and abs(profile[n][1] - 1.0) < 1e-9 and abs(profile[n + 1][1] - 1.0) < 1e-9 else m
            for n, m in enumerate(mats)]
    for along, radius, mat in ((4.5, 1.0, HULL), (6.1, 0.45, PLATE), (6.42, 0.32, HULL), (6.55, 0.0, HULL)):
        profile.append((along, radius))
        mats.append(mat)
    lathe(parts, profile, sides, mats, gap=wound_gap)
    bar(parts, at(6.5), at(6.9), 0.035 * K, 4, BAND, half_b=0.004 * K)
    # the wound: the dark of her inside, the bare frames, the stringers, and plate bent outward
    lathe(parts, [(WOUND[0] - 0.1, 0.62), (WOUND[1] + 0.1, 0.62)], 20 if fine else 8, [SOOT])
    ribs = 5
    for k in range(ribs):
        along = WOUND[0] + (WOUND[1] - WOUND[0]) * (k + 0.5) / ribs
        pieces = 16 if fine else 7
        for j in range(pieces):
            t0 = WOUND_FACES + np.radians(96.0) * (2 * j / pieces - 1)
            t1 = WOUND_FACES + np.radians(96.0) * (2 * (j + 1) / pieces - 1)
            for face, way in ((-0.05, -1.0), (0.05, 1.0)):
                p = [at(along + face, r * np.cos(t), r * np.sin(t)) for r, t in ((0.8, t0), (0.99, t0), (0.99, t1), (0.8, t1))]
                parts.quad(p[0], p[1], p[2], p[3], (0, 0, way), FRAME)
            mid = (t0 + t1) / 2
            parts.quad(at(along - 0.05, 0.99 * np.cos(t0), 0.99 * np.sin(t0)), at(along + 0.05, 0.99 * np.cos(t0), 0.99 * np.sin(t0)),
                       at(along + 0.05, 0.99 * np.cos(t1), 0.99 * np.sin(t1)), at(along - 0.05, 0.99 * np.cos(t1), 0.99 * np.sin(t1)),
                       (np.cos(mid), np.sin(mid), 0), FRAME)
    for off in (-58.0, -20.0, 22.0, 60.0):
        t = WOUND_FACES + np.radians(off)
        bar(parts, at(WOUND[0] + 0.05, 0.93 * np.cos(t), 0.93 * np.sin(t)), at(WOUND[1] - 0.05, 0.93 * np.cos(t), 0.93 * np.sin(t)),
            0.035 * K, 4, FRAME)
    for along, off, reach, lean in ((-3.3, -62.0, 0.55, -0.3), (-2.4, 88.0, 0.7, 0.2), (-1.3, -84.0, 0.6, 0.35),
                                    (-1.0, 50.0, 0.45, -0.2)):
        t = WOUND_FACES + np.radians(off)
        foot = np.array([np.cos(t), np.sin(t)])
        tip = foot * (1.0 + reach * 0.75) + np.array([-np.sin(t), np.cos(t)]) * reach * 0.5 * np.sign(off)
        p = [at(along - 0.3, foot[0], foot[1]), at(along + 0.3, foot[0], foot[1]), at(along + lean, tip[0], tip[1])]
        out = np.array([foot[0], foot[1], 0.0])
        parts.tri(p[0], p[1], p[2], out, PLATE)
        parts.tri(p[0], p[1], p[2], -out, HULL_DARK)
    # the great ring on four spokes, and the lamps of its rim that still burn
    ring_at, ring_r, tube = 1.2, 2.4, 0.22
    round_it, tube_sides = (56, 10) if fine else (20, 4)
    for i in range(round_it):
        a0, a1 = 2 * np.pi * i / round_it, 2 * np.pi * (i + 1) / round_it
        for j in range(tube_sides):
            b0, b1 = 2 * np.pi * (j + 0.5) / tube_sides, 2 * np.pi * (j + 1.5) / tube_sides
            p = [at(ring_at + tube * np.sin(b), (ring_r + tube * np.cos(b)) * np.cos(a), (ring_r + tube * np.cos(b)) * np.sin(a))
                 for a, b in ((a0, b0), (a1, b0), (a1, b1), (a0, b1))]
            am, bm = (a0 + a1) / 2, (b0 + b1) / 2
            parts.quad(p[0], p[1], p[2], p[3], (np.cos(bm) * np.cos(am), np.cos(bm) * np.sin(am), np.sin(bm)),
                       HULL if (i * 4 // round_it) % 2 else HULL_DARK)
    for k in range(4):
        a = k * np.pi / 2 + 0.4
        bar(parts, at(ring_at, 0.95 * np.cos(a), 0.95 * np.sin(a)), at(ring_at, (ring_r - tube) * np.cos(a), (ring_r - tube) * np.sin(a)),
            0.07 * K, 6 if fine else 3, BAND)
    for k in RIM_LIT:
        a = 2 * np.pi * (k + 0.3) / 12
        for face in (-1.0, 1.0):
            mid = at(ring_at + face * (tube + 0.02), ring_r * np.cos(a), ring_r * np.sin(a))
            lamp_quad(parts, mid, at(0, -np.sin(a), np.cos(a)) - at(0), at(0, np.cos(a), np.sin(a)) - at(0), 0.1, 0.1,
                      (0, 0, face), RIM_LAMP)
        parts.lamps.append((at(ring_at, ring_r * np.cos(a), ring_r * np.sin(a)), 0.1 * K, RIM_LAMP[2]))
    # the mast with the sail rolled on it under its lashings, and the yards folded down
    bar(parts, at(3.0, 0, 0.9), at(3.0, 0, 5.4), 0.07 * K, 6 if fine else 4, BAND, ends=True)
    rolls = 7
    for k in range(rolls):
        lo, hi = 1.0 + 3.9 * k / rolls, 1.0 + 3.9 * (k + 1) / rolls
        wide = lambda y: 0.3 - 0.07 * (y - 1.0) / 3.9
        lash = lo + (hi - lo) * 0.86
        bar(parts, at(3.0, 0, lo), at(3.0, 0, lash), wide(lo) * K, 10 if fine else 6, FOIL if k % 2 else FOIL_DARK,
            half_b=wide(lash) * K, ends=k == 0)
        bar(parts, at(3.0, 0, lash), at(3.0, 0, hi), (wide(lash) + 0.02) * K, 10 if fine else 6, DARK,
            half_b=(wide(hi) + 0.02) * K, ends=k == rolls - 1)
    for side in (-1.0, 1.0):
        bar(parts, at(3.0, side * 0.5, 0.95), at(3.0, side * 0.3, 5.1), 0.04 * K, 3, BAND)
    # the four bells of her drive, cold
    for k in range(4):
        a = k * np.pi / 2 + 0.6
        y, z = 0.62 * np.cos(a), 0.62 * np.sin(a)
        n = 16 if fine else 6
        for j in range(n):
            t0, t1 = 2 * np.pi * j / n, 2 * np.pi * (j + 1) / n
            p = [at(-6.75, y + 0.3 * np.cos(t0), z + 0.3 * np.sin(t0)), at(-7.15, y + 0.42 * np.cos(t0), z + 0.42 * np.sin(t0)),
                 at(-7.15, y + 0.42 * np.cos(t1), z + 0.42 * np.sin(t1)), at(-6.75, y + 0.3 * np.cos(t1), z + 0.3 * np.sin(t1))]
            mid = (t0 + t1) / 2
            parts.quad(p[0], p[1], p[2], p[3], (np.cos(mid), np.sin(mid), -0.3), BELL)
            parts.tri(at(-7.02, y, z), at(-7.02, y + 0.36 * np.cos(t0), z + 0.36 * np.sin(t0)),
                      at(-7.02, y + 0.36 * np.cos(t1), z + 0.36 * np.sin(t1)), (0, 0, -1), SOOT)
    # the cradle under her, forward of the wound, with the hall in it, open to her right, two arms
    # and their four lamps, four lamps at the hall's mouth and two on its back wall
    lo, hi = (-0.55, -0.5, -1.62), (0.75, 0.5, -0.9)
    (a0, a1), (c0, c1), (u0, u1) = bay()
    box(parts, lo, hi, HULL_DARK, skip=(0, 3))
    for low, high in (((lo[0], c0, lo[2]), (a0, c0, hi[2])), ((a1, c0, lo[2]), (hi[0], c0, hi[2])),
                      ((a0, c0, lo[2]), (a1, c0, u0)), ((a0, c0, u1), (a1, c0, hi[2]))):
        box(parts, low, high, HULL_DARK, skip=(1, 2, 3, 4, 5))            # (her right face, round the mouth)
    inside = (((a0, c0, u0), (a1, c1, u0), (0, 0, 1), HULL_DARK), ((a0, c0, u1), (a1, c1, u1), (0, 0, -1), SOOT),
              ((a0, c0, u0), (a0, c1, u1), (1, 0, 0), DARK), ((a1, c0, u0), (a1, c1, u1), (-1, 0, 0), DARK),
              ((a0, c1, u0), (a1, c1, u1), (0, -1, 0), SOOT))
    for low, high, way, mat in inside:                                   # (floor, roof, two walls, the back)
        c = [at(*(high[k] if (n >> k) & 1 else low[k] for k in range(3))) for n in range(8)]
        flat = [k for k in range(3) if low[k] == high[k]][0]
        f = [n for n in range(8) if not (n >> flat) & 1]
        parts.quad(c[f[0]], c[f[1]], c[f[3]], c[f[2]], np.array([way[1], way[2], way[0]], dtype=np.float64), mat)
    for along in (a0, a1):
        for up in (u0, u1):
            lamp_quad(parts, at(along, c0 - 0.02, up), at(1, 0, 0) - at(0), at(0, 0, 1) - at(0), 0.04, 0.04, (-1, 0, 0),
                      DOCK_LAMP)
            parts.lamps.append((at(along, c0 - 0.02, up), 0.04 * K, DOCK_LAMP[2]))
        lamp_quad(parts, at(along + (0.05 if along == a0 else -0.05), c1 - 0.01, (u0 + u1) / 2), at(1, 0, 0) - at(0),
                  at(0, 0, 1) - at(0), 0.03, 0.03, (-1, 0, 0), RIM_LAMP)
    for along in (lo[0], hi[0]):
        bar(parts, at(along, -0.5, -1.55), at(along, -1.5, -1.9), 0.05 * K, 3, BAND)
        for across, up in ((-1.5, -1.9), (-0.52, -1.0)):
            lamp_quad(parts, at(along, across, up), at(1, 0, 0) - at(0), at(0, 0, 1) - at(0), 0.11, 0.11, (-1, 0.2, 0), DOCK_LAMP)
            parts.lamps.append((at(along, across, up), 0.11 * K, DOCK_LAMP[2]))
    # the windows: three rows down each side, most of them dark
    for side in (-1.0, 1.0):
        for row, rise in enumerate((0.18, -0.2, 0.62)):
            for i in range(40):
                along = -4.2 + i * 0.22
                on = i in LIT[row] and (side < 0 or i % 2 == 0)
                if (not on and not fine) or any(abs(along - b) < 0.3 for b in (-3.9, 0.1, 2.3, 3.6)):
                    continue
                angle = rise if side > 0 else np.pi - rise
                if wound_gap(along, angle) or wound_gap(along - 0.1, angle) or wound_gap(along + 0.1, angle):
                    continue
                out = np.array([np.cos(angle), np.sin(angle), 0.0])
                mid = at(along, 1.012 * np.cos(angle), 1.012 * np.sin(angle))
                wide, high = (0.075, 0.045) if fine else (0.09, 0.06)
                lamp_quad(parts, mid, at(1, 0, 0) - at(0), at(0, -np.sin(angle), np.cos(angle)) - at(0), wide, high, out,
                          WINDOW if on else PANE)
                if on:
                    parts.lamps.append((mid, 0.06 * K, WINDOW[2]))
    return parts


def lamp_quad(parts, mid, along, across, wide, high, out, mat):
    """A flat lamp or pane about `mid`: `wide` and `high` are its half sizes in the ark's own units."""
    along = np.asarray(along, dtype=np.float64) / K * wide * K
    across = np.asarray(across, dtype=np.float64) / K * high * K
    parts.quad(mid - along - across, mid + along - across, mid + along + across, mid - along + across, out, mat)


def reach(parts):
    """How far the farthest point is from the origin."""
    p = np.array(parts.tris).reshape(-1, 3)
    return float(np.sqrt((p * p).sum(-1)).max())


# The tug's own hit boxes about its middle, in the fight's units (content/hit_boxes.json, `player`, the second): how
# far they reach ahead of it, behind it, above it, below it and to each side.
TUG = {"ahead": 534, "behind": 506, "up": 214, "down": 159, "side": 215}


def bay_box():
    """The hall in the body's frame (see hull()), in whole units of the fight: (low, high) of x, of y and of z.
    Its mouth is the high x, in the cradle's right face."""
    k = K * BODY["body_radius"]
    (a0, a1), (c0, c1), (u0, u1) = bay()
    return ((int(round(-c1 * k)), int(round(-c0 * k))), (int(round((a0 - MID) * k)), int(round((a1 - MID) * k))),
            (int(round(u0 * k)), int(round(u1 * k))))


def dock():
    """Where the tug docked in this first shape (the rebuilt ark's dock is ark_mk2.py's), in the body's frame (see
    hull()): the mark its middle comes to, how it lies there (yaw,
    pitch and roll in 16-bit units from the body's own attitude: a quarter turn to the left, so its nose is to her
    left and its up is hers), and the terms of having docked (content/cockpit.json's `dock`). The mark is in the
    bay, where the tug's boxes are as far from the back wall as from the mouth, from the floor as from the roof
    and from one side wall as from the other: the tug comes in from her right, between the two arms, straight
    into the mouth, and lies in the bay nose inward with every box of its own inside. It has docked when its
    middle has been within `tolerance` units of the mark, its nose and its up within `lined` (2,048: 11 degrees)
    of the mark's and its speed at most `speed`, for `hold` frames; within `approach` of the mark her boxes do not
    keep it out (they do not touch it there in any case)."""
    (x0, x1), (y0, y1), (z0, z1) = bay_box()
    at = [(x0 + x1 + TUG["ahead"] - TUG["behind"]) // 2, (y0 + y1) // 2, (z0 + z1 + TUG["down"] - TUG["up"]) // 2]
    return {"at": at, "turn": [-16384, 0, 0], "tolerance": 40, "approach": 120, "speed": 2, "lined": 2048, "hold": 15}


def hull():
    """This first shape's hit boxes as a body of the fight's space (the rebuilt ark's, which content/cockpit.json's
    `hull` holds, are ark_mk2.py's): boxes in the body's frame, x to
    her right, y to her bow, z up (the model's -x, z and y), in whole units of the fight, of which the model's unit
    is BODY's `body_radius`. A box is `from` (its low corner) and `size`, and `turn` where it is turned about its
    own middle (yaw, pitch, roll in 16-bit units; only rolls, about her length, are used). They follow build():
    the drum and the stern band as fourteen sides each (seven slabs through her axis); the drive block with its
    bells as two squares, one turned an eighth; the bow's cone in three steps of eight sides each (four slabs);
    the bow's ball; the spike; the great ring as the model's own twenty straight pieces; its four spokes; the
    mast with the furled sail, and its tip;
    the cradle as the five walls round the hall (its floor, its roof, its back and its two ends), which leave
    the bay open to her right; and its two arms. The bent plates of the wound, the bands round the drum (which
    stand 177 units proud of it) and the folded yards are left out, and the wound is not open."""
    k = K * BODY["body_radius"]

    def along(a):
        return (a - MID) * k

    def box(middle, half, roll=0.0):
        half = [int(round(h)) for h in half]
        made = {"from": [int(round(m - h)) for m, h in zip(middle, half)], "size": [2 * h for h in half]}
        if roll:
            units = int(round(roll / 360.0 * 65536)) % 65536
            made["turn"] = [0, 0, units - 65536 if units >= 32768 else units]
        return made

    def slab(x, y, z):
        return {"from": [x[0], y[0], z[0]], "size": [x[1] - x[0], y[1] - y[0], z[1] - z[0]]}

    def prism(a0, a1, radius, sides):
        """A round of `radius` about her axis from `a0` to `a1` (the model's is of fourteen flat sides, their
        corners that far out), as `sides` flat sides: a slab through her axis for each pair of opposite ones.
        A slab is wider than its side, so that its ends lie inside its neighbours: a ship that comes down on
        her where two slabs meet is then put out the way it came, and not sideways from the one into the other
        and back. Its corners stand that much proud of the round, so its faces are set as much inside it:
        with fourteen sides the faces are 0.965 of the radius out and the corners 1.016, with eight 0.94 and
        1.05."""
        apothem, wide = {14: (0.965, 0.33), 8: (0.94, 0.5)}[sides]
        apothem, out = apothem * radius, []
        for n in range(sides // 2):
            phi = 360.0 * (n + 0.5) / sides                                # (the way a side faces, from her right)
            # (a rolled box's own up is (sin roll, cos roll) in (x, z): it is turned to face that way)
            out.append(box((0, (along(a0) + along(a1)) / 2, 0),
                           (apothem * wide, (along(a1) - along(a0)) / 2, apothem), 90.0 - phi))
        return out

    def tube(a0, a1, half, roll=0.0):
        return box((0, (along(a0) + along(a1)) / 2, 0), (half, (along(a1) - along(a0)) / 2, half), roll)

    out = prism(-4.5, 4.5, k, 14)                                                 # the drum, 1 in radius
    out += prism(-5.8, -4.5, 1.25 * k, 14)                                        # the stern band, 1.25
    out += [tube(-7.15, -5.8, 0.8 * 1.04 * k, roll) for roll in (0.0, 45.0)]      # the drive block and the bells
    steps = 3                                                                     # the bow's cone, 1 down to 0.45
    for n in range(steps):
        a0, a1 = 4.5 + 1.6 * n / steps, 4.5 + 1.6 * (n + 1) / steps
        out += prism(a0, a1, (1.0 - 0.55 * (n + 0.5) / steps) * k, 8)
    out.append(box((0, (along(6.1) + along(6.55)) / 2, 0), (0.3 * k, (along(6.55) - along(6.1)) / 2, 0.3 * k)))
    out.append(box((0, (along(6.5) + along(6.9)) / 2, 0), (0.02 * k, (along(6.9) - along(6.5)) / 2, 0.02 * k)))
    # The great ring (build(): ring_at 1.2, ring_r 2.4, tube 0.22 with four sides, so 0.22 * cos 45 in half side;
    # twenty straight pieces, a box for each).
    ring_y, ring_r, half = along(1.2), 2.4 * k, 0.22 * k * np.cos(np.pi / 4)
    chords = 20
    inner, outer = (ring_r - half) * np.cos(np.pi / chords), (ring_r + half) * np.cos(np.pi / chords)
    middle = (inner + outer) / 2
    for n in range(chords):
        phi = 2 * np.pi * (n + 0.5) / chords
        # (a rolled box's own up is (sin roll, cos roll) in (x, z): it is turned to point outward)
        out.append(box((middle * np.cos(phi), ring_y, middle * np.sin(phi)),
                       ((ring_r + half) * np.sin(np.pi / chords) + 1, half, (outer - inner) / 2), 90.0 - np.degrees(phi)))
    for n in range(4):
        a = n * np.pi / 2 + 0.4
        phi = np.arctan2(np.sin(a), -np.cos(a))                                   # (the model's x is her left)
        r0, r1 = 0.9 * k, 2.2 * k
        out.append(box(((r0 + r1) / 2 * np.cos(phi), ring_y, (r0 + r1) / 2 * np.sin(phi)),
                       (0.07 * k, 0.07 * k, (r1 - r0) / 2), 90.0 - np.degrees(phi)))
    # The mast with the sail on it (to 4.9 up) and its tip (to 5.4).
    out.append(box((0, along(3.0), (0.9 + 4.9) / 2 * k), (0.28 * k, 0.28 * k, (4.9 - 0.9) / 2 * k)))
    out.append(box((0, along(3.0), (4.9 + 5.4) / 2 * k), (0.07 * k, 0.07 * k, (5.4 - 4.9) / 2 * k)))
    # The cradle under her (its roof joined to the drum) round the hall, and its two arms, which go out to her
    # right and down.
    cx = (int(round(-0.5 * k)), int(round(0.5 * k)))
    cy = (int(round(along(-0.55))), int(round(along(0.75))))
    cz = (int(round(-1.62 * k)), int(round(-0.9 * k)))
    bx, by, bz = bay_box()
    out.append(slab(cx, cy, (cz[0], bz[0])))                                      # its floor
    out.append(slab(cx, cy, (bz[1], cz[1])))                                      # its roof
    out.append(slab((cx[0], bx[0]), cy, bz))                                      # the bay's back wall
    out.append(slab((bx[0], cx[1]), (cy[0], by[0]), bz))                          # its after end
    out.append(slab((bx[0], cx[1]), (by[1], cy[1]), bz))                          # its forward end
    for a in (-0.55, 0.75):
        p, q = np.array([0.45 * k, -1.53 * k]), np.array([1.5 * k, -1.9 * k])    # (x, z) of its ends
        # (a rolled box's own right is (cos roll, -sin roll) in (x, z): it is laid along the arm)
        out.append(box(((p[0] + q[0]) / 2, along(a), (p[1] + q[1]) / 2), (np.hypot(*(q - p)) / 2, 0.06 * k, 0.06 * k),
                       float(np.degrees(np.arctan2(p[1] - q[1], q[0] - p[0])))))
    return out


DOCK = dock()
