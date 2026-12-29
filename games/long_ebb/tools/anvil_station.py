"""The shape of Anvil's station, the Orrow's forge: an orbital factory on one long iron foundation.

    stations.build("anvil")          # tools/stations.py has the name, the size, the place and the record

The foundation is a smith's anvil drawn out to a carrier's length: flat underneath, a horn that overhangs a narrow
waist and a spread foot at its after end, a heel at the other. On its deck stand the works, box against box of many
sizes, set down one after another over a long time and never to a plan. Round-cornered radiators, their fins hot at
the foot, stand in the foundation's sides and between the works. Bays are let into both sides; the tug's is the
after one on the right.

Everything here is told in the body's frame and in the model's units: x to the station's right, y along it (the horn
at the least y), z up. The deck's middle line is x = 0. Each large thing is made with its hit box (Station.hbox); the
small ones stand on or against a large one and have none. The works' places are drawn from one fixed seed, so they are
the same on every run. Needs numpy only.
"""
import itertools

import numpy as np


def run(*entries):
    """A material lit by the sun whose colours are told one by one, the night's first: (ramp, entry) each."""
    return ("run", entries)


# Iron under soot: grey, going brown where it is turned from the light; and iron that has rusted. (The textures of
# content/model_looks.json warm it further, where the player has them on.)
IRON = run(("paint", 0), ("grey", 2), ("grey", 3), ("grey", 4), ("grey", 5))
IRON_DARK = run(("grey", 0), ("grey", 1), ("grey", 2), ("grey", 3), ("grey", 3))
IRON_PALE = run(("paint", 0), ("grey", 3), ("grey", 4), ("grey", 5), ("grey", 6))
RUST = run(("grey", 0), ("paint", 0), ("paint", 1), ("paint", 2), ("paint", 3))
# The foundation's, which wear another texture than the works' (a texture is given by the material).
HULL = run(("grey", 1), ("grey", 2), ("grey", 3), ("grey", 4), ("grey", 5))
HULL_DARK = run(("grey", 0), ("grey", 1), ("grey", 2), ("grey", 3), ("grey", 4))
RIM = run(("grey", 1), ("grey", 3), ("grey", 4), ("grey", 5), ("grey", 6))
DECK = run(("grey", 0), ("paint", 0), ("grey", 1), ("grey", 2), ("grey", 4))
# The radiators' fins.
SLAT = run(("grey", 0), ("grey", 1), ("grey", 2), ("grey", 3), ("grey", 5))
SOOT = run(("grey", 0), ("grey", 0), ("paint", 0), ("grey", 1), ("grey", 2))
LINE = ("lit", "paint", 0.5)
# Fire and lit windows: one colour however they are lit, with no glow of the game's about them.
HOT = ("fire", "glow", 0.72)
WARM = ("fire", "glow", 0.56)
FLAME = ("fire", "glow", 0.42)
EMBER = ("fire", "glow", 0.3)
DULL = ("fire", "glow", 0.16)
WINDOW = ("fire", "glow", 0.64)
WINDOW_DIM = ("fire", "glow", 0.46)
# The lamps along the deck's edge, which do glow.
EDGE_LAMP = ("lamp", "glow", 0.76)

# The foundation: half its deck's width, the deck, the foot of the belt under it, the bays' floor, the flat bottom;
# half the width under the belt; and where the straight part ends and the horn and the heel begin.
WIDE, TOP, BELT, FLOOR, BOTTOM = 10048 / 59000, 0.10, 0.04, -0.08, -0.12
SIDE = 0.158
HORN, HEEL = -0.66, 0.80
# How deep the bays are let in: their back wall, from the middle line.
BACK = 6048 / 59000
# The bays along each side (from, to), and the radiators between them (middle, half length, half height, fins).
BAYS = ((-0.325, -0.175), (0.50, 0.63))
SIDE_RADIATORS = ((-0.495, 0.105, 0.056, 44), (-0.02, 0.066, 0.05, 28), (0.30, 0.076, 0.05, 32), (0.735, 0.046, 0.044, 20))
RADIATOR_Z = -0.026
# The horn's and the heel's sections, from the deck down: height, how far the end reaches, half the end's width, half
# the width at the shoulder and where along it the shoulder is, half the width where it meets the straight part.


def horn_cut(z, along, slant):
    """A section of the horn under its deck. The sides of all of them lie in one upright plane and their corners are cut
    the same way, so that every face of the horn is flat."""
    shoulder = SIDE - 0.25 * (HORN - along)
    return (z, along - slant, shoulder - 0.8 * slant, shoulder, along, SIDE)


HORN_CUTS = ((TOP, -0.96, 0.100, WIDE, -0.875, WIDE), (0.045, -0.96, 0.100, WIDE, -0.875, WIDE), horn_cut(0.030, -0.868, 0.080),
             horn_cut(0.004, -0.815, 0.076), horn_cut(-0.026, -0.770, 0.072), horn_cut(-0.060, -0.738, 0.070), horn_cut(-0.088, -0.735, 0.070),
             horn_cut(-0.106, -0.748, 0.074), horn_cut(BOTTOM, -0.768, 0.078))
HEEL_CUTS = ((TOP, 0.95, 0.115, WIDE, 0.895, WIDE), (0.04, 0.95, 0.115, WIDE, 0.895, WIDE),
             (0.00, 0.905, 0.108, SIDE, 0.862, SIDE), (BOTTOM, 0.850, 0.103, 0.153, 0.807, SIDE))


def at(x, y, z):
    """A place of the body's frame in the model's axes."""
    return np.array([-x, z, y], dtype=np.float64)


def face(s, corners, out, mat):
    """A flat face of three or more corners in order, facing `out` (all in the body's frame)."""
    p, out = [at(*c) for c in corners], at(*out)
    for k in range(1, len(p) - 1):
        s.tri(p[0], p[k], p[k + 1], out, mat)


def box(s, lo, hi, mat, roof=None, skip=(), hit=False):
    """An upright box with no floor. `skip` leaves out faces by their way ("-x", "+y", "+z")."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    sides = {"-x": ((x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)), "+x": ((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)),
             "-y": ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)), "+y": ((x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)),
             "+z": ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))}
    ways = {"-x": (-1, 0, 0), "+x": (1, 0, 0), "-y": (0, -1, 0), "+y": (0, 1, 0), "+z": (0, 0, 1)}
    for way, corners in sides.items():
        if way not in skip:
            face(s, corners, ways[way], (roof or mat) if way == "+z" else mat)
    if hit:
        solid(s, lo, hi)


def solid(s, lo, hi):
    """A hit box between two corners, square to the station."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    x, z = (x0 + x1) / 2, (z0 + z1) / 2
    k = s.unit
    s.boxes.append(((x * k, (y0 + y1) / 2 * k, z * k), ((x1 - x0) / 2 * k, (y1 - y0) / 2 * k, (z1 - z0) / 2 * k), 0.0))


def panel(s, side, x, y, z, long, high, mat):
    """An upright patch on a wall that looks to the station's right (`side` 1) or left (-1)."""
    face(s, ((x, y - long, z - high), (x, y + long, z - high), (x, y + long, z + high), (x, y - long, z + high)), (side, 0, 0), mat)


def end_patch(s, way, x, y, z, wide, high, mat):
    """The same on a wall that looks along the station: to the horn (`way` -1) or to the heel (1)."""
    face(s, ((x - wide, y, z - high), (x + wide, y, z - high), (x + wide, y, z + high), (x - wide, y, z + high)), (0, way, 0), mat)


def rounded(half_long, half_high, corner, steps):
    """The outline of a rounded rectangle about its middle, `steps` straight pieces to a corner."""
    out = []
    for n, (cy, cz) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for k in range(steps + 1):
            a = np.pi / 2 * (n + k / steps)
            out.append((cy * (half_long - corner) + corner * np.cos(a), cz * (half_high - corner) + corner * np.sin(a)))
    return out


def radiator(s, side, x, y, z, half_long, half_high, fins, housing=0.0, mat=HULL):
    """A radiator that looks to the station's right or left: a round-cornered frame standing out of the wall at `x`
    (a distance from the middle line, to the side it looks to), and in it upright fins before the heat, which is
    brightest at their foot. With `housing` it is the open end of a round-cornered casing that long."""
    steps = 3 if s.fine else 2
    rim, deep = min(half_long, half_high) * 0.11, 0.006
    corner = min(half_long, half_high) * 0.42
    outer = rounded(half_long, half_high, corner, steps)
    inner = rounded(half_long - rim, half_high - rim, corner - rim * 0.6, steps)
    front, back = x + deep, x - housing
    count = len(outer)
    for k in range(count):
        (a, b), (c, d) = outer[k], outer[(k + 1) % count]
        (e, f), (g, h) = inner[k], inner[(k + 1) % count]
        face(s, ((side * front, y + a, z + b), (side * front, y + c, z + d), (side * front, y + g, z + h), (side * front, y + e, z + f)),
             (side, 0, 0), RIM)
        face(s, ((side * back, y + a, z + b), (side * front, y + a, z + b), (side * front, y + c, z + d), (side * back, y + c, z + d)),
             (0, (a + c) / 2 / half_long, (b + d) / 2 / half_high), mat)
    # the heat behind the fins, by bands, and the fins before it; both end under the frame's inner edge
    long, high, turn = half_long - rim * 0.75, half_high - rim * 0.75, corner - rim * 0.75

    def reach(up):
        """How far to each side the opening goes at the height `up` from its middle."""
        over = max(0.0, abs(up) - (high - turn))
        return long - turn + np.sqrt(max(0.0, turn * turn - over * over))

    back = side * (x + 0.0008)
    for lo, hi, heat in ((0.0, 0.07, HOT), (0.07, 0.17, HOT), (0.17, 0.29, WARM), (0.29, 0.42, FLAME), (0.42, 0.56, EMBER), (0.56, 0.72, DULL),
                         (0.72, 0.88, SOOT), (0.88, 1.0, SOOT)):
        z0, z1 = high * (2 * lo - 1), high * (2 * hi - 1)
        w0, w1 = reach(z0), reach(z1)
        face(s, ((back, y - w0, z + z0), (back, y + w0, z + z0), (back, y + w1, z + z1), (back, y - w1, z + z1)), (side, 0, 0), heat)
    pitch = 2 * (half_long - rim) / fins
    for n in range(fins):
        middle = pitch * (n + 0.5) - (half_long - rim)
        over = max(0.0, abs(middle) + pitch * 0.31 - (long - turn))
        most = high - turn + np.sqrt(max(0.0, turn * turn - over * over))
        for lo, hi, look in ((0.05, 0.24, EMBER), (0.24, 1.0, SLAT)):
            z0, z1 = max(-most, high * (2 * lo - 1)), min(most, high * (2 * hi - 1))
            if z1 > z0:
                panel(s, side, side * (x + deep * 0.55), y + middle, z + (z0 + z1) / 2, pitch * 0.31, (z1 - z0) / 2, look)


def pod(s, x, y, z, long, radius, across=False, hit=True):
    """A cargo pod lying on the deck: an eight-sided drum with bevelled ends. The large ones are hit
    boxes."""
    if hit:
        a, b = (long * 1.15, radius * 0.9) if across else (radius * 0.9, long * 1.15)
        solid(s, (x - a, y - b, z), (x + a, y + b, z + 1.95 * radius))
    sides = 8
    ring = [(np.cos(2 * np.pi * (k + 0.5) / sides), np.sin(2 * np.pi * (k + 0.5) / sides)) for k in range(sides)]

    def spot(along, r, k):
        c, d = ring[k % sides]
        return (x + along, y + r * c, z + radius + r * d) if across else (x + r * c, y + along, z + radius + r * d)

    way = (lambda a: (a, 0, 0)) if across else (lambda a: (0, a, 0))
    for k in range(sides):
        c, d = (ring[k][0] + ring[(k + 1) % sides][0]) / 2, (ring[k][1] + ring[(k + 1) % sides][1]) / 2
        out = (0, c, d) if across else (c, 0, d)
        face(s, (spot(-long, radius, k), spot(long, radius, k), spot(long, radius, k + 1), spot(-long, radius, k + 1)), out,
             RIM if k % 2 else HULL)
        for end in (-1, 1):
            tip = long * 1.22
            slope = tuple(p + q for p, q in zip(out, way(end)))
            face(s, (spot(end * long, radius, k), spot(end * long, radius, k + 1), spot(end * tip, radius * 0.62, k + 1),
                     spot(end * tip, radius * 0.62, k)), slope, HULL_DARK)
    for end in (-1, 1):
        face(s, [spot(end * long * 1.22, radius * 0.62, k) for k in range(sides)], way(end), WINDOW_DIM if end < 0 else SOOT)


def duct(s, points, radius, mat=HULL):
    """A thick pipe through `points`, its corners cut across."""
    sides = 8 if s.fine else 6
    points = [np.array(p, dtype=np.float64) for p in points]
    rings = []
    for n, p in enumerate(points):
        ways = [q / np.sqrt((q * q).sum()) for q in ([points[n] - points[n - 1]] if n else []) +
                ([points[n + 1] - points[n]] if n + 1 < len(points) else [])]
        along = sum(ways) / np.sqrt((sum(ways) ** 2).sum())
        u = np.cross(along, (0.31, 0.17, 0.93))
        u /= np.sqrt((u * u).sum())
        v = np.cross(along, u)
        rings.append([p + radius * (np.cos(a) * u + np.sin(a) * v) for a in 2 * np.pi * (np.arange(sides) + 0.5) / sides])
    for n in range(len(points) - 1):
        middle = (points[n] + points[n + 1]) / 2
        for k in range(sides):
            a, b, c, d = rings[n][k], rings[n + 1][k], rings[n + 1][(k + 1) % sides], rings[n][(k + 1) % sides]
            face(s, (a, b, c, d), (a + b + c + d) / 4 - middle, mat)


# -------------------------------------------------------------------------------------------------
# The foundation
# -------------------------------------------------------------------------------------------------
def end_of(s, cuts, way, join):
    """The horn (`way` -1) or the heel (1): a skin over its sections, the deck over it and the flat bottom under it."""
    def line(cut, side):
        z, tip, half, shoulder, along, last = cut
        return ((0.0, tip, z), (side * half, tip, z), (side * shoulder, along, z), (side * last, join, z))

    for side in (-1, 1):
        for n, (upper, lower) in enumerate(zip(cuts, cuts[1:])):
            a, b = line(upper, side), line(lower, side)
            for k in range(3):
                fall = -1.0 if abs(lower[1]) < abs(upper[1]) else 1.0
                lean = 0.0 if n == 0 else fall * 0.7
                out = ((0, way, lean), (side * 0.7, way, lean), (side, way * 0.3, lean))[k]
                face(s, (a[k], a[k + 1], b[k + 1], b[k]), out, HULL if n in (0, 1) else (HULL_DARK if n < 5 and way < 0 else HULL))
        face(s, (*line(cuts[0], side), (0.0, join, cuts[0][0])), (0, 0, 1), DECK)
        face(s, (*line(cuts[-1], side), (0.0, join, cuts[-1][0])), (0, 0, -1), HULL_DARK)


def foundation(s):
    end_of(s, HORN_CUTS, -1, HORN)
    end_of(s, HEEL_CUTS, 1, HEEL)
    face(s, ((-WIDE, HORN, TOP), (WIDE, HORN, TOP), (WIDE, HEEL, TOP), (-WIDE, HEEL, TOP)), (0, 0, 1), DECK)
    face(s, ((-SIDE, HORN, BOTTOM), (SIDE, HORN, BOTTOM), (SIDE, HEEL, BOTTOM), (-SIDE, HEEL, BOTTOM)), (0, 0, -1), HULL_DARK)
    ends = [HORN] + [v for bay in BAYS for v in bay] + [HEEL]
    for side in (-1, 1):
        wall = (side, 0, 0)
        # the belt under the deck, its lower lip, and the side below it between the bays
        face(s, ((side * WIDE, HORN, BELT), (side * WIDE, HEEL, BELT), (side * WIDE, HEEL, TOP), (side * WIDE, HORN, TOP)), wall, HULL)
        face(s, ((side * SIDE, HORN, BELT), (side * WIDE, HORN, BELT), (side * WIDE, HEEL, BELT), (side * SIDE, HEEL, BELT)), (0, 0, -1), HULL_DARK)
        for y0, y1 in zip(ends[::2], ends[1::2]):
            face(s, ((side * SIDE, y0, FLOOR), (side * SIDE, y1, FLOOR), (side * SIDE, y1, BELT), (side * SIDE, y0, BELT)), wall, HULL)
        face(s, ((side * SIDE, HORN, BOTTOM), (side * SIDE, HEEL, BOTTOM), (side * SIDE, HEEL, FLOOR), (side * SIDE, HORN, FLOOR)), wall, HULL_DARK)
        for number, (y0, y1) in enumerate(BAYS):
            recess(s, side, y0, y1, number)
        # the cheeks that carry the radiators: the belt let down over them, its ends cut on the slant
        for y, long, high, fins in SIDE_RADIATORS:
            a, b, foot = long + 0.05, long + 0.014, FLOOR - 0.016
            top, low = ((y - a, BELT), (y + a, BELT)), ((y - b, foot), (y + b, foot))
            face(s, ((side * WIDE, *low[0]), (side * WIDE, *low[1]), (side * WIDE, *top[1]), (side * WIDE, *top[0])), wall, HULL)
            face(s, ((side * SIDE, *low[0]), (side * WIDE, *low[0]), (side * WIDE, *low[1]), (side * SIDE, *low[1])), (0, 0, -1), HULL_DARK)
            for (p, q), way in (((low[0], top[0]), -1), ((low[1], top[1]), 1)):
                face(s, ((side * SIDE, *p), (side * WIDE, *p), (side * WIDE, *q), (side * SIDE, *q)), (0, way, -0.4), RIM)
            radiator(s, side, WIDE, y, RADIATOR_Z, long, high, fins)
    # hit boxes: the belt and deck, the foot, the core, what stands between the bays, the radiators' cheeks
    solid(s, (-WIDE, -0.880, BELT), (WIDE, 0.900, TOP))
    solid(s, (-SIDE, HORN, BOTTOM), (SIDE, HEEL, FLOOR))
    solid(s, (-BACK, HORN, FLOOR), (BACK, HEEL, BELT))
    for y0, y1 in zip(ends[::2], ends[1::2]):
        solid(s, (-SIDE, y0, FLOOR), (SIDE, y1, BELT))
    for y, long, high, _ in SIDE_RADIATORS:
        solid(s, (-WIDE - 0.005, y - long - 0.03, FLOOR - 0.016), (WIDE + 0.005, y + long + 0.03, BELT))
    # the horn: the end of its deck, the overhang under it in two, the waist and the foot; and the heel in two
    solid(s, (-0.134, -0.96, 0.036), (0.134, -0.880, TOP))
    solid(s, (-0.120, -0.915, 0.012), (0.120, HORN, BELT))
    solid(s, (-0.134, -0.850, -0.028), (0.134, HORN, 0.012))
    solid(s, (-0.136, -0.806, -0.095), (0.136, HORN, -0.028))
    solid(s, (-0.132, -0.835, BOTTOM), (0.132, HORN, -0.095))
    solid(s, (-0.140, 0.900, 0.02), (0.140, 0.95, TOP))
    solid(s, (-0.150, HEEL, BOTTOM), (0.150, 0.890, BELT))


def recess(s, side, y0, y1, number):
    """A bay let into the foundation's side: five dark walls, lamps in its roof, lit doors at its back, and a pod on
    its floor where the tug does not dock (berth)."""
    own = side > 0 and number == 0
    a, b = side * BACK, side * WIDE
    lip = side * SIDE
    face(s, ((a, y0, FLOOR), (a, y1, FLOOR), (a, y1, BELT), (a, y0, BELT)), (side, 0, 0), IRON_DARK)
    face(s, ((a, y0, FLOOR), (lip, y0, FLOOR), (lip, y1, FLOOR), (a, y1, FLOOR)), (0, 0, 1), DECK)
    face(s, ((a, y0, BELT), (b, y0, BELT), (b, y1, BELT), (a, y1, BELT)), (0, 0, -1), SOOT)
    face(s, ((a, y0, FLOOR), (lip, y0, FLOOR), (lip, y0, BELT), (a, y0, BELT)), (0, 1, 0), RUST)
    face(s, ((a, y1, FLOOR), (lip, y1, FLOOR), (lip, y1, BELT), (a, y1, BELT)), (0, -1, 0), RUST)
    # a raised frame about the mouth
    for lo, hi in (((SIDE, y0 - 0.008, FLOOR - 0.008), (WIDE, y0, BELT)), ((SIDE, y1, FLOOR - 0.008), (WIDE, y1 + 0.008, BELT)),
                   ((SIDE, y0, FLOOR - 0.008), (WIDE, y1, FLOOR))):
        x0, x1 = sorted((side * lo[0], side * hi[0]))
        box(s, (x0, lo[1], lo[2]), (x1, hi[1], hi[2]), RIM)
    doors = 5
    for k in range(doors):
        y = y0 + (y1 - y0) * (k + 0.5) / doors
        if not own or k != 2:   # (the tug's hatch is in the middle one's place)
            panel(s, side, side * (BACK + 0.001), y, FLOOR + 0.0055, 0.0035, 0.0055, EMBER if k % 2 else DULL)
        for n in range(6):
            panel(s, side, side * (BACK + 0.001), y - 0.0075 + 0.003 * n, FLOOR + 0.030 + 0.024 * (k % 3), 0.0008, 0.0006, WINDOW if n % 4 else WINDOW_DIM)
    for k in range(12):
        y, x = y0 + (y1 - y0) * (k // 2 + 0.5) / 6, 0.122 + 0.022 * (k % 2)
        face(s, ((side * x, y - 0.0045, BELT - 0.001), (side * (x + 0.0015), y - 0.0045, BELT - 0.001), (side * (x + 0.0015), y + 0.0045, BELT - 0.001),
                 (side * x, y + 0.0045, BELT - 0.001)), (0, 0, -1), WINDOW)
    # cargo on the floor, in stacks towards the ends; and pods where the tug does not dock
    rnd = np.random.RandomState(40 + number + (2 if side > 0 else 0))
    for k in range(12):
        y = y0 + (y1 - y0) * (0.05 + 0.18 * rnd.rand() + 0.72 * (k % 2))
        x, w, d = 0.112 + 0.034 * rnd.rand(), 0.0015 + 0.002 * rnd.rand(), 0.002 + 0.004 * rnd.rand()
        box(s, tuple(np.minimum((side * (x - w), y - d, FLOOR), (side * (x + w), y - d, FLOOR))), (max(side * (x - w), side * (x + w)), y + d, FLOOR + 0.003 + 0.006 * rnd.rand()),
            (IRON, RUST, RIM)[k % 3])
    if not own:
        middle = (y0 + y1) / 2
        for y in (middle - 0.018, middle, middle + 0.018):
            pod(s, side * 0.128, y, FLOOR, 0.011, 0.0055, across=True, hit=False)
        if side < 0:
            # (one hit box through the station's core for the pods of both sides, where there are two)
            solid(s, (-0.141, middle - 0.025, FLOOR), (0.141 if number else 0.0, middle + 0.025, FLOOR + 0.011))

# -------------------------------------------------------------------------------------------------
# The works on the deck
# -------------------------------------------------------------------------------------------------
# How high the works stand along the deck, over it: low at the horn, the great heap a third of the way, then rising
# and falling to the heel.
HEIGHTS = ((-0.80, 0.022), (-0.70, 0.045), (-0.58, 0.085), (-0.44, 0.125), (-0.30, 0.165), (-0.18, 0.175), (-0.06, 0.12), (0.06, 0.10),
           (0.16, 0.15), (0.26, 0.135), (0.36, 0.165), (0.46, 0.13), (0.56, 0.085), (0.68, 0.12), (0.78, 0.085), (0.88, 0.04))
# The works, row by row from the horn: (where the row begins and ends along the deck, where the blocks of it begin and
# end across it).
ROWS = (
    (-0.800, -0.735, ((-0.125, -0.045), (0.00, 0.08))),
    (-0.722, -0.625, ((-0.15, -0.025), (-0.01, 0.105))),
    (-0.610, -0.510, ((-0.155, -0.075), (-0.06, 0.13))),
    (-0.498, -0.375, ((-0.155, -0.055), (-0.043, 0.045))),
    (-0.363, -0.262, ((-0.155, -0.075), (-0.063, 0.055), (0.07, 0.14))),
    (-0.250, -0.140, ((-0.15, -0.04), (-0.028, 0.085))),
    (-0.128, -0.040, ((-0.155, -0.08), (-0.066, 0.045), (0.06, 0.145))),
    (-0.027, 0.060, ((-0.15, 0.065),)),
    (0.073, 0.170, ((-0.155, -0.06), (-0.047, 0.135))),
    (0.182, 0.262, ((-0.15, 0.095),)),
    (0.274, 0.385, ((-0.155, -0.075), (-0.062, 0.05), (0.064, 0.14))),
    (0.398, 0.490, ((-0.15, 0.075),)),
    (0.503, 0.610, ((-0.155, -0.055), (-0.042, 0.125))),
    (0.622, 0.718, ((-0.152, -0.03), (-0.018, 0.105))),
    (0.730, 0.818, ((-0.145, -0.035), (-0.022, 0.135))),
    (0.830, 0.900, ((-0.11, 0.09),)),
)
# The radiators among the works: which way each looks, its place, half its length and height, its fins, and how long
# its casing is. One with a casing has a hit box of its own; the others stand on a block's wall.
DECK_RADIATORS = (
    (1, 0.105, -0.435, 0.152, 0.058, 0.050, 28, 0.055),
    (1, 0.118, 0.010, 0.142, 0.040, 0.036, 20, 0.045),
    (1, 0.105, 0.220, 0.212, 0.036, 0.034, 18, 0.075),
    (1, 0.122, 0.440, 0.150, 0.036, 0.034, 18, 0.045),
    (-1, 0.1505, -0.196, 0.164, 0.042, 0.038, 18, 0.0),
    (-1, 0.1525, 0.670, 0.146, 0.038, 0.032, 16, 0.0),
)


def height_at(y):
    return float(np.interp(y, [a for a, _ in HEIGHTS], [b for _, b in HEIGHTS]))


def windows(s, rnd, lo, hi, walls, most):
    """Lit windows on a block's walls, in short level rows, some dim."""
    for _ in range(most):
        wall = walls[rnd.randint(len(walls))]
        tall = hi[2] - lo[2]
        z = lo[2] + tall * (0.12 + 0.7 * rnd.rand() ** 1.4)
        count, pitch = 2 + rnd.randint(5), 0.0030
        mat = WINDOW if rnd.rand() < 0.6 else WINDOW_DIM
        for k in range(count):
            if wall in ("+x", "-x"):
                y = lo[1] + 0.008 + (hi[1] - lo[1] - 0.03) * 0.99 * (rnd.rand() if k == 0 else 0) if k == 0 else y + pitch
                side = 1 if wall == "+x" else -1
                panel(s, side, (hi[0] if side > 0 else lo[0]) + side * 0.0008, y, z, 0.0008, 0.0006, mat)
            else:
                x = lo[0] + 0.008 + (hi[0] - lo[0] - 0.03) * rnd.rand() if k == 0 else x + pitch
                way = 1 if wall == "+y" else -1
                end_patch(s, way, x, (hi[1] if way > 0 else lo[1]) + way * 0.0008, z, 0.0008, 0.0006, mat)


# Which of the works, counted from the horn, are of two heights.
SPLIT = (3, 16)
LOOKS = (IRON, IRON_DARK, IRON, RUST, IRON_PALE, IRON_DARK)


def heap(s, rnd, lo, hi, count, most):
    """Boxes of many sizes on a flat roof (its corners `lo` and `hi`, at one height), large ones first."""
    wide, long = hi[0] - lo[0], hi[1] - lo[1]
    for n in range(count):
        size = 0.6 / (1 + 0.45 * n)
        w, d = wide * size * (0.6 + 0.8 * rnd.rand()), long * size * (0.6 + 0.8 * rnd.rand())
        x, y = lo[0] + (wide - w) * rnd.rand(), lo[1] + (long - d) * rnd.rand()
        box(s, (x, y, lo[2]), (x + w, y + d, lo[2] + most * (0.25 + 0.75 * rnd.rand())), LOOKS[rnd.randint(len(LOOKS))], roof=DECK)


def cuts(rnd, lo, hi, step):
    """Where a stretch is cut into pieces of about `step`, unevenly: its ends and the places between."""
    count = max(1, int(round((hi - lo) / step)))
    return [lo] + [lo + (hi - lo) * (n + 0.5 * (rnd.rand() - 0.5)) / count for n in range(1, count)] + [hi]


def cluster(s, rnd, lo, hi, mat):
    """The modules that fill a block, close together with a narrow gap between them. The lower one of them is, the
    higher the boxes on its roof, so that together they fill the block's hit box."""
    gap = 0.0016
    for x0, x1 in itertools.pairwise(cuts(rnd, lo[0], hi[0], 0.047)):
        for y0, y1 in itertools.pairwise(cuts(rnd, lo[1], hi[1], 0.043)):
            top = lo[2] + (hi[2] - lo[2]) * (1.0 - 0.2 * rnd.rand())
            a, b = (x0 + (gap if x0 > lo[0] else 0), y0 + (gap if y0 > lo[1] else 0)), (x1, y1)
            box(s, (*a, lo[2]), (*b, top), mat if rnd.rand() < 0.5 else LOOKS[rnd.randint(len(LOOKS))], roof=DECK)
            heap(s, rnd, (*a, top), (*b, top), 2, hi[2] - top + 0.007)


def block(s, rnd, lo, hi, split):
    """One of the works: a cluster of modules (two of unequal height if `split`), sheds against its walls, and its
    windows. The clusters are hit boxes."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    wide, long, tall = x1 - x0, y1 - y0, z1 - z0
    mat = LOOKS[rnd.randint(len(LOOKS))]
    if split:
        # the high part to one end or to the middle of the deck, the low part before it
        low = z0 + tall * (0.45 + 0.25 * rnd.rand())
        if wide > long:
            cut = x0 + wide * (0.4 + 0.2 * rnd.rand())
            parts = (((x0, y0, z0), (cut, y1, z1)), ((cut, y0, z0), (x1, y1, low))) if abs(x0) < abs(x1) else \
                (((cut, y0, z0), (x1, y1, z1)), ((x0, y0, z0), (cut, y1, low)))
        else:
            cut = y0 + long * (0.35 + 0.3 * rnd.rand())
            parts = (((x0, cut, z0), (x1, y1, z1)), ((x0, y0, z0), (x1, cut, low)))
    else:
        parts = ((lo, hi),)
    for a, b in parts:
        cluster(s, rnd, a, b, mat)
        solid(s, (a[0] - 0.0035, a[1] - 0.003, a[2]), (b[0] + 0.0035, b[1], b[2] + 0.010))
        windows(s, rnd, a, b, ("+x", "+x", "-x", "-y", "-y", "+y"), 4 + int((b[2] - a[2]) * 30))
        mat = LOOKS[rnd.randint(len(LOOKS))]
    # sheds against its walls: to the right and the left, and towards the horn
    foot = min(b[2] for _, b in parts) - z0
    for wall in ("+x", "-x", "-y", "+x", "-y", "+x", "-x"):
        out, h = 0.002 + 0.0045 * rnd.rand(), foot * (0.15 + 0.65 * rnd.rand())
        look = LOOKS[rnd.randint(len(LOOKS))]
        if wall == "-x" and any(side < 0 and not deep and y0 - long < y < y1 + long for side, _, y, _, long, _, _, deep in DECK_RADIATORS):
            continue                                          # (a radiator is on that wall)
        if wall == "-y":
            w = wide * (0.10 + 0.30 * rnd.rand())
            x = x0 + (wide - w) * rnd.rand()
            box(s, (x, y0 - out, z0), (x + w, y0, z0 + h), look, skip=("+y",))
        else:
            d = long * (0.10 + 0.28 * rnd.rand())
            y = y0 + (long - d) * rnd.rand()
            if wall == "+x":
                box(s, (x1, y, z0), (x1 + out, y + d, z0 + h), look, skip=("-x",))
            else:
                box(s, (x0 - out, y, z0), (x0, y + d, z0 + h), look, skip=("+x",))


def works(s):
    rnd = np.random.RandomState(1911)
    count = 0
    for y0, y1, across in ROWS:
        for x0, x1 in across:
            middle = (x0 + x1) / 2
            tall = height_at((y0 + y1) / 2) * (1.0 - 0.45 * (abs(middle) / 0.12) ** 1.5) * (0.82 + 0.34 * rnd.rand())
            lo = (x0, y0 + 0.005 * rnd.rand(), TOP)
            hi = (x1, y1 - 0.005 * rnd.rand(), TOP + max(0.014, tall))
            block(s, rnd, lo, hi, count in SPLIT)
            count += 1
    for side, x, y, z, long, high, fins, deep in DECK_RADIATORS:
        radiator(s, side, x, y, z, long, high, fins, housing=deep)
        if deep:
            # its casing, and what it stands on
            solid(s, (x - deep, y - long, z - high), (x, y + long, z + high))
            box(s, (x - deep, y - long * 0.8, TOP), (x, y + long * 0.8, z - high * 0.9), IRON_DARK, skip=("+z",))


# Where the loading galleries are, dark slots in the belt.
GALLERIES = (-0.12, 0.13, 0.43, 0.60)


def deck(s):
    """What lies on the open deck: pods, low sheds along both edges, painted lines at the horn, the edge's lamps, and
    the thick pipes from block to block."""
    rnd = np.random.RandomState(77)
    pod(s, 0.06, -0.885, TOP, 0.012, 0.0065, across=True)
    pod(s, 0.115, -0.840, TOP, 0.010, 0.0055, across=True)
    pod(s, 0.152, -0.205, TOP, 0.009, 0.0045, hit=False)
    pod(s, 0.155, 0.335, TOP, 0.009, 0.0045, hit=False)
    pod(s, -0.075, -0.875, TOP, 0.011, 0.006)
    for side in (-1, 1):
        y = -0.78
        while y < 0.86:
            long, wide, tall = 0.003 + 0.014 * rnd.rand() ** 1.5, 0.002 + 0.004 * rnd.rand(), 0.002 + 0.005 * rnd.rand()
            x = side * (0.150 + 0.008 * rnd.rand())
            clear = side < 0 or all(abs(y + long / 2 - p) > 0.045 for p in (-0.205, 0.335))
            if clear and rnd.rand() < 0.75:
                box(s, (x - wide, y, TOP), (x + wide, y + long, TOP + tall), (IRON, IRON_DARK, RUST)[rnd.randint(3)])
            y += long + 0.002 + 0.012 * rnd.rand()
        # lamps along the edge, every fifth out
        for n in range(29):
            y = -0.86 + 0.062 * n
            if n % 5 == 3 or y > 0.9:
                continue
            s.lamp(at(side * (WIDE + 0.0012), y, TOP - 0.006), np.array([0, 0, 0.0011]), np.array([0, 0.0008, 0]), at(side, 0, 0), EDGE_LAMP)
        # lit slots in the belt and in the side below it
        for n in range(60):
            y = HORN + (HEEL - HORN) * (n + 0.8 * rnd.rand()) / 60
            # (none on the galleries, nor on the sign over the tug's bay)
            free = all(abs(y - p) > 0.042 for p in GALLERIES) and abs(y - sum(BAYS[0]) / 2) > 0.03
            if rnd.rand() < 0.75 and free:
                panel(s, side, side * (WIDE + 0.0008), y, 0.058 + 0.022 * rnd.rand(), 0.0008 + 0.0016 * rnd.rand(), 0.0005,
                      WINDOW if rnd.rand() < 0.5 else WINDOW_DIM)
            if rnd.rand() < 0.6:
                panel(s, side, side * (SIDE + 0.0008), y, FLOOR - 0.010 - 0.022 * rnd.rand(), 0.0009, 0.0005, WINDOW_DIM)
        # loading galleries: dark slots along the belt
        for y in GALLERIES:
            panel(s, side, side * (WIDE + 0.0006), y, 0.068, 0.035, 0.0035, SOOT)
            for k in range(10):
                panel(s, side, side * (WIDE + 0.0014), y - 0.0306 + 0.0068 * k, 0.0665, 0.0016, 0.0007, WINDOW if k % 4 != 2 else WINDOW_DIM)
    # the landing deck's painted lines
    for x in (-0.10, -0.02, 0.09):
        face(s, ((x - 0.0005, -0.95, TOP + 0.0008), (x + 0.0005, -0.95, TOP + 0.0008), (x + 0.0005, -0.81, TOP + 0.0008), (x - 0.0005, -0.81, TOP + 0.0008)),
             (0, 0, 1), LINE)
    for y in (-0.935, -0.86, -0.815):
        half = 0.125 if y < -0.9 else 0.16
        face(s, ((-half, y - 0.0005, TOP + 0.0009), (half, y - 0.0005, TOP + 0.0009), (half, y + 0.0005, TOP + 0.0009), (-half, y + 0.0005, TOP + 0.0009)),
             (0, 0, 1), LINE)
    # pipes: out of a wall and down into the deck, and along the deck from one place to another
    for side, wall, y, x, z in ((1, 0.13, -0.55, 0.149, 0.055), (1, 0.14, -0.300, 0.158, 0.070), (1, 0.085, -0.165, 0.108, 0.085),
                                (1, 0.135, 0.100, 0.155, 0.060), (1, 0.125, 0.560, 0.146, 0.050), (-1, 0.150, -0.690, 0.162, 0.030),
                                (-1, 0.150, 0.030, 0.162, 0.060), (-1, 0.145, 0.780, 0.160, 0.040)):
        duct(s, [(side * (wall - 0.004), y, TOP + z), (side * (x - 0.012), y, TOP + z), (side * (x - 0.003), y, TOP + z - 0.003),
                 (side * x, y, TOP + z - 0.012), (side * x, y, TOP)], 0.0045)
    for side, x, y0, y1, z in ((1, 0.152, -0.115, -0.065, 0.016), (1, 0.156, 0.180, 0.262, 0.014), (-1, 0.163, 0.300, 0.420, 0.014)):
        duct(s, [(side * x, y0, TOP), (side * x, y0, TOP + z - 0.006), (side * x, y0 + 0.006, TOP + z), (side * x, y1 - 0.006, TOP + z),
                 (side * x, y1, TOP + z - 0.006), (side * x, y1, TOP)], 0.0035, RUST)


def berth(s):
    """Where the tug docks: at the back wall of the after bay on the right, low over the floor, its left side to the wall
    and its nose to the heel. Nothing stands out of the wall: a square hatch in it of two leaves in a round-cornered
    painted frame, the shape of the radiators' own, with a row of lit windows over it and four lamps."""
    y0, y1 = BAYS[0]
    y, z = s.alongside((BACK, WIDE), (y0, y1), (FLOOR, BELT))
    s.out = [1, 0, 0]                     # (let go, the tug is pushed straight off the wall, out of the mouth)
    x, side = BACK + 0.0010, (1, 0, 0)
    # the frame, and the dark gap between it and the leaves
    outer, inner = rounded(0.0052, 0.0050, 0.0014, 2), rounded(0.0042, 0.0040, 0.0008, 2)
    for k in range(len(outer)):
        (a, b), (c, d) = outer[k], outer[(k + 1) % len(outer)]
        (e, f), (g, h) = inner[k], inner[(k + 1) % len(inner)]
        face(s, ((x, y + a, z + b), (x, y + c, z + d), (x, y + g, z + h), (x, y + e, z + f)), side, LINE)
    face(s, [(x, y + a, z + b) for a, b in inner], side, SOOT)
    # the two leaves with the light between them, each of two plates, the upper with a small window
    x += 0.0004
    panel(s, 1, x, y, z, 0.00012, 0.0036, FLAME)
    for way in (-1, 1):
        middle = y + way * 0.00205
        panel(s, 1, x, middle, z - 0.0021, 0.0017, 0.0015, HULL)
        panel(s, 1, x, middle, z + 0.0016, 0.0017, 0.0020, HULL)
        panel(s, 1, x + 0.0004, middle, z + 0.0020, 0.0006, 0.0006, WINDOW)
    for k in range(6):
        panel(s, 1, BACK + 0.0010, y - 0.0040 + 0.0016 * k, z + 0.0064, 0.0005, 0.0004, WINDOW if k % 3 else WINDOW_DIM)
    for along, up in ((-0.0125, 0), (0.0125, 0), (-0.0125, 0.0100), (0.0125, 0.0100)):
        s.lamp(at(x - 0.0004, y + along, z + up), np.array([0, 0.0009, 0]), np.array([0, 0, 0.0009]), at(1, 0, 0), EDGE_LAMP)


def anvil(s):
    foundation(s)
    works(s)
    deck(s)
    berth(s)
    # where its smoke leaves it: over the four great radiators, and the two at the horn's side
    for side, x, y, z, long, high, _, deep in DECK_RADIATORS[:4]:
        s.vents.append((at(side * (x - deep / 2), y, z + high), at(0, 0, 1)))
    for y, long, high, _ in SIDE_RADIATORS[:2]:
        s.vents.append((at(WIDE, y, RADIATOR_Z + high), at(1, 0, 1)))
