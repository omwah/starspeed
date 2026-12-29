"""The shape of Lectern's station, the Vellid's archive: three rings about a dome of glass with the library in it.

    stations.build("lectern")        # tools/stations.py has the name, the size, the place and the record

Three rings lie in one plane round a drum with a geodesic dome on it, apart from each other, with open space between
them; eight enclosed corridors go straight out from the drum through all three, and a saddle of white and gold sits
where a corridor meets a ring. All of it is smooth white metal with gold bands. The rings' roofs have a sunken way
round them with gardens and small houses in it, their walls rows of small lit windows. Docks are let into the wall
of the outer ring, one half way between each two corridors, and a berth with its doors shut is under each saddle
there. The tug's is the one on the station's right.

Everything here is told in the body's frame and in the model's units: a place is (how far out from the middle, the
angle round it from the station's right toward its nose, how high). What is by chance is drawn from fixed seeds, so
every run is the same. Needs numpy only.
"""
import numpy as np

import anvil_station


def run(*entries):
    """A material lit by the sun whose colours are told one by one, the night's first: (ramp, entry) each."""
    return ("run", entries)


WHITE = run(("grey", 5), ("grey", 9), ("grey", 12), ("vellid", 13), ("vellid", 15))
# The upright plates, a tone lower in shade than the shoulders over them: the ring keeps its roundness turned from the sun.
WHITE_WALL = run(("grey", 4), ("grey", 7), ("grey", 10), ("vellid", 13), ("vellid", 15))
WHITE_WARM = run(("grey", 5), ("grey", 9), ("grey", 12), ("vellid", 13), ("vellid", 14))
WHITE_COOL = run(("grey", 5), ("grey", 9), ("grey", 12), ("grey", 13), ("grey", 14))
STONE = run(("grey", 2), ("grey", 4), ("grey", 6), ("grey", 8), ("grey", 10))
SHADE = run(("grey", 1), ("grey", 2), ("grey", 3), ("grey", 4), ("grey", 5))
GOLD = run(("paint", 2), ("paint", 8), ("paint", 12), ("glow", 21), ("glow", 24))
GOLD_DEEP = run(("paint", 2), ("paint", 6), ("paint", 9), ("paint", 12), ("paint", 14))
LEAF = run(("go", 0), ("go", 0), ("go", 1), ("go", 1), ("go", 2))
LEAF_PALE = run(("go", 0), ("go", 1), ("go", 1), ("go", 2), ("go", 2))
LAWN = run(("grey", 1), ("go", 0), ("go", 0), ("go", 1), ("go", 1))
FRAME_GOLD = run(("paint", 4), ("paint", 9), ("paint", 13), ("glow", 22), ("glow", 25))
# The inside of a dock, which has light of its own: hardly darker where the sun does not reach.
INSIDE = run(("grey", 11), ("grey", 11), ("vellid", 12), ("vellid", 13), ("vellid", 14))
INSIDE_GOLD = run(("paint", 9), ("paint", 9), ("paint", 11), ("paint", 13), ("glow", 24))
INSIDE_LEAF = run(("vellid", 13), ("vellid", 13), ("vellid", 14), ("vellid", 15), ("vellid", 15))
INSIDE_FLOOR = run(("grey", 7), ("grey", 7), ("grey", 8), ("grey", 9), ("grey", 10))
# Lit windows and what shines behind an arch: one colour however they are lit, with no glow of the game's about them.
WINDOW = ("fire", "glow", 0.76)
WINDOW_DIM = ("fire", "glow", 0.6)
WINDOW_DARK = ("lit", "grey", 0.22)
HALL = ("fire", "glow", 0.84)
# A row of windows from far off, where each is under a pixel wide.
ROW = ("fire", "glow", 0.6)
PANE = ("fire", "ice", 0.62)
LAMP = ("lamp", "glow", 0.92)

SPOKES = 8
SECTOR = 2 * np.pi / SPOKES
DEG = np.pi / 180

# The rings: the outline of each one's section, from the foot of its outer wall up, over and down the inner wall, as
# (how far out, how high), and what each stretch is: "w" white plates, "g" gold, "t" the sunken way of the gardens
# (its walls and its floor), "u" the underside.
OUTER = (((0.973, -0.062), (0.985, -0.051), (0.985, -0.045), (0.985, 0.012), (0.984, 0.016), (0.973, 0.036), (0.957, 0.048), (0.940, 0.0555),
          (0.924, 0.0595), (0.910, 0.061), (0.910, 0.054), (0.866, 0.054), (0.866, 0.061), (0.852, 0.060), (0.834, 0.054), (0.818, 0.043),
          (0.8045, 0.023), (0.803, 0.018), (0.803, -0.045), (0.803, -0.051), (0.815, -0.062)),
         "ugwgwwwwgtTtgwwwgwguU")
MIDDLE = (((0.692, -0.046), (0.702, -0.037), (0.702, -0.032), (0.702, 0.008), (0.7013, 0.011), (0.690, 0.028), (0.674, 0.037), (0.661, 0.041),
           (0.653, 0.042), (0.653, 0.036), (0.619, 0.036), (0.619, 0.042), (0.611, 0.041), (0.596, 0.037), (0.583, 0.027), (0.5727, 0.011),
           (0.572, 0.008), (0.572, -0.032), (0.572, -0.037), (0.582, -0.046)),
          "ugwgwwwgtTtgwwwgwguU")
INNER = (((0.444, -0.036), (0.452, -0.029), (0.452, -0.025), (0.452, 0.006), (0.4514, 0.009), (0.442, 0.0225), (0.431, 0.029), (0.425, 0.0305),
          (0.425, 0.026), (0.403, 0.026), (0.403, 0.0305), (0.397, 0.029), (0.386, 0.0225), (0.3766, 0.009), (0.376, 0.006), (0.376, -0.025),
          (0.376, -0.029), (0.384, -0.036)),
         "ugwgwwgtTtgwwgwguU")
RINGS = (OUTER, MIDDLE, INNER)


def fewer(ring, keep, marks):
    return tuple(ring[0][k] for k in keep), marks


# The same from far off: no lips, and the gardens flush with the roof.
FAR_RINGS = (fewer(OUTER, (1, 3, 5, 8, 13, 15, 17, 19), "wwwTwwwU"), fewer(MIDDLE, (1, 3, 5, 7, 12, 14, 16, 18), "wwwTwwwU"),
             fewer(INNER, (1, 3, 5, 6, 11, 12, 14, 16), "wwwTwwwU"))
# How each form is cut: pieces round each ring, and what of it is made (tools/stations.md).
DETAIL = {
    -3: {"round": (48, 40, 32), "lattice": 4, "lines": (0.016,), "drum": 24},
    -2: {"round": (80, 64, 48), "lattice": 8, "lines": (0.010, 0.006), "drum": 32},
    -1: {"round": (128, 96, 80), "lattice": 8, "lines": (0.0066, 0.0040), "drum": 48},
    1: {"round": (192, 160, 128), "lattice": 16, "lines": (0.0056, 0.0030, 0.0017), "drum": 96},
}
DETAIL[3] = DETAIL[1]

# The docks, on whole hit box units (16 of the fight's 36,000 to the model's unit). The wall is flat across a dock.
UNIT = 36000.0
FLAT = 4.1 * DEG
WALL = 35392 / UNIT                       # how far out the flat wall is
MOUTH = 2160 / UNIT                       # half its width: the docking view stands in the bay, 1,500 behind the tug
BACK, FLOOR, ROOF = 32800 / UNIT, -1632 / UNIT, 240 / UNIT
# The corridors.
WIDE, LOW, HIGH = 0.0175, -0.016, 0.028
# The drum and the dome.
DRUM, DOME, DOME_AT, DOME_HIGH = 0.232, 0.206, 0.040, 0.80


def at(r, t, z):
    """A place of the body's frame, told round the middle, in the model's axes."""
    return np.array([-r * np.cos(t), z, r * np.sin(t)])


def out_of(t, r=1.0, z=0.0):
    return at(r, t, z)


def along_of(t):
    return np.array([np.sin(t), 0.0, np.cos(t)])


UP = np.array([0.0, 1.0, 0.0])


def corridor_at(n):
    """The angle of a corridor: the docks are half way between them."""
    return (n + 0.5) * SECTOR


def dock_at(n):
    return n * SECTOR


def off_dock(t):
    """How far an angle is from the nearest dock's middle."""
    return (t + SECTOR / 2) % SECTOR - SECTOR / 2


def flat(r, t):
    """How far out a place of the outer ring is: its wall is flat across a dock, and its shoulder rounds that off."""
    a = off_dock(t)
    if r <= 0.92 or abs(a) > FLAT + 1e-9:
        return r
    return r - min(1.0, (r - 0.92) / 0.065) * max(0.0, r - WALL * r / 0.985 / np.cos(a))


def corridor_angles(count):
    """The cuts round the outer ring: even, but one at each edge of a dock's flat wall and of its mouth."""
    keep = [n * SECTOR + w * FLAT for n in range(SPOKES) for w in (-1, 1)]
    rest = [2 * np.pi * n / count for n in range(count) if min(abs(off_dock(2 * np.pi * n / count) - w * FLAT) for w in (-1, 1)) > 0.4 * 2 * np.pi / count]
    return sorted([k % (2 * np.pi) for k in keep] + rest)


def solid(s, middle_angle, half_wide, r0, r1, z0, z1):
    """A hit box square to the way out at an angle: so far out, so high, `half_wide` to each side."""
    k = s.unit
    c, n = np.cos(middle_angle), np.sin(middle_angle)
    r = (r0 + r1) / 2
    s.free.append((np.array([r * c, r * n, (z0 + z1) / 2]) * k, np.array([(r1 - r0) / 2, half_wide, (z1 - z0) / 2]) * k,
                   np.array([[c, -n, 0.0], [n, c, 0.0], [0.0, 0.0, 1.0]])))


def hoop_boxes(s, r0, r1, z0, z1, t0, t1, count):
    """Hit boxes for a stretch of a ring: each as far out as its arc is on the average."""
    half = (t1 - t0) / count / 2
    mean = (1 + np.cos(half)) / 2
    for n in range(count):
        solid(s, t0 + (2 * n + 1) * half, r1 * np.sin(half), r0 * mean, r1 * mean, z0, z1)


# -------------------------------------------------------------------------------------------------
# What is laid on a wall
# -------------------------------------------------------------------------------------------------
def patch(s, r, t, z, half_t, half_z, way, mat, proud=0.0008):
    """An upright patch on a round wall that faces outward (`way` 1) or inward (-1)."""
    r = flat(r, t) + way * proud
    a = half_t / r
    s.quad(at(r, t - a, z - half_z), at(r, t + a, z - half_z), at(r, t + a, z + half_z), at(r, t - a, z + half_z), way * out_of(t), mat)


def band(s, r, t0, t1, z0, z1, way, mat, proud=0.0008, step=2.5 * DEG):
    """A band along a round wall."""
    n = max(1, int(np.ceil((t1 - t0) / step)))
    for k in range(n):
        a, b = t0 + (t1 - t0) * k / n, t0 + (t1 - t0) * (k + 1) / n
        ra, rb = flat(r, a) + way * proud, flat(r, b) + way * proud
        s.quad(at(ra, a, z0), at(rb, b, z0), at(rb, b, z1), at(ra, a, z1), way * out_of((a + b) / 2), mat)


def windows(s, rnd, r, t0, t1, rows, way, step=0.0032, size=(0.0009, 0.0012), proud=0.0016):
    """Rows of small windows along a round wall, in pairs, most of them lit. From far off a row is one band."""
    if s.detail < 1:
        if s.detail == -1:
            for z in rows:
                band(s, r, t0, t1, z - size[1] * 0.8, z + size[1] * 0.8, way, ROW, proud)
        return
    count = int((t1 - t0) * r / step)
    for z in rows:
        for n in range(count):
            if n % 5 == 4:
                continue
            much = rnd.rand()
            t = t0 + (n + 0.5) * (t1 - t0) / count
            patch(s, r, t, z, size[0], size[1], way, WINDOW if much < 0.62 else WINDOW_DIM if much < 0.86 else WINDOW_DARK, proud)


def arch(s, r, t, z, half, high, way, mat, proud=0.0008, frame=None):
    """A pointed arch on a round wall, its foot's middle at `z`; `frame`: how wide the gold about it is."""
    def outline(grow):
        half_, high_ = half + grow, high + 1.6 * grow
        spring = high_ - 1.5 * half_
        side = [(half_, 0.0 - grow), (half_, spring), (0.82 * half_, spring + 0.62 * half_), (0.45 * half_, spring + 1.12 * half_), (0.0, high_)]
        return side + [(-a, b) for a, b in side[-2::-1]]

    def spot(p, lift):
        q = flat(r, t) + way * lift
        return at(q, t, z + p[1]) + along_of(t) * p[0]

    line = outline(0.0)
    middle = (0.0, high * 0.4)
    for p, q in zip(line, line[1:] + line[:1]):
        s.tri(spot(middle, proud), spot(p, proud), spot(q, proud), way * out_of(t), mat)
    if frame:
        edge = outline(frame)
        for k in range(len(line) - 1):
            s.quad(spot(line[k], proud), spot(edge[k], proud), spot(edge[k + 1], proud), spot(line[k + 1], proud), way * out_of(t), FRAME_GOLD)


def rib(s, outline, t, half, proud, mat, first, last, extra=0.0):
    """A band laid over a ring from its outer wall to its inner one: the stretch of the outline from `first` to `last`,
    standing `proud` of it."""
    line = lifted(outline, proud)[first:last + 1]
    under = outline[first:last + 1]
    edges = [t - half, t + half]
    for (a, b), (c, d) in zip(line, line[1:]):
        s.quad(at(flat(a, edges[0]), edges[0], b), at(flat(a, edges[1]), edges[1], b), at(flat(c, edges[1]), edges[1], d),
               at(flat(c, edges[0]), edges[0], d), np.array([-(d - b) * np.cos(t), a - c, (d - b) * np.sin(t)]), mat)
    if s.detail > 0:
        for e, way in zip(edges, (-1, 1)):
            for k in range(len(line) - 1):
                s.quad(at(flat(line[k][0], e), e, line[k][1]), at(flat(line[k + 1][0], e), e, line[k + 1][1]),
                       at(flat(under[k + 1][0], e), e, under[k + 1][1]), at(flat(under[k][0], e), e, under[k][1]), way * along_of(e), mat)


def lifted(outline, proud):
    """An outline moved out of itself by `proud` (its garden way is spanned level)."""
    out = []
    n = len(outline)
    for k in range(n):
        a, b = np.array(outline[max(0, k - 1)]), np.array(outline[min(n - 1, k + 1)])
        way = b - a
        normal = np.array([way[1], -way[0]]) / np.hypot(*way)
        out.append((outline[k][0] + proud * normal[0], outline[k][1] + proud * normal[1]))
    return out


def spanned(outline, marks):
    """An outline with its garden way closed over: from the gold band on one side of it straight to the other."""
    keep = [k for k in range(len(outline)) if not (0 < k < len(outline) and (marks[k] == "T" or marks[k - 1] == "T"))]
    return [outline[k] for k in keep]


# -------------------------------------------------------------------------------------------------
# The rings
# -------------------------------------------------------------------------------------------------
def ring_of(s, number):
    return (RINGS if s.detail > -2 else FAR_RINGS)[number]


def ring(s, number):
    """One ring's skin, swept round; the mouths of the docks are left open in the outer one's wall."""
    outline, marks = ring_of(s, number)
    count = DETAIL[s.detail]["round"][number]
    cuts = corridor_angles(count) if number == 0 else [2 * np.pi * n / count for n in range(count)]
    size = len(outline)
    walls = [k for k in range(size) if abs(outline[k][0] - outline[(k + 1) % size][0]) < 1e-9 and abs(outline[k][1] - outline[(k + 1) % size][1]) > 0.02]
    for n, t0 in enumerate(cuts):
        t1 = cuts[(n + 1) % len(cuts)]
        t1 = t1 + 2 * np.pi if t1 < t0 else t1
        mid = (t0 + t1) / 2
        for k in range(size):
            (a, b), (c, d) = outline[k], outline[(k + 1) % size]
            kind = marks[k]
            if number == 0 and k == walls[0] and abs(off_dock(mid)) < FLAT:
                continue
            mat = {"g": GOLD, "t": STONE, "T": LAWN, "u": STONE, "U": SHADE}.get(kind) or WHITE
            if kind == "T" and s.detail < -1:
                mat = (LAWN, WHITE_COOL, LAWN, STONE)[n % 4]      # (gardens and houses, as they run together from far off)
            normal = np.array([-(d - b) * np.cos(mid), a - c, (d - b) * np.sin(mid)])
            if kind == "w" and a - c < 0.5 * np.hypot(a - c, d - b):
                mat = WHITE_WALL
            s.quad(at(flat(a, t0), t0, b), at(flat(a, t1), t1, b), at(flat(c, t1), t1, d), at(flat(c, t0), t0, d), normal, mat)
    return walls


def fit_out(s, number, walls):
    """What is on a ring: its windows, arches and ribs, the gardens and houses on its roof, the lines under it."""
    outline, marks = RINGS[number]
    if s.detail < -1:
        # a line of light along each wall, in place of the windows
        for way, k in ((1, walls[0]), (-1, walls[1])):
            r, z = ring_of(s, number)[0][k][0], (outline[1][1] + outline[3][1]) / 2
            for n in range(SPOKES):
                for side in (-1, 1):
                    t0, t1 = sorted((corridor_at(n) + side * 4.6 * DEG, corridor_at(n) + side * (SECTOR / 2 - 5.6 * DEG)))
                    band(s, r, t0, t1, z - 0.004, z + 0.004, way, ROW, 0.002, 6 * DEG)
        return
    rnd = np.random.RandomState(40 + number)
    r_out, z0, z1 = outline[walls[0]][0], outline[walls[0]][1], outline[walls[0] + 1][1]
    r_in = outline[walls[1]][0]
    tall = z1 - z0
    # (from a corridor's saddle to the middle between two, or to a dock's edge)
    near, far = ((3.9 * DEG, SECTOR / 2 - 5.3 * DEG), (4.6 * DEG, SECTOR / 2), (6.6 * DEG, SECTOR / 2))[number]
    blocks = (2, 2, 1)[number]
    levels = ((0.27, 0.70), (0.30, 0.72), (0.5,))[number]
    rows = ((-0.0056, 0.0, 0.0056), (-0.0028, 0.0028), (-0.0056, 0.0, 0.0056))[number]
    for n in range(SPOKES):
        for side in (-1, 1):
            for b in range(blocks):
                lo = near + (far - near) * b / blocks + 0.5 * DEG
                hi = near + (far - near) * (b + 1) / blocks - 0.5 * DEG
                t0, t1 = sorted((corridor_at(n) + side * lo, corridor_at(n) + side * hi))
                for way, r in ((1, r_out), (-1, r_in)):
                    door = 0.0
                    if number and s.detail > -2:
                        # (three arches at one end of the block)
                        door = 0.034 / r if way > 0 else 0.028 / r
                        for k in range(3 if s.detail > 0 else 1):
                            t = (t1 - door / 2 if side < 0 else t0 + door / 2) + (k - 1) * 0.0095 / r * (s.detail > 0)
                            half, high = (0.0032, tall * 0.62) if s.detail > 0 else (0.011, tall * 0.55)
                            arch(s, r, t, z0 + tall * 0.12, half, high, way, WINDOW_DIM if k == 1 else HALL, frame=0.0012 if s.detail > 0 else None)
                    a, c = (t0, t1 - door) if side < 0 else (t0 + door, t1)
                    if s.detail < -1:
                        continue
                    for level in levels:
                        z = z0 + level * tall
                        reach = rows[-1] + 0.0034
                        band(s, r, a, c, z - reach, z + reach, way, SHADE)
                        if s.detail > 0:
                            for edge in (-1, 1):
                                band(s, r, a, c, z + edge * (reach + 0.0004) - 0.0004, z + edge * (reach + 0.0004) + 0.0004, way, FRAME_GOLD, 0.0012)
                        windows(s, rnd, r, a + 0.002, c - 0.002, [z + v for v in rows], way)
                # a rib at each end of a block
                if s.detail > -2:
                    whole = spanned(outline, marks)
                    for t in ([t0 - 0.5 * DEG] if side > 0 else [t1 + 0.5 * DEG]) if b else []:
                        rib(s, whole, t, 0.0032 / r_out, 0.0016, GOLD, 1, len(whole) - 2)
        if number:
            if s.detail > -2:
                whole = spanned(outline, marks)
                rib(s, whole, dock_at(n), 0.0045 / r_out, 0.0018, GOLD, 1, len(whole) - 2)
        elif s.detail > -2:
            # the two ribs that stand on each side of a dock, and the lines between plates on the shoulder
            whole = spanned(outline, marks)
            for side in (-1, 1):
                rib(s, whole, dock_at(n) + side * 4.75 * DEG, 0.0055, 0.0018, GOLD, 1, len(whole) - 2)
    if s.detail == -1:
        courts(s, number)
    if s.detail > 0:
        shoulder(s, number, rnd)
        seams(s, number)
        gardens(s, number, rnd)
        underneath(s, number, rnd)


def free_of(number, t, room):
    """True where the roof is clear of the saddles (and the ribs beside them)."""
    near = (3.7 * DEG, 4.4 * DEG, 6.4 * DEG)[number]
    a = (t % SECTOR) - SECTOR / 2
    return abs(a) > near + room


def shoulder(s, number, rnd):
    """Fine lines over the shoulders of a ring, where one plate ends and the next begins, each fourth of them gold."""
    outline, marks = RINGS[number]
    whole = spanned(outline, marks)
    way = next(k for k in range(4, len(outline)) if marks[k] == "t")
    count = (144, 112, 80)[number]
    for n in range(count):
        t = 2 * np.pi * (n + 0.5) / count
        if not free_of(number, t, 0.6 * DEG):
            continue
        line = lifted(whole, 0.0006)
        for part in (line[4:way], line[way + 1:-4]):
            for (a, b), (c, d) in zip(part, part[1:]):
                w = 0.0006 if n % 4 == 0 else 0.0004
                s.quad(at(a, t - w / a, b), at(a, t + w / a, b), at(c, t + w / c, d), at(c, t - w / c, d),
                       np.array([-(d - b) * np.cos(t), a - c, (d - b) * np.sin(t)]), GOLD_DEEP if n % 4 == 0 else STONE)


def seams(s, number):
    """The lines round a ring where one row of its shoulder's plates meets the next."""
    outline, _ = RINGS[number]
    count = DETAIL[s.detail]["round"][number]
    size = len(outline)
    line = lifted(outline, 0.0006)
    for k in ((6, size - 8), (6, size - 7), (5, size - 6))[number]:
        r, z = line[k]
        for n in range(count):
            t0, t1 = 2 * np.pi * n / count, 2 * np.pi * (n + 1) / count
            s.quad(at(r - 0.0004, t0, z + 0.0002), at(r - 0.0004, t1, z + 0.0002), at(r + 0.0004, t1, z - 0.0002), at(r + 0.0004, t0, z - 0.0002), UP, STONE)


def slab(s, r0, r1, t0, t1, z0, z1, mat, roof=None, lights=0, rnd=None):
    """A small house or a paved piece in the garden way: four walls and a roof, and lit windows on its long walls."""
    n = 1 if t1 - t0 < 1.5 * DEG else int(np.ceil((t1 - t0) / (1.5 * DEG)))
    for k in range(n):
        a, b = t0 + (t1 - t0) * k / n, t0 + (t1 - t0) * (k + 1) / n
        s.quad(at(r0, a, z1), at(r0, b, z1), at(r1, b, z1), at(r1, a, z1), UP, roof or mat)
        s.quad(at(r1, a, z0), at(r1, b, z0), at(r1, b, z1), at(r1, a, z1), out_of((a + b) / 2), mat)
        s.quad(at(r0, a, z0), at(r0, b, z0), at(r0, b, z1), at(r0, a, z1), -out_of((a + b) / 2), mat)
    for t, way in ((t0, -1), (t1, 1)):
        s.quad(at(r0, t, z0), at(r1, t, z0), at(r1, t, z1), at(r0, t, z1), way * along_of(t), mat)
    for k in range(lights):
        t = t0 + (t1 - t0) * (k + 0.5) / lights
        for r, way in ((r1, 1), (r0, -1)):
            patch(s, r, t, z0 + (z1 - z0) * 0.62, 0.0007, 0.0009, way, WINDOW if rnd.rand() < 0.7 else WINDOW_DIM, 0.0006)


def tree(s, rnd, r, t, z, size):
    """A tree: a small three-sided spire of leaves."""
    turn = rnd.rand() * 2
    foot = [at(r, t, z) + size * 0.55 * np.array([np.cos(turn + a), 0.0, np.sin(turn + a)]) for a in (0.0, 2.094, 4.189)]
    top = at(r, t, z + size * (1.1 + 0.5 * rnd.rand()))
    mat = LEAF if rnd.rand() < 0.6 else LEAF_PALE
    for k in range(3):
        a, b = foot[k], foot[(k + 1) % 3]
        s.tri(a, b, top, (a + b) / 2 - at(r, t, z) + 0.3 * size * UP, mat)


def gardens(s, number, rnd):
    """The sunken way round a ring's roof: courts with trees between low white houses and paved crossings."""
    outline, marks = RINGS[number]
    k = marks.index("T")
    (r1, z), (r0, _) = outline[k], outline[k + 1]
    lip = outline[k - 1][1] if marks[k - 1] == "t" else z + 0.006
    deep, wide = lip - z, r1 - r0
    pitch = 0.0215 / ((r0 + r1) / 2)
    count = int(round(2 * np.pi / pitch))
    pitch = 2 * np.pi / count
    for n in range(count):
        t = (n + 0.5) * pitch
        if not free_of(number, t, 0.3 * DEG):
            continue
        kind = (n * 7 + number) % 10
        half = pitch / 2
        if n % 7 in (5, 6):
            # between one garden and the next the roof is whole, with rows of small skylights in it
            slab(s, r0, r1, t - half, t + half, z, lip - 0.0004, WHITE)
            for q in range(5):
                for share in (0.3, 0.7):
                    r, c = r0 + wide * share, t + half * (q - 2) * 0.32
                    s.quad(at(r - 0.0022, c - 0.0009 / r, lip + 0.0002), at(r + 0.0022, c - 0.0009 / r, lip + 0.0002),
                           at(r + 0.0022, c + 0.0009 / r, lip + 0.0002), at(r - 0.0022, c + 0.0009 / r, lip + 0.0002), UP,
                           WINDOW_DIM if rnd.rand() < 0.5 else WINDOW_DARK)
            continue
        # a paved crossing at the end of every cell, level with the roof or a step under it
        slab(s, r0, r1, t + half * 0.80, t + half * 1.0, z, z + deep * (1.0 if n % 3 == 0 else 0.55), WHITE_WARM)
        if kind in (3, 7):
            # a house over the whole width, two storeys, with a gold line round its roof
            high = z + deep + 0.003 + 0.003 * rnd.rand()
            slab(s, r0 + 0.002, r1 - 0.002, t - half * 0.85, t + half * 0.75, z, high, WHITE, WHITE_COOL, 5, rnd)
            slab(s, r0 + wide * 0.3, r1 - wide * 0.3, t - half * 0.4, t + half * 0.3, high, high + 0.0022, GOLD_DEEP, STONE)
            continue
        # low houses along one side, a walk, and trees
        side = rnd.randint(2)
        a, b = (r0 + 0.001, r0 + wide * 0.30) if side else (r1 - wide * 0.30, r1 - 0.001)
        slab(s, a, b, t - half * 0.9, t + half * (0.1 + 0.6 * rnd.rand()), z, z + deep * (0.75 + 0.5 * rnd.rand()), WHITE_COOL if n % 2 else WHITE, WHITE,
             4, rnd)
        slab(s, r0 + wide * 0.48, r0 + wide * 0.54, t - half, t + half * 0.8, z, z + 0.0006, STONE)
        for _ in range((11, 8, 6)[number]):
            q = rnd.rand()
            r = r0 + wide * ((0.36 + 0.58 * q) if side else (0.06 + 0.58 * q))
            tree(s, rnd, r, t + half * (1.6 * rnd.rand() - 0.9), z, 0.0024 + 0.0018 * rnd.rand())


def courts(s, number):
    """The gardens from where the tug arrives: the whole roof between them, the houses and the crossings, no trees."""
    outline, marks = RINGS[number]
    k = marks.index("T")
    (r1, z), (r0, _) = outline[k], outline[k + 1]
    lip = outline[k - 1][1]
    count = int(round(2 * np.pi * (r0 + r1) / 2 / 0.0215))
    pitch = 2 * np.pi / count
    for n in range(count):
        t = (n + 0.5) * pitch
        if not free_of(number, t, 0.3 * DEG):
            continue
        if n % 7 == 5:
            slab(s, r0, r1, t - pitch / 2, t + pitch * 1.5, z, lip - 0.0004, WHITE)
        elif n % 7 != 6 and n % 2:
            wide = r1 - r0
            a, b = ((r0, r0 + wide * 0.4), (r1 - wide * 0.4, r1), (r0 + 0.002, r1 - 0.002))[n % 3]
            slab(s, a, b, t - pitch * 0.42, t + pitch * 0.42, z, lip + 0.001 * (n % 3), WHITE_COOL)


def underneath(s, number, rnd):
    """Under a ring: gold ribs across it, a gold line round it and lit windows in rows."""
    outline, _ = RINGS[number]
    (r1, z), (r0, _) = outline[0], outline[-1]
    count = (96, 72, 48)[number]
    for n in range(count):
        t = 2 * np.pi * n / count
        w = 0.0011
        s.quad(at(r0, t - w / r0, z - 0.0008), at(r0, t + w / r0, z - 0.0008), at(r1, t + w / r1, z - 0.0008), at(r1, t - w / r1, z - 0.0008), -UP, GOLD_DEEP)
        for m in range(6):
            q = t + 2 * np.pi / count * (m + 1) / 7
            for share in (0.3, 0.7):
                r = r0 + (r1 - r0) * share
                if rnd.rand() < 0.7:
                    s.quad(at(r - 0.0009, q - 0.0014 / r, z - 0.0008), at(r + 0.0009, q - 0.0014 / r, z - 0.0008), at(r + 0.0009, q + 0.0014 / r, z - 0.0008),
                           at(r - 0.0009, q + 0.0014 / r, z - 0.0008), -UP, WINDOW_DIM if rnd.rand() < 0.7 else WINDOW_DARK)


def saddle(s, number):
    """Where each corridor meets a ring: a white saddle over the whole ring between two broad gold bands, with tall
    arches in its outer face, a lantern on its back; and under it, on the outer ring, a berth with its doors shut."""
    outline, marks = ring_of(s, number)
    whole = spanned(outline, marks) if s.detail > -2 else list(outline)
    half = (2.45 * DEG, 2.95 * DEG, 4.3 * DEG)[number]
    edge = (1.0 * DEG, 1.2 * DEG, 1.7 * DEG)[number]
    high = (0.0085, 0.0075, 0.006)[number]
    r_out = max(r for r, _ in outline)
    for n in range(SPOKES):
        t = corridor_at(n)
        pieces = ((-half - edge, -half, high, GOLD), (-half, half, high * 0.62, WHITE), (half, half + edge, high, GOLD))
        if s.detail < -1:
            pieces = ((-half - edge * 0.6, half + edge * 0.6, high, GOLD),)
        for a, b, proud, mat in pieces:
            line = lifted(whole, proud)
            size = len(line)
            cuts = 2 if mat is WHITE and s.detail > -2 else 1
            for c in range(cuts):
                t0, t1 = t + a + (b - a) * c / cuts, t + a + (b - a) * (c + 1) / cuts
                mid = (t0 + t1) / 2
                for k in range(size):
                    (p, q), (u, v) = line[k], line[(k + 1) % size]
                    s.quad(at(p, t0, q), at(p, t1, q), at(u, t1, v), at(u, t0, v), np.array([-(v - q) * np.cos(mid), p - u, (v - q) * np.sin(mid)]),
                           GOLD_DEEP if k == size - 1 and mat is GOLD else mat)
            if mat is GOLD and s.detail > -2:
                for e, way in ((t + a, -1), (t + b, 1)):
                    for k in range(size):
                        p, q, u, v = line[k], line[(k + 1) % size], whole[(k + 1) % size], whole[k]
                        s.quad(at(p[0], e, p[1]), at(q[0], e, q[1]), at(u[0], e, u[1]), at(v[0], e, v[1]), way * along_of(e), GOLD)
        if s.detail > -2:
            face_r = r_out + high * 0.62
            foot, tall = ((0.004, 0.034), (-0.022, 0.032), (-0.018, 0.024))[number]
            step = (0.0105, 0.0095, 0.0085)[number]
            for k in (-1, 0, 1):
                arch(s, face_r, t + k * step / face_r, foot - 0.006 * abs(k) * (number == 0), step * 0.33, tall * (0.62 if number == 0 else 1.0), 1,
                     HALL if k == 0 else WINDOW, frame=0.0013 if s.detail > 0 else None)
            top = max(z for _, z in whole) + high * 0.62
            mid = (whole[0][0] + whole[-1][0]) / 2
            lantern(s, mid, t, top, (0.0125, 0.0105, 0.0085)[number])
            if s.detail > 0:
                saddle_back(s, lifted(whole, high * 0.62 + 0.0007), t, half, number, n)
            if number == 0:
                shut_berth(s, t, face_r)


def saddle_back(s, line, t, half, number, seed):
    """What is on a saddle between its gold bands: a thin gold arch inside each, seams between its plates, rows of small
    windows on its slopes and, in pairs, on the flat of its back."""
    rnd = np.random.RandomState(700 + 10 * number + seed)
    size = len(line)

    def over(a, b, c, w, mat):
        (p, q), (u, v) = a, b
        s.quad(at(p, c - w / p, q), at(p, c + w / p, q), at(u, c + w / u, v), at(u, c - w / u, v),
               np.array([-(v - q) * np.cos(c), p - u, (v - q) * np.sin(c)]), mat)

    for k in range(1, size - 2):
        for share, w, mat in ((0.86, 0.0011, GOLD), (0.45, 0.0004, STONE)):
            for way in (-1, 1):
                if share == 0.45 and k < 3:
                    continue             # (the arches are there)
                over(line[k], line[k + 1], t + way * share * half, w, mat)
    # the slopes and the back: windows across, a row for so much of the way over
    first = next(k for k in range(size) if line[k][1] > 0.35 * max(z for _, z in line) and k > 2)
    for k in range(first, size - 1):
        (a, b), (c, d) = line[k], line[k + 1]
        if d < 0.35 * max(z for _, z in line):
            break
        long = np.hypot(c - a, d - b)
        many = int(long / 0.0062)
        for m in range(many):
            f = (m + 0.5) / many
            r, z = a + (c - a) * f, b + (d - b) * f
            dr, dz = (c - a) / long * 0.0011, (d - b) / long * 0.0011
            normal = np.array([-(d - b) * np.cos(t), a - c, (d - b) * np.sin(t)])
            for way in (-1, 1):
                for q in range(4):
                    y = way * (0.54 + 0.075 * q) * half
                    mat = (WINDOW, WINDOW_DIM, WINDOW_DARK)[min(2, int(rnd.rand() * 3))]
                    e = 0.0008 / r
                    s.quad(at(r - dr, t + y - e, z - dz), at(r - dr, t + y + e, z - dz), at(r + dr, t + y + e, z + dz), at(r + dr, t + y - e, z + dz), normal, mat)


def lantern(s, r, t, z, size):
    """A low house on a saddle's back with a gold cap and a lamp on it."""
    slab(s, r - size, r + size, t - size * 0.9 / r, t + size * 0.9 / r, z - 0.004, z + size * 0.42, WHITE, GOLD_DEEP)
    slab(s, r - size * 0.55, r + size * 0.55, t - size * 0.5 / r, t + size * 0.5 / r, z + size * 0.42, z + size * 0.75, GOLD, GOLD_DEEP)
    if s.detail > 0:
        for k in range(5):
            for q, way in ((r + size, 1), (r - size, -1)):
                patch(s, q, t + (k - 2) * size * 0.32 / r, z + size * 0.22, size * 0.07, size * 0.11, way, WINDOW, 0.0005)
    half = size * 0.12
    s.lamp(at(r, t, z + size * 0.75 + 0.0004), out_of(t) * half, along_of(t) * half, UP, LAMP)


# -------------------------------------------------------------------------------------------------
# The docks
# -------------------------------------------------------------------------------------------------
def boxy(s, t, x, y0, y1, z0, z1, mat, way=1):
    """An upright patch square to the way out at the angle `t`: `x` out, from `y0` to `y1` along."""
    o, a = out_of(t), along_of(t)
    s.quad(*(o * x + a * y + UP * z for y, z in ((y0, z0), (y1, z0), (y1, z1), (y0, z1))), way * o, mat)


def framed(s, t, x, y, z, half_y, half_z, corner, thick, proud, steps, mat=FRAME_GOLD):
    """A gold frame with round corners about an opening in a wall `x` out: its face and its outer and inner edges."""
    o, a = out_of(t), along_of(t)
    outer = anvil_station.rounded(half_y + thick, half_z + thick, corner + thick, steps)
    inner = anvil_station.rounded(half_y, half_z, corner, steps)
    spot = lambda p, lift: o * (x + lift) + a * (y + p[0]) + UP * (z + p[1])
    for k in range(len(outer)):
        p, q, u, v = outer[k], outer[(k + 1) % len(outer)], inner[(k + 1) % len(inner)], inner[k]
        s.quad(spot(p, proud * 0.6), spot(q, proud * 0.6), spot(u, proud), spot(v, proud), o, mat)
        mid = a * (p[0] + q[0]) + UP * (p[1] + q[1])
        s.quad(spot(p, 0.0), spot(q, 0.0), spot(q, proud * 0.6), spot(p, proud * 0.6), mid, mat)
        s.quad(spot(v, proud), spot(u, proud), spot(u, 0.0), spot(v, 0.0), -mid, mat)
    return inner


def shut_berth(s, t, x):
    """A berth for a small ship under a saddle, its two doors shut."""
    x = x * np.cos(0.028 / x) + 0.0012
    y, z, half_y, half_z = 0.0, -0.0290, 0.0265, 0.0150
    if s.detail < 1:
        boxy(s, t, x, -half_y, half_y, z - half_z, z + half_z, GOLD_DEEP)
        boxy(s, t, x + 0.001, -half_y * 0.86, half_y * 0.86, z - half_z * 0.8, z + half_z * 0.8, STONE)
        return
    inner = framed(s, t, x, y, z, half_y, half_z, 0.006, 0.0032, 0.0022, 3)
    o, a = out_of(t), along_of(t)
    for k in range(len(inner)):
        p, q = inner[k], inner[(k + 1) % len(inner)]
        s.tri(o * x + UP * z, o * x + a * p[0] + UP * (z + p[1]), o * x + a * q[0] + UP * (z + q[1]), o, STONE)
    for k in range(-3, 4):
        boxy(s, t, x + 0.0006, k * 0.0072 - 0.0003, k * 0.0072 + 0.0003, z - half_z * 0.93, z + half_z * 0.93, WINDOW_DIM if k == 0 else GOLD_DEEP)
    for k in range(12):
        c = (k - 5.5) * 0.0038
        boxy(s, t, x + 0.0006, c - 0.0009, c + 0.0009, z + 0.0068, z + 0.0092, WINDOW if k % 4 else WINDOW_DIM)


def docks(s):
    """The docks in the outer ring's wall, one half way between each two corridors, all alike: a round-cornered mouth in
    a gold frame, a lit hall behind it, and in the back wall, low over the floor, the square door a ship lies at."""
    wall0, wall1 = OUTER[0][2 if s.detail > -2 else 1][1], OUTER[0][3][1]
    middle, half_z = (FLOOR + ROOF) / 2, (ROOF - FLOOR) / 2
    corner = 0.0105
    end = WALL * np.tan(FLAT)
    along, up = s.alongside((BACK, WALL), (-MOUTH, MOUTH), (FLOOR, ROOF))
    s.out = [1, 0, 0]                     # (let go, the tug is pushed straight out of the mouth)
    for n in range(SPOKES):
        t = dock_at(n)
        o, a = out_of(t), along_of(t)
        spot = lambda x, y, z: o * x + a * y + UP * z
        if s.detail < -1:
            boxy(s, t, WALL, -end, end, wall0, wall1, WHITE)
            boxy(s, t, WALL + 0.001, -MOUTH * 1.1, MOUTH * 1.1, FLOOR - 0.003, ROOF + 0.004, GOLD_DEEP)
            boxy(s, t, WALL + 0.002, -MOUTH * 0.95, MOUTH * 0.95, FLOOR + 0.002, ROOF - 0.002, SHADE)
            boxy(s, t, WALL + 0.003, -MOUTH * 0.8, MOUTH * 0.8, ROOF - 0.012, ROOF - 0.007, ROW)
            continue
        steps = 5 if s.detail > 0 else 2
        hole = anvil_station.rounded(MOUTH, half_z, corner, steps)
        # the wall about the mouth: from the wall's four corners to the mouth's round ones
        corners = [(end, wall1), (-end, wall1), (-end, wall0), (end, wall0)]
        size = len(hole)
        for k in range(4):
            mine = hole[k * (steps + 1):(k + 1) * (steps + 1)]
            for p, q in zip(mine, mine[1:]):
                s.tri(spot(WALL, *corners[k]), spot(WALL, p[0], middle + p[1]), spot(WALL, q[0], middle + q[1]), o, WHITE)
            p, q, far = mine[-1], hole[(k + 1) * (steps + 1) % size], corners[(k + 1) % 4]
            s.quad(spot(WALL, *corners[k]), spot(WALL, p[0], middle + p[1]), spot(WALL, q[0], middle + q[1]), spot(WALL, *far), o, WHITE)
        framed(s, t, WALL, 0.0, middle, MOUTH, half_z, corner, 0.0048, 0.0030, steps)
        # the hall: its floor, its roof, its two ends and its back wall
        s.quad(spot(BACK, -MOUTH, FLOOR), spot(WALL, -MOUTH, FLOOR), spot(WALL, MOUTH, FLOOR), spot(BACK, MOUTH, FLOOR), UP, INSIDE_FLOOR)
        s.quad(spot(BACK, -MOUTH, ROOF), spot(WALL, -MOUTH, ROOF), spot(WALL, MOUTH, ROOF), spot(BACK, MOUTH, ROOF), -UP, INSIDE_FLOOR)
        for way in (-1, 1):
            s.quad(spot(BACK, way * MOUTH, FLOOR), spot(WALL, way * MOUTH, FLOOR), spot(WALL, way * MOUTH, ROOF), spot(BACK, way * MOUTH, ROOF), -way * a, INSIDE)
        boxy(s, t, BACK, -MOUTH, MOUTH, FLOOR, ROOF, INSIDE)
        if s.detail < 1:
            boxy(s, t, BACK + 0.001, -MOUTH * 0.85, MOUTH * 0.85, ROOF - 0.013, ROOF - 0.009, ROW)
            boxy(s, t, BACK + 0.001, along - 0.007, along + 0.007, up - 0.007, up + 0.007, GOLD)
            continue
        hall(s, t, spot, along, up, n)


def hall(s, t, spot, along, up, number):
    """What is in a dock: light in its roof, a gallery of windows and arches, lines on its floor, and the door."""
    o, a = out_of(t), along_of(t)
    for k in range(7):
        y = (k - 3) * MOUTH * 0.27
        for x in (BACK + 0.016, BACK + 0.034, BACK + 0.052):
            s.quad(spot(x - 0.004, y - 0.0010, ROOF - 0.0004), spot(x + 0.004, y - 0.0010, ROOF - 0.0004), spot(x + 0.004, y + 0.0010, ROOF - 0.0004),
                   spot(x - 0.004, y + 0.0010, ROOF - 0.0004), -UP, HALL)
    # the gallery along the back wall: a gold ledge, windows over it, and pointed arches at each side of the door
    for y0, y1, z0, z1, mat in ((-MOUTH, MOUTH, ROOF - 0.0205, ROOF - 0.0195, INSIDE_GOLD), (-MOUTH, MOUTH, ROOF - 0.0055, ROOF - 0.0045, INSIDE_GOLD),
                                (-MOUTH, MOUTH, FLOOR, FLOOR + 0.0012, INSIDE_GOLD)):
        boxy(s, t, BACK + 0.0006, y0, y1, z0, z1, mat)
    for row in range(3):
        for k in range(34):
            if k % 6 == 5:
                continue
            y, z = (k - 16.5) * 0.00315, ROOF - 0.0085 - 0.0036 * row
            boxy(s, t, BACK + 0.0006, y - 0.0009, y + 0.0009, z - 0.0011, z + 0.0011, (WINDOW, WINDOW, WINDOW_DIM, WINDOW, WINDOW_DARK)[(k * 5 + row * 3 + number) % 5])
    for way in (-1, 1):
        for k in range(8):
            y = way * (0.0195 + 0.0043 * k)
            arch_flat(s, spot, o, BACK + 0.0006, y, FLOOR + 0.0012, 0.0013, 0.0082, HALL if k % 3 else WINDOW_DIM)
        # the ends: two rows of windows
        for row in range(2):
            for k in range(14):
                x, z = BACK + 0.006 + 0.0042 * k, ROOF - 0.010 - 0.006 * row
                y = way * (MOUTH - 0.0006)
                s.quad(spot(x - 0.001, y, z - 0.0012), spot(x + 0.001, y, z - 0.0012), spot(x + 0.001, y, z + 0.0012), spot(x - 0.001, y, z + 0.0012), -way * a,
                       WINDOW if (k + row) % 4 else WINDOW_DIM)
    # lines on the floor that lead in to the door, and small lamps let into it along the mouth
    for way in (-1, 1):
        y = along + way * 0.0165
        s.quad(spot(BACK + 0.004, y - 0.0005, FLOOR + 0.0004), spot(WALL - 0.003, y - 0.0005, FLOOR + 0.0004), spot(WALL - 0.003, y + 0.0005, FLOOR + 0.0004),
               spot(BACK + 0.004, y + 0.0005, FLOOR + 0.0004), UP, INSIDE_GOLD)
    for k in range(15):
        y = (k - 7) * MOUTH / 7.6
        s.quad(spot(WALL - 0.008, y - 0.0007, FLOOR + 0.0004), spot(WALL - 0.0066, y - 0.0007, FLOOR + 0.0004), spot(WALL - 0.0066, y + 0.0007, FLOOR + 0.0004),
               spot(WALL - 0.008, y + 0.0007, FLOOR + 0.0004), UP, WINDOW)
    door(s, t, spot, along, up)
    if number == 0:
        # the tug's own dock is marked: four lamps about the door
        for y, z in ((-0.0135, -0.001), (0.0135, -0.001), (-0.0135, 0.0125), (0.0135, 0.0125)):
            s.lamp(spot(BACK + 0.0010, along + y, up + z), a * 0.0010, UP * 0.0010, o, LAMP)


def arch_flat(s, spot, o, x, y, z, half, high, mat):
    line = [(half, 0.0), (half, high - 1.5 * half), (0.7 * half, high - 0.6 * half), (0.0, high), (-0.7 * half, high - 0.6 * half), (-half, high - 1.5 * half), (-half, 0.0)]
    for p, q in zip(line, line[1:]):
        s.tri(spot(x, y, z), spot(x, y + p[0], z + p[1]), spot(x, y + q[0], z + q[1]), o, mat)


def door(s, t, spot, y, z):
    """The door a ship lies at: a square with round corners, a gold frame about white leaves, a gold square standing on
    its corner across them with a lit pane in it."""
    o, a = out_of(t), along_of(t)
    x = BACK
    half = 0.0068
    inner = framed(s, t, x, y, z, half, half, 0.0020, 0.0014, 0.0012, 3, INSIDE_GOLD)
    for k in range(len(inner)):
        p, q = inner[k], inner[(k + 1) % len(inner)]
        s.tri(spot(x + 0.0004, y, z), spot(x + 0.0004, y + p[0], z + p[1]), spot(x + 0.0004, y + q[0], z + q[1]), o, INSIDE_LEAF)
    boxy(s, t, x + 0.0008, y - 0.00025, y + 0.00025, z - half, z + half, INSIDE_GOLD)
    for grow, lift, mat in ((0.0042, 0.0008, INSIDE_GOLD), (0.0034, 0.0011, INSIDE), (0.0015, 0.0014, HALL)):
        s.quad(spot(x + lift, y - grow, z), spot(x + lift, y, z - grow), spot(x + lift, y + grow, z), spot(x + lift, y, z + grow), o, mat)
    for p in (-1, 1):
        for q in (-1, 1):
            boxy(s, t, x + 0.0008, y + p * 0.0047 - 0.0008, y + p * 0.0047 + 0.0008, z + q * 0.0047 - 0.0008, z + q * 0.0047 + 0.0008, WINDOW)


# -------------------------------------------------------------------------------------------------
# The corridors
# -------------------------------------------------------------------------------------------------
def corridors(s):
    """Eight straight enclosed ways from the drum to the outer ring, white between gold edges, windowed on both sides."""
    fine = s.detail > 0
    r0, r1 = DRUM * 0.93, OUTER[0][-1][0]
    section = [(-WIDE, LOW + 0.004), (-WIDE, HIGH - 0.008), (-WIDE * 0.93, HIGH - 0.004), (-WIDE * 0.70, HIGH), (WIDE * 0.70, HIGH), (WIDE * 0.93, HIGH - 0.004),
               (WIDE, HIGH - 0.008), (WIDE, LOW + 0.004), (WIDE * 0.75, LOW), (-WIDE * 0.75, LOW)]
    kinds = (WHITE, GOLD, GOLD, WHITE_COOL, GOLD, GOLD, WHITE, GOLD_DEEP, STONE, GOLD_DEEP)
    if s.detail < -1:
        section = [(-WIDE, LOW), (-WIDE, HIGH), (WIDE, HIGH), (WIDE, LOW)]
        kinds = (WHITE, WHITE_COOL, WHITE, STONE)
    # what lies in the open: between the drum, the rings and their saddles
    open_ways = [(r0, INNER[0][-2][0] - 0.004), (INNER[0][1][0] + 0.004, MIDDLE[0][-2][0] - 0.005), (MIDDLE[0][1][0] + 0.005, OUTER[0][-2][0] - 0.005)]
    for n in range(SPOKES):
        t = corridor_at(n)
        o, a = out_of(t), along_of(t)
        rnd = np.random.RandomState(300 + n)
        spot = lambda r, y, z: o * r + a * y + UP * z
        size = len(section)
        for k in range(size):
            p, q = section[k], section[(k + 1) % size]
            out = a * (q[1] - p[1]) * -1 + UP * (q[0] - p[0])
            s.quad(spot(r0, *p), spot(r1, *p), spot(r1, *q), spot(r0, *q), out, kinds[k])
        if s.detail < -1:
            for way in (-1, 1):
                if s.detail == -2:
                    s.quad(*(spot(r, way * (WIDE + 0.001), z) for r, z in ((r0, 0.004), (r1, 0.004), (r1, 0.010), (r0, 0.010))), way * a, GOLD_DEEP)
            continue
        for lo, hi in open_ways:
            hoops = int(round((hi - lo) / 0.030))
            for k in range(hoops + 1):
                r = lo + (hi - lo) * k / hoops
                if fine or k % 2 == 0:
                    hoop(s, spot, o, section, r, 0.0016 if fine else 0.0022, GOLD)
            for k in range(hoops):
                x0, x1 = lo + (hi - lo) * k / hoops + 0.0034, lo + (hi - lo) * (k + 1) / hoops - 0.0034
                for way in (-1, 1):
                    y = way * (WIDE + 0.0006)
                    s.quad(*(spot(r, y, z) for r, z in ((x0, -0.0052), (x1, -0.0052), (x1, 0.0120), (x0, 0.0120))), way * a, SHADE)
                    for z in (-0.0024, 0.0034, 0.0092):
                        if not fine:
                            s.quad(*(spot(r, way * (WIDE + 0.0014), z + h) for r, h in ((x0, -0.001), (x1, -0.001), (x1, 0.001), (x0, 0.001))), way * a, ROW)
                            continue
                        many = int((x1 - x0) / 0.0032)
                        for m in range(many):
                            r = x0 + (x1 - x0) * (m + 0.5) / many
                            much = rnd.rand()
                            s.quad(*(spot(r + p * 0.0009, way * (WIDE + 0.0012), z + q * 0.0013) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))), way * a,
                                   WINDOW if much < 0.62 else WINDOW_DIM if much < 0.86 else WINDOW_DARK)
                if fine:
                    # skylights along its back
                    many = int((x1 - x0) / 0.0042)
                    for m in range(many):
                        r = x0 + (x1 - x0) * (m + 0.5) / many
                        s.quad(*(spot(r + p * 0.0014, q * 0.0036, HIGH + 0.0006) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))), UP, SHADE if (m + k) % 4 else WINDOW_DIM)


def hoop(s, spot, o, section, r, half, mat):
    """A gold hoop round a corridor."""
    size = len(section)
    grown = [(y * 1.09, z + (0.0016 if z > 0 else -0.0016)) for y, z in section]
    along = spot(0.0, 1.0, 0.0)
    for k in range(size):
        p, q = grown[k], grown[(k + 1) % size]
        out = along * (q[1] - p[1]) * -1 + UP * (q[0] - p[0])
        s.quad(spot(r - half, *p), spot(r + half, *p), spot(r + half, *q), spot(r - half, *q), out, mat)
        if s.detail > 0:
            for way in (-1, 1):
                s.quad(spot(r + way * half, *p), spot(r + way * half, *q), spot(r + way * half, *section[(k + 1) % size]), spot(r + way * half, *section[k]),
                       way * o, mat)


# -------------------------------------------------------------------------------------------------
# The drum, the dome and the library
# -------------------------------------------------------------------------------------------------
def turned(s, outline, sides, mats):
    """A shape turned about the middle: `outline` is (how far out, how high) points from the foot up."""
    for i, mat in enumerate(mats):
        (a, b), (c, d) = outline[i], outline[i + 1]
        for k in range(sides):
            t0, t1 = 2 * np.pi * k / sides, 2 * np.pi * (k + 1) / sides
            mid = (t0 + t1) / 2
            s.quad(at(a, t0, b), at(a, t1, b), at(c, t1, d), at(c, t0, d), np.array([-(d - b) * np.cos(mid), a - c, (d - b) * np.sin(mid)]),
                   mat(k) if callable(mat) else mat)


def drum(s):
    """What the dome stands on: a drum with gold rims, its foot drawn in to a lantern underneath."""
    sides = DETAIL[s.detail]["drum"]
    if s.detail < -1:
        turned(s, [(0.0, -0.095), (0.05, -0.095), (0.14, -0.066), (DRUM, -0.045), (DRUM, 0.024), (DRUM - 0.006, DOME_AT), (DOME, DOME_AT)], sides,
               [GOLD_DEEP, STONE, STONE, WHITE, GOLD, GOLD])
    else:
        turned(s, [(0.0, -0.104), (0.030, -0.104), (0.036, -0.096), (0.036, -0.090), (0.075, -0.082), (0.080, -0.080), (0.150, -0.060), (0.156, -0.057),
                   (DRUM - 0.012, -0.046), (DRUM, -0.036), (DRUM, -0.030), (DRUM - 0.003, -0.030), (DRUM - 0.003, 0.012), (DRUM + 0.002, 0.012),
                   (DRUM + 0.002, 0.020), (DRUM - 0.003, 0.026), (DRUM - 0.008, 0.027), (DRUM - 0.010, 0.034), (DOME + 0.010, 0.036), (DOME + 0.008, DOME_AT + 0.004),
                   (DOME - 0.002, DOME_AT + 0.004), (DOME - 0.002, DOME_AT - 0.004)], sides,
               [HALL, GOLD, GOLD, STONE, GOLD_DEEP, STONE, GOLD_DEEP, STONE, WHITE, GOLD, GOLD, WHITE, GOLD, GOLD, GOLD, WHITE, WHITE, WHITE, GOLD, FRAME_GOLD, GOLD])
    if s.detail > -2:
        rnd = np.random.RandomState(77)
        for n in range(SPOKES):
            t = dock_at(n)
            band(s, DRUM - 0.003, t - 14 * DEG, t + 14 * DEG, -0.0235, 0.0065, 1, SHADE)
            windows(s, rnd, DRUM - 0.003, t - 13.6 * DEG, t + 13.6 * DEG, [-0.0200, -0.0145, -0.0090, -0.0035, 0.0020], 1, 0.0034)
            if s.detail > 0:
                for way in (-1, 1):
                    band(s, DRUM - 0.003, t + way * 14.6 * DEG - 0.3 * DEG, t + way * 14.6 * DEG + 0.3 * DEG, -0.030, 0.012, 1, GOLD, 0.0016)
        s.lamp(at(0.0, 0.0, -0.1046), out_of(0.0) * 0.008, along_of(0.0) * 0.008, -UP, LAMP)


# The library: the terraces from the edge of the dome in, each (its inner and its outer wall's distance from the middle,
# the height of its foot and of its roof), in the model's units, over the dome's floor.
TERRACES = ((0.166, 0.186, 0.0, 0.020), (0.131, 0.150, 0.006, 0.032), (0.098, 0.116, 0.014, 0.046), (0.066, 0.083, 0.024, 0.061))


def library(s):
    """The library under the glass: four terraces of halls in rings, each higher than the one before, with courts and
    trees between them and eight straight ways up to a round reading hall in the middle, the lamp of which is lit."""
    base = DOME_AT
    fine = s.detail > 0
    sides = DETAIL[s.detail]["drum"]
    rnd = np.random.RandomState(55)
    if s.detail < -2:
        turned(s, [(DOME, base), (0.18, base + 0.012), (0.08, base + 0.055), (0.0, base + 0.080)], 16, [STONE, WHITE_WARM, ROW])
        return
    steps = [(DOME, base)]
    kinds = []
    for inner, outer, foot, _ in TERRACES:
        steps += [(outer + 0.004, base + foot), (inner - 0.004, base + foot)]
        kinds += [LAWN, STONE]
    steps += [(0.055, base + 0.034), (0.0, base + 0.034)]
    kinds += [LAWN, STONE]
    turned(s, steps, sides, kinds)
    for number, (inner, outer, foot, roof) in enumerate(TERRACES):
        lo, hi = base + foot, base + roof
        gap = 0.0052
        for n in range(SPOKES):
            # one hall between each two of the ways up
            t0, t1 = dock_at(n) - SECTOR / 2, dock_at(n) + SECTOR / 2
            a, b = t0 + gap / outer, t1 - gap / outer
            pieces = max(2, int(round((b - a) / (2 * np.pi / sides))))
            for k in range(pieces):
                p, q = a + (b - a) * k / pieces, a + (b - a) * (k + 1) / pieces
                mid = (p + q) / 2
                s.quad(at(outer, p, lo), at(outer, q, lo), at(outer, q, hi), at(outer, p, hi), out_of(mid), WHITE)
                s.quad(at(inner, p, lo), at(inner, q, lo), at(inner, q, hi), at(inner, p, hi), -out_of(mid), WHITE_WARM)
                s.quad(at(inner, p, hi), at(inner, q, hi), at(outer, q, hi), at(outer, p, hi), UP, WHITE_COOL)
                if s.detail > -2:
                    s.quad(at(outer + 0.0012, p, hi - 0.0016), at(outer + 0.0012, q, hi - 0.0016), at(outer + 0.0012, q, hi + 0.0008), at(outer + 0.0012, p, hi + 0.0008),
                           out_of(mid), FRAME_GOLD)
                    s.quad(at(outer - 0.0012, p, hi + 0.0008), at(outer - 0.0012, q, hi + 0.0008), at(outer + 0.0012, q, hi + 0.0008), at(outer + 0.0012, p, hi + 0.0008),
                           UP, FRAME_GOLD)
            for t, way in ((a, -1), (b, 1)):
                s.quad(at(inner, t, lo), at(outer, t, lo), at(outer, t, hi), at(inner, t, hi), way * along_of(t), WHITE)
            if not fine:
                for z in (0.3, 0.72):
                    band(s, outer, a, b, lo + (hi - lo) * z - 0.0018, lo + (hi - lo) * z + 0.0018, 1, WINDOW_DIM if s.detail == -1 else ROW, 0.0014, 6 * DEG)
                continue
            # an arcade of tall lit arches along the foot of the outer wall, windows over it; windows on the inner wall
            many = int((b - a) * outer / 0.0062)
            for k in range(many):
                t = a + (b - a) * (k + 0.5) / many
                arch(s, outer, t, lo + 0.0006, 0.0017, min(0.0125, (hi - lo) * 0.52), 1, HALL if rnd.rand() < 0.75 else WINDOW, 0.0006)
            upper = [z for z in np.arange(lo + 0.0155, hi - 0.003, 0.0042)]
            windows(s, rnd, outer, a, b, upper, 1, 0.0030, (0.0008, 0.0012), 0.0006)
            windows(s, rnd, inner, a, b, [z for z in np.arange(lo + 0.004, hi - 0.003, 0.0055)], -1, 0.0036, (0.0008, 0.0014), 0.0006)
            # houses of books on its roof, and lamps of glass between them
            for k in range(int((b - a) * outer / 0.0105)):
                t = a + (k + 0.6) * 0.0105 / outer
                if t + 0.004 / outer < b and rnd.rand() < 0.75:
                    slab(s, inner + 0.004, outer - 0.005, t - 0.0030 / outer, t + 0.0030 / outer, hi, hi + 0.0018 + 0.0026 * rnd.rand(), WHITE_WARM,
                         (GOLD_DEEP, WHITE_COOL, STONE)[rnd.randint(3)], 1, rnd)
            # trees in the court before it
            reach = (DOME - 0.006 if number == 0 else TERRACES[number - 1][0] - 0.006)
            for _ in range(int((b - a) * outer / 0.0052)):
                t, r = a + (b - a) * rnd.rand(), outer + 0.0055 + (reach - outer - 0.0055) * rnd.rand()
                tree(s, rnd, r, t, lo - (0.0 if number == 0 else 0.5 * (foot - TERRACES[number - 1][2])), 0.0030 + 0.0016 * rnd.rand())
    # the straight ways up, stepped, with a lit line along each side
    if s.detail > -2:
        for n in range(SPOKES):
            t = corridor_at(n)
            o, a = out_of(t), along_of(t)
            stops = [(DOME - 0.004, 0.0015)] + [(r, z + 0.0015) for inner, outer, z, _ in TERRACES for r in (outer + 0.004, inner - 0.004)] + [(0.052, 0.0355)]
            for (r, z), (q, h) in zip(stops, stops[1:]):
                for y0, y1, lift, mat in ((-0.0040, 0.0040, 0.0, WHITE_COOL), (-0.0046, -0.0036, 0.0005, HALL), (0.0036, 0.0046, 0.0005, HALL)):
                    s.quad(*(o * x + a * y + UP * (base + v + lift) for x, y, v in ((r, y0, z), (r, y1, z), (q, y1, h), (q, y0, h))), UP, mat)
    # the reading hall: a round of tall lit arches under a shallow gold dome with a lamp on it
    foot, top = base + 0.034, base + 0.076
    turned(s, [(0.046, foot), (0.046, top - 0.004), (0.049, top - 0.004), (0.049, top), (0.040, top + 0.007), (0.026, top + 0.013), (0.012, top + 0.016),
               (0.012, top + 0.022), (0.0, top + 0.026)], 48 if fine else 16, [WHITE, GOLD, GOLD, GOLD, GOLD, GOLD, HALL, GOLD])
    if s.detail > -2:
        for k in range(24 if fine else 12):
            t = 2 * np.pi * (k + 0.5) / (24 if fine else 12)
            arch(s, 0.046, t, foot + 0.004, 0.0040 if fine else 0.006, 0.030, 1, HALL, 0.0006, 0.0007 if fine else None)
        s.lamp(at(0.0, 0.0, top + 0.0262), out_of(0.0) * 0.004, along_of(0.0) * 0.004, UP, LAMP)


def glass(s, lattice, panes):
    """The dome: a lattice of gold lines, heavy ribs and two finer ranks between them, with panes of glass just inside."""
    look = DETAIL[s.detail]
    place = lambda p: at(1.0, 0.0, 0.0) * p[0] * DOME + np.array([0.0, 0.0, 1.0]) * p[1] * DOME + UP * (DOME_AT + p[2] * DOME * DOME_HIGH)
    way = lambda p: at(1.0, 0.0, 0.0) * p[0] + np.array([0.0, 0.0, 1.0]) * p[1] + UP * p[2]
    for a, b, rank in lattice(look["lattice"]):
        out = (a + b) / 2
        wide = np.cross(b - a, out)
        wide = wide * look["lines"][rank] / np.sqrt((wide * wide).sum())
        proud = 1.0 + 0.0012 * (2 - rank)
        s.quad(place((a - wide) * proud), place((b - wide) * proud), place((b + wide) * proud), place((a + wide) * proud), way(out),
               (FRAME_GOLD, GOLD, GOLD)[rank])
    for a, b, c in panes(look["lattice"]):
        s.tri(place(0.997 * a), place(0.997 * b), place(0.997 * c), way(a + b + c), PANE)
    s.lamp(at(0.0, 0.0, DOME_AT + DOME * DOME_HIGH * 1.004), out_of(0.0) * 0.0035, along_of(0.0) * 0.0035, UP, LAMP)


# -------------------------------------------------------------------------------------------------
# Its hit boxes
# -------------------------------------------------------------------------------------------------
def boxes(s):
    """The boxes: the rings cut into straight pieces, open at the docks and between the rings and the corridors, so that
    the tug flies through the gaps; the corridors, two on one line through the drum in one; the drum and the dome."""
    node = 3.45 * DEG
    r0, r1, z0, z1 = 0.803, 0.985, -0.062, 0.060
    for n in range(SPOKES):
        t = dock_at(n)
        solid(s, t, WALL * np.tan(FLAT), r0, BACK, z0, z1)                                # behind the dock
        solid(s, t, WALL * np.tan(FLAT), BACK, WALL, z0, FLOOR)                           # its floor
        solid(s, t, WALL * np.tan(FLAT), BACK, WALL, ROOF, z1)                            # its roof
        for way in (-1, 1):
            # (its two ends, square to it, and the ring from there to the saddle)
            c, q = np.cos(t), np.sin(t)
            y0, y1 = MOUTH, 0.0920
            x, y = (BACK + WALL) / 2, way * (y0 + y1) / 2
            s.free.append((np.array([x * c - y * q, x * q + y * c, (FLOOR + ROOF) / 2]) * s.unit,
                           np.array([(WALL - BACK) / 2, (y1 - y0) / 2, (ROOF - FLOOR) / 2]) * s.unit,
                           np.array([[c, -q, 0.0], [q, c, 0.0], [0.0, 0.0, 1.0]])))
            lo, hi = sorted((t + way * 4.2 * DEG, t + way * (SECTOR / 2 - node)))
            hoop_boxes(s, r0, r1, z0, z1, lo, hi, 2)
        solid(s, corridor_at(n), 0.0605, r0 - 0.005, r1 + 0.005, z0 - 0.004, z1 + 0.008)
        # the middle ring and the inner one: a box at each saddle, and the pieces between
        for outline, edge, count, lift in ((MIDDLE, 4.15 * DEG, 3, 0.006), (INNER, 6.0 * DEG, 2, 0.004)):
            line = outline[0]
            a, b, low, high = line[-2][0], line[1][0], line[0][1], max(z for _, z in line)
            solid(s, corridor_at(n), b * np.sin(edge), a - 0.004, b + 0.004, low - lift * 0.6, high + lift)
            hoop_boxes(s, a, b, low, high - 0.002, corridor_at(n) + edge, corridor_at(n) + SECTOR - edge, count)
    for n in range(SPOKES // 2):
        solid(s, corridor_at(n), WIDE * 1.05, -0.81, 0.81, LOW - 0.001, HIGH + 0.001)
    # (a round thing is eight-sided: four slabs through the middle, one on another)
    for r, z0, z1 in ((DRUM * 0.98, -0.046, DOME_AT), (DOME * 0.97, DOME_AT, DOME_AT + 0.070), (DOME * 0.80, DOME_AT + 0.070, DOME_AT + 0.122)):
        for n in range(4):
            solid(s, n * SECTOR, r * np.tan(SECTOR / 2), -r, r, z0, z1)
    solid(s, 0.0, DOME * 0.45, -DOME * 0.45, DOME * 0.45, DOME_AT + 0.122, DOME_AT + 0.160)
    # (a lower ring on each step of the slabs, where a ship's nose went as far as 480 units into the glass)
    for r, z0, z1 in ((DOME * 0.88, DOME_AT + 0.070, DOME_AT + 0.090), (DOME * 0.62, DOME_AT + 0.122, DOME_AT + 0.142)):
        for n in range(4):
            solid(s, n * SECTOR, r * np.tan(SECTOR / 2), -r, r, z0, z1)
    solid(s, 0.0, 0.125, -0.125, 0.125, -0.075, -0.046)
    solid(s, 0.0, 0.035, -0.035, 0.035, -0.104, -0.075)


def lectern(s, lattice, panes):
    for number in range(3):
        walls = ring(s, number)
        fit_out(s, number, walls)
        saddle(s, number)
    docks(s)
    corridors(s)
    drum(s)
    library(s)
    glass(s, lattice, panes)
    boxes(s)
