"""The shapes of the three stations, one a people: triangles, what each is made of, hit boxes, the tug's dock.

    import stations
    made = stations.build("anvil")             # the model's shape (under 2,000 triangles)
    made = stations.build("anvil", detail=3)   # the picture's shape (round things rounder)
    made.tris, made.mats, made.lamps           # as ark.py's Parts has them
    stations.hull(made), stations.dock(made)   # its hit boxes and where the tug docks
    python3 tools/stations.py                  # prints each station's size, triangles, boxes and coverage

    lectern   the Vellid's great lantern: three paper bulbs one on another on a mast, the first with one lit
              belt, the second with two, the third with three (clause one, two, three), a necklace of twelve
              archive cells on a hoop round the middle one, four creased vanes at the foot, a lamp on a pole
    anvil     the Orrow's forge: an eight-sided hooped shaft, the crucible amidships with its belt of heat, the
              great ring round it on three spokes with a hearth at each spoke's end, six radiator panels and
              three stacks aft, the furnace's open bell astern, four ore tanks and the forged head forward
    shepherd  the Sesh's riding station: a mast through three hoops, each smaller towards the comet, seven
              tents round the outer one, two battened sails in a V, four tethers down to grapnels set in ice

Each is a thing of space: a spine with rings, spokes, panels, tanks and lines about it, nothing that stands on
ground, and nothing of any of them is laid out as a face. One builder serves the model of the set `bodies`
(tools/bodies3d.py), the ship viewer's mesh (tools/fight_tables.py) and Anvil's page (tools/systems.py), so the
three show the same station. tools/stations.md says what is of this script's own choosing.

Axes are the ships' (tools/models.md): +y up, +z along the spine, so +x is the station's left. The origin is on
the spine. One unit is `body_radius` units of the fight (BODIES), as a body's model has it: nothing lies further
than 1 from the origin. A place is given as (along the spine, out from it, the angle round it from +x towards
+y). A triangle's corners wind so that its face looks outward. Needs numpy only; the same on every run.

Every solid part is made by a call that adds its hit box with it, so the boxes follow the shape: a box is
square to the station or rolled about the spine's way (no other turn is used), as the ark's are.
"""
import sys

sys.dont_write_bytecode = True

import numpy as np

import ark as A

# The stations as bodies of the fight's space: `model` is its mesh's name in the set `bodies`, `body_radius` the
# model's unit in the fight's units (so its size; the ark's is 17,000 and she is 31,050 long), `body_mass` its
# pull on a ship: the ark's 5,650,000 times the square of how much farther its middle is from where the tug
# arrives than hers (38,021), which gives the tug at its arrival the pull she gives, 0.0020 fine units a frame
# a frame (tools/stations.md).
BODIES = {
    "lectern": {"model": "lectern_station", "body_radius": 33500, "body_mass": 39080000},
    "anvil": {"model": "anvil_station", "body_radius": 47000, "body_mass": 39080000},
    "shepherd": {"model": "shepherd_station", "body_radius": 25000, "body_mass": 39080000},
}
# Where each station lies and how it is turned, as a place's second body has them (tools/bodies_pair.md): `place`
# is [right, above, towards] from the world's middle in the units of the discs' distances (the game halves it),
# `axis` the way the model's +y (the station's up) points as a level ship that faces the world sees it, `turned`
# how far it is turned about that axis (65536 to a turn: its spine, which faces the ship at 0, goes to the ship's
# right), `docked` what the console says on docking. Chosen with pictures of the arrival (tools/stations.md).
PLACING = {
    "lectern": {"place": [-148657, 15566, -82887], "axis": [-480, -572, 665], "turned": 16657,
                "docked": "Docked at the great lantern."},
    "anvil": {"place": [132727, 4945, -99530], "axis": [-80, 436, -896], "turned": 14473,
              "docked": "Docked at the forge."},
    "shepherd": {"place": [76683, -24491, -133084], "axis": [-39, 963, 267], "turned": 3987,
                 "docked": "Docked at the riding station."},
}
NAMES = tuple(BODIES)
# A hit box's numbers are whole numbers of this many units of the fight: the game's boxes hold numbers to 32,767
# and a station was up to 240,000 units long (90,240 now).
HULL_UNIT = 16
# The tug bay of a station's cradle, in the fight's units: how deep it goes in from the cradle's outer face, how
# wide it is along the spine, how high, and how thick the cradle is under it, over it, behind it and at each end.
# The tug is 1,040 long, 430 wide and 373 high and lies in it nose inward (the ark's bay is 2,000 x 900 x 800).
BAY = {"deep": 2000, "wide": 912, "high": 800, "floor": 400, "roof": 400, "back": 2000, "end": 1152}
# The boom that carries the cradle (half its thickness) and the two arms at the bay's mouth (how far each reaches
# outward and downward, and half its thickness), in the fight's units.
BOOM = 640
ARM = {"out": 5600, "down": 2400, "half": 160}

# A material: (kind, ramp, place on the ramp). `lit` is lit by the sun; `lamp` shines by itself and the game lays
# a soft glow about it; `fire` shines by itself with no glow about it (a wide face of fire, whose glow would hide
# the station); `night` is lit by the sun and shines by itself where it is turned from it (paper or cloth with a
# lamp inside), its fourth number the place on the ramp `glow`.
DOCK_LAMP = ("lamp", "glow", 0.95)
# What each station's cradle is made of, and the dark of its bay (of its own place's colours).
DOCKS = {"lectern": (("lit", "dust", 0.46), ("lit", "dust", 0.1)), "anvil": (("lit", "grey", 0.3), ("lit", "grey", 0.08)),
         "shepherd": (("lit", "ice", 0.42), ("lit", "ice", 0.08))}

IRON = ("lit", "grey", 0.36)
IRON_DARK = ("lit", "grey", 0.24)
IRON_PLATE = ("lit", "grey", 0.5)
FORGED = ("lit", "orrow", 0.42)
FORGED_DARK = ("lit", "orrow", 0.3)
FORGED_HOT = ("lit", "orrow", 0.66)
SOOT = ("lit", "grey", 0.07)
HEAT = ("fire", "glow", 0.52)
HEARTH = ("fire", "glow", 0.7)
EMBER = ("fire", "glow", 0.34)
FORGE_LAMP = ("lamp", "glow", 0.84)

PAPER = ("night", "vellid", 0.95, 0.9)
PAPER_SHADE = ("night", "vellid", 0.82, 0.8)
CELL = ("night", "vellid", 0.88, 0.84)
CAP = ("lit", "dust", 0.38)
POLE = ("lit", "dust", 0.26)
HOOP = ("lit", "dust", 0.55)
VANE = ("lit", "vellid", 0.66)
VANE_SHADE = ("lit", "dust", 0.72)
BELT = ("lamp", "glow", 0.9)
CELL_LAMP = ("lamp", "glow", 0.78)

RIB = ("lit", "ice", 0.74)
LINE = ("lit", "ice", 0.52)
TENTS = (("night", "sesh", 0.62, 0.72), ("night", "sesh", 0.76, 0.8), ("night", "sesh", 0.9, 0.88))
TENT_FLOOR = ("lit", "sesh", 0.3)
SAIL = ("lit", "sesh", 0.94)
SAIL_SHADE = ("lit", "sesh", 0.8)
BATTEN = ("lit", "paint", 0.86)
ICE = ("lit", "ice", 0.9)
ICE_SHADE = ("lit", "ice", 0.66)
COIL = ("lit", "signal", 0.62)
HOOK = ("lit", "paint", 0.7)
RING_LAMP = ("lamp", "glow", 0.8)
BEAD = ("lamp", "sesh", 1.0)


def place(along, out=0.0, angle=0.0):
    """A place (along the spine, out from it, the angle round it) in the model's axes."""
    return np.array([out * np.cos(angle), out * np.sin(angle), along])


class Station(A.Parts):
    """A station's triangles (ark.py's Parts), its hit boxes, where its smoke leaves it, and its dock."""

    def __init__(self, name, detail):
        super().__init__()
        self.name = name
        self.fine = detail > 1
        self.unit = BODIES[name]["body_radius"]
        self.boxes = []          # (middle, half sizes, roll in degrees), in the body's frame and the fight's units
        self.slabs = []          # boxes square to the station given as whole units: (low corner, size)
        self.vents = []          # (place, way): where smoke leaves it, in the model's axes
        self.bay = None          # the tug bay: ((x0, x1), (y0, y1), (z0, z1)) in the body's frame, the fight's units
        self.dock = DOCKS[name]  # what its cradle is made of, and the dark of the bay

    # -- hit boxes ---------------------------------------------------------------------------------
    def hbox(self, along, out, angle, half_round, half_along, half_out):
        """A hit box about the place (along, out, angle), its own up turned outward from the spine: half as
        wide round the spine, along it and outward as given (the model's units). In the body's frame (x to
        the station's right, y along the spine, z up: the model's -x, z and y) a box rolled by `roll` has its
        own up at (sin roll, cos roll) in (x, z), as ark.py's have."""
        k = self.unit
        phi = np.arctan2(np.sin(angle), -np.cos(angle))
        middle = (-out * np.cos(angle) * k, along * k, out * np.sin(angle) * k)
        self.boxes.append((middle, (half_round * k, half_along * k, half_out * k), 90.0 - float(np.degrees(phi))))

    def squares(self, a0, a1, half):
        """A round thing on the spine as two squares, one turned an eighth."""
        for angle in (np.pi / 2, np.pi / 4):
            self.hbox((a0 + a1) / 2, 0.0, angle, half, (a1 - a0) / 2, half)

    def prism(self, a0, a1, radius):
        """A round of eight sides on the spine (its corners `radius` out): a slab through the spine for each
        pair of opposite sides, wider than its side so that its ends lie inside its neighbours, as the
        ark's are."""
        apothem = 0.94 * radius
        for n in range(4):
            self.hbox((a0 + a1) / 2, 0.0, np.radians(45.0 * (n + 0.5)), apothem * 0.5, (a1 - a0) / 2, apothem)

    # -- shapes ------------------------------------------------------------------------------------
    def lathe(self, profile, sides, mats, about=(0.0, 0.0), turn=0.0):
        """A shape turned about the spine's way: `profile` is (along, radius) points, `mats` a material for
        each stretch between two of them, or a call that gives one for a side's number. `about` is where
        its axis lies (out, angle)."""
        middle = place(0.0, *about)
        step = 2 * np.pi / sides
        for i, mat in enumerate(mats):
            (a0, r0), (a1, r1) = profile[i], profile[i + 1]
            for j in range(sides):
                t0, t1 = turn + j * step, turn + (j + 1) * step
                mid = (t0 + t1) / 2
                out = np.array([np.cos(mid), np.sin(mid), 0.0]) * abs(a1 - a0) + np.array([0.0, 0.0, r0 - r1]) * np.sign(a1 - a0)
                if abs(a1 - a0) < 1e-9:
                    out = np.array([0.0, 0.0, 1.0 if r0 > r1 else -1.0])
                p = [middle + place(a, r, t) for a, r, t in ((a0, r0, t0), (a1, r1, t0), (a1, r1, t1), (a0, r0, t1))]
                self.quad(p[0], p[1], p[2], p[3], out, mat(j) if callable(mat) else mat)

    def ring(self, along, radius, tube, chords, mat_of, turn=0.0):
        """A hoop round the spine of `chords` straight pieces, its tube of four sides, and a box for each."""
        for i in range(chords):
            a0, a1 = turn + 2 * np.pi * i / chords, turn + 2 * np.pi * (i + 1) / chords
            for j in range(4):
                b0, b1 = 2 * np.pi * (j + 0.5) / 4, 2 * np.pi * (j + 1.5) / 4
                p = [place(along + tube * np.sin(b), radius + tube * np.cos(b), a) for a, b in ((a0, b0), (a1, b0), (a1, b1), (a0, b1))]
                am, bm = (a0 + a1) / 2, (b0 + b1) / 2
                self.quad(p[0], p[1], p[2], p[3], (np.cos(bm) * np.cos(am), np.cos(bm) * np.sin(am), np.sin(bm)), mat_of(i))
            half = tube * np.cos(np.pi / 4)
            inner, outer = (radius - half) * np.cos(np.pi / chords), (radius + half) * np.cos(np.pi / chords)
            self.hbox(along, (inner + outer) / 2, (a0 + a1) / 2, (radius + half) * np.sin(np.pi / chords), half,
                      (outer - inner) / 2 + half * 0.25)

    def spoke(self, along, angle, r0, r1, half, sides, mat, half_b=None):
        """A straight bar outward from the spine, and its box."""
        half_b = half if half_b is None else half_b
        A.bar(self, place(along, r0, angle), place(along, r1, angle), half, sides, mat, half_b=half_b, ends=True)
        wide = max(half, half_b)
        self.hbox(along, (r0 + r1) / 2, angle, wide, wide, (r1 - r0) / 2)

    def slat(self, a0, a1, r0, r1, angle, half, mat, mat_back=None, boxed=True):
        """A flat panel in a plane through the spine: from `a0` to `a1` along it, `r0` to `r1` out, `half`
        thick each way; and its box."""
        middle = place((a0 + a1) / 2, (r0 + r1) / 2, angle)
        out = place(0.0, 1.0, angle)
        side = np.array([-np.sin(angle), np.cos(angle), 0.0])
        self.block(middle, side * half, np.array([0.0, 0.0, (a1 - a0) / 2]), out * (r1 - r0) / 2, mat, {0: mat_back or mat})
        if boxed:
            self.hbox((a0 + a1) / 2, (r0 + r1) / 2, angle, half * 1.2, (a1 - a0) / 2, (r1 - r0) / 2)

    def block(self, middle, u, v, w, mat, others=None, skip=()):
        """A box about `middle` with the half sides `u`, `v` and `w`. Its faces are numbered -u, +u, -v, +v,
        -w, +w: `others` gives a face another material, `skip` leaves faces open."""
        others = others or {}
        n = 0
        for axis, (p, q) in ((u, (v, w)), (v, (u, w)), (w, (u, v))):
            for way in (-1.0, 1.0):
                if n not in skip:
                    c = middle + way * axis
                    self.quad(c - p - q, c + p - q, c + p + q, c - p + q, way * axis, others.get(n, mat))
                n += 1

    def lamp(self, middle, u, v, out, mat, glow=None):
        """A flat lamp about `middle` with the half sides `u` and `v`, facing `out`."""
        middle, u, v = (np.asarray(k, dtype=np.float64) for k in (middle, u, v))
        self.quad(middle - u - v, middle + u - v, middle + u + v, middle - u + v, out, mat)
        size = float(np.sqrt((u * u).sum())) if glow is None else glow
        self.lamps.append((middle, size, mat[2]))

    # -- the tug's dock ----------------------------------------------------------------------------
    def body(self, x, y, z):
        """A place of the body's frame (the fight's units) in the model's axes."""
        return np.array([-x, z, y], dtype=np.float64) / self.unit

    def cradle(self, along, out, spine):
        """The tug dock: a boom from the spine (`spine` is its radius there) straight out to the station's
        right, and at its end a cradle whose back wall is `out` from the spine, with the tug bay in it,
        open outward; two arms and four lamps at the bay's mouth, two lamps on its back wall and a beacon
        over it. All of it is square to the station and on whole hit box units, so the bay's walls are
        the boxes' faces."""
        h = HULL_UNIT
        k = self.unit
        x0 = h * int(round(out * k / h))
        x1 = x0 + BAY["back"] + BAY["deep"]
        y0 = h * int(round((along * k - BAY["wide"] / 2 - BAY["end"]) / h))
        y1 = y0 + 2 * BAY["end"] + BAY["wide"]
        z0 = -(BAY["floor"] + BAY["high"] + BAY["roof"]) // 2
        z1 = z0 + BAY["floor"] + BAY["high"] + BAY["roof"]
        bx, by, bz = (x1 - BAY["deep"], x1), (y0 + BAY["end"], y0 + BAY["end"] + BAY["wide"]), (z0 + BAY["floor"], z0 + BAY["floor"] + BAY["high"])
        self.bay = (bx, by, bz)

        def face(lo, hi, way, mat):
            """A flat face between two corners of the body's frame that share one number, facing `way`."""
            flat = [n for n in range(3) if lo[n] == hi[n]][0]
            a, b = [n for n in range(3) if n != flat]
            c = []
            for pa, pb in ((lo[a], lo[b]), (hi[a], lo[b]), (hi[a], hi[b]), (lo[a], hi[b])):
                q = [0, 0, 0]
                q[flat], q[a], q[b] = lo[flat], pa, pb
                c.append(self.body(*q))
            self.quad(c[0], c[1], c[2], c[3], np.array([-way[0], way[2], way[1]], dtype=np.float64), mat)

        # the cradle's outside, its outer face round the mouth, and the bay's five walls
        face((x0, y0, z0), (x0, y1, z1), (-1, 0, 0), self.dock[0])
        face((x0, y0, z0), (x1, y0, z1), (0, -1, 0), self.dock[0])
        face((x0, y1, z0), (x1, y1, z1), (0, 1, 0), self.dock[0])
        face((x0, y0, z0), (x1, y1, z0), (0, 0, -1), self.dock[0])
        face((x0, y0, z1), (x1, y1, z1), (0, 0, 1), self.dock[0])
        for lo, hi in (((x1, y0, z0), (x1, by[0], z1)), ((x1, by[1], z0), (x1, y1, z1)),
                       ((x1, by[0], z0), (x1, by[1], bz[0])), ((x1, by[0], bz[1]), (x1, by[1], z1))):
            face(lo, hi, (1, 0, 0), self.dock[0])
        face((bx[0], by[0], bz[0]), (bx[1], by[1], bz[0]), (0, 0, 1), self.dock[0])
        face((bx[0], by[0], bz[1]), (bx[1], by[1], bz[1]), (0, 0, -1), self.dock[1])
        face((bx[0], by[0], bz[0]), (bx[1], by[0], bz[1]), (0, 1, 0), self.dock[1])
        face((bx[0], by[1], bz[0]), (bx[1], by[1], bz[1]), (0, -1, 0), self.dock[1])
        face((bx[0], by[0], bz[0]), (bx[0], by[1], bz[1]), (1, 0, 0), self.dock[1])
        self.slabs += [((x0, y0, z0), (x1 - x0, y1 - y0, bz[0] - z0)),                        # its floor
                       ((x0, y0, bz[1]), (x1 - x0, y1 - y0, z1 - bz[1])),                     # its roof
                       ((x0, y0, bz[0]), (bx[0] - x0, y1 - y0, bz[1] - bz[0])),               # the bay's back wall
                       ((bx[0], y0, bz[0]), (x1 - bx[0], by[0] - y0, bz[1] - bz[0])),         # its two ends
                       ((bx[0], by[1], bz[0]), (x1 - bx[0], y1 - by[1], bz[1] - bz[0]))]
        # the boom
        s0 = h * int(spine * k / h)
        ym = h * int(round((y0 + y1) / 2 / h))
        A.bar(self, self.body(s0, ym, 0), self.body(x0, ym, 0), BOOM / k, 4, self.dock[0])
        self.slabs.append(((s0, ym - BOOM, -BOOM), (x0 - s0, 2 * BOOM, 2 * BOOM)))
        # the lamps: the mouth's four corners, the back wall's two, the beacon over the mouth
        along_y, up, outward = self.body(0, 1, 0) * k, self.body(0, 0, 1) * k, np.array([-1.0, 0.0, 0.0])
        for y in by:
            for z in bz:
                self.lamp(self.body(x1 + 8, y, z), along_y * 110 / k, up * 110 / k, outward, DOCK_LAMP)
            inward = 140 if y == by[0] else -140
            self.lamp(self.body(bx[0] + 8, y + inward, (bz[0] + bz[1]) / 2), along_y * 80 / k, up * 80 / k, outward, DOCK_LAMP)
        self.lamp(self.body(x1 + 8, (y0 + y1) / 2, z1 - 160), along_y * 640 / k, up * 120 / k, outward, DOCK_LAMP)
        # the arms: from the outer face's lower corners outward and down, a lamp at each one's root and tip
        for y in (y0 + ARM["half"], y1 - ARM["half"]):
            p, q = (x1 - 160, z0 + 240), (x1 + ARM["out"], z0 - ARM["down"])
            A.bar(self, self.body(p[0], y, p[1]), self.body(q[0], y, q[1]), ARM["half"] / k, 3, self.dock[0], ends=True)
            long = float(np.hypot(q[0] - p[0], q[1] - p[1]))
            # (a rolled box's own right is (cos roll, -sin roll) in (x, z): it is laid along the arm)
            self.boxes.append((((p[0] + q[0]) / 2, y, (p[1] + q[1]) / 2), (long / 2, ARM["half"], ARM["half"]),
                               float(np.degrees(np.arctan2(p[1] - q[1], q[0] - p[0])))))
            for x, z in ((q[0] + 8, q[1]), (x1 + 8, z0 + 240)):
                self.lamp(self.body(x, y, z), along_y * 200 / k, up * 200 / k, outward, DOCK_LAMP)


# -------------------------------------------------------------------------------------------------
# The Orrow's forge
# -------------------------------------------------------------------------------------------------
def anvil(s):
    fine = s.fine
    sides = 8
    # the shaft, eight-sided and hooped, from the furnace to the head
    shaft, hoop = 0.034, 0.05
    profile, mats = [(-0.8, shaft)], []
    for along in (-0.62, -0.44, 0.28, 0.46, 0.64):
        for a, r, mat in ((along - 0.02, shaft, IRON), (along - 0.014, hoop, FORGED), (along + 0.014, hoop, FORGED),
                          (along + 0.02, shaft, FORGED)):
            profile.append((a, r))
            mats.append(mat)
    profile.append((0.78, shaft))
    mats.append(IRON)
    s.lathe(profile, sides, mats)
    s.squares(-0.8, 0.78, hoop * 0.9)
    # the head across the bow: forged, eight-sided, its sides hot and cold by turns
    s.lathe([(0.76, shaft), (0.8, 0.2), (0.92, 0.2), (0.96, 0.13), (0.96, 0.0)], sides,
            [IRON_DARK, lambda j: FORGED_HOT if j % 2 else FORGED, IRON_PLATE, IRON])
    s.prism(0.76, 0.96, 0.2)
    # the crucible amidships, the belt of heat round it
    s.lathe([(-0.27, shaft), (-0.21, 0.2), (-0.13, 0.24), (-0.07, 0.24), (-0.035, 0.245), (0.0, 0.24), (0.06, 0.24),
             (0.13, 0.2), (0.19, shaft)], sides,
            [IRON_DARK, FORGED_DARK, lambda j: IRON if j % 2 else IRON_PLATE, HEAT, HEAT, lambda j: IRON if j % 2 else IRON_PLATE,
             FORGED_DARK, IRON_DARK])
    s.lamps.append((place(-0.035), 0.3, HEAT[2]))
    s.prism(-0.25, 0.17, 0.245)
    # the great ring round it on three spokes, forge lamps on its rim, and a hearth at each spoke's end:
    # a short drum on the ring, its mouth open aft and lit from the fire inside
    ring_at, ring_r, tube, chords = -0.035, 0.52, 0.034, 16
    s.ring(ring_at, ring_r, tube, chords, lambda i: IRON if (i // 2) % 2 else IRON_DARK, turn=np.pi / chords)
    for n in range(3):
        angle = np.radians(90.0 + 120.0 * n)
        s.spoke(ring_at, angle, 0.22, ring_r - tube * 0.6, 0.022, 6 if fine else 4, FORGED)
        about = (ring_r, angle)
        s.lathe([(-0.14, 0.0), (-0.14, 0.066), (-0.1, 0.075), (0.05, 0.075), (0.09, 0.05), (0.09, 0.0)], 12 if fine else 6,
                [SOOT, IRON_DARK, FORGED, IRON_DARK, IRON], about=about)
        s.lathe([(-0.125, 0.0), (-0.125, 0.056)], 12 if fine else 6, [HEARTH], about=about)
        s.lamps.append((place(-0.125, ring_r, angle), 0.07, HEARTH[2]))
        s.hbox(-0.025, ring_r, angle, 0.066, 0.115, 0.066)
        s.vents.append((place(-0.14, ring_r, angle), np.array([0.0, 0.0, -1.0])))
    for n in range(chords):
        if n % 5 == 2:
            continue                                          # (some are out)
        angle = 2 * np.pi * (n + 0.5) / chords + np.pi / chords
        out = place(0.0, 1.0, angle)
        side = np.array([-np.sin(angle), np.cos(angle), 0.0])
        s.lamp(place(ring_at, ring_r + tube * 0.74, angle), side * 0.012, np.array([0, 0, 0.012]), out, FORGE_LAMP)
    # six radiator panels aft, dark, each with the heat showing along its root
    for n in range(6):
        angle = np.radians(30.0 + 60.0 * n)
        s.slat(-0.72, -0.36, 0.05, 0.4, angle, 0.006, IRON_DARK, IRON)
        for side in (-1.0, 1.0):
            way = side * np.array([-np.sin(angle), np.cos(angle), 0.0])
            s.lamp(place(-0.54, 0.085, angle) + way * 0.0065, np.array([0, 0, 0.17]), place(0, 0.022, angle), way, EMBER, glow=0.03)
            s.lamp(place(-0.54, 0.39, angle) + way * 0.0065, np.array([0, 0, 0.17]), place(0, 0.006, angle), way, FORGED_HOT, glow=0.0)
    s.lamps = [lamp for lamp in s.lamps if lamp[1] > 0.0]
    # the furnace astern: its block, three stacks out of it, and its open bell with the fire in it
    s.lathe([(-0.8, shaft), (-0.8, 0.1), (-0.84, 0.11), (-0.96, 0.19), (-0.9, 0.15), (-0.9, 0.0)], 16 if fine else sides,
            [SOOT, IRON, FORGED_DARK, SOOT, HEARTH])
    s.lamps.append((place(-0.92), 0.2, HEARTH[2]))
    s.squares(-0.96, -0.8, 0.15)
    for n in range(3):
        angle = np.radians(30.0 + 120.0 * n)
        s.spoke(-0.77, angle, 0.04, 0.3, 0.03, 6 if fine else 4, IRON, half_b=0.02)
        out = place(0.0, 1.0, angle)
        s.lamp(place(-0.77, 0.301, angle), np.array([-np.sin(angle), np.cos(angle), 0.0]) * 0.014, np.array([0, 0, 0.014]), out, HEAT)
        s.vents.append((place(-0.77, 0.3, angle), out))
    # four ore tanks about the shaft, forward
    for n in range(4):
        about = (0.105, np.radians(45.0 + 90.0 * n))
        s.lathe([(0.3, 0.0), (0.31, 0.045), (0.33, 0.062), (0.44, 0.062), (0.45, 0.066), (0.47, 0.066), (0.48, 0.062), (0.59, 0.062),
                 (0.61, 0.045), (0.62, 0.0)], 12 if fine else 6,
                [IRON, IRON_PLATE, IRON_PLATE, FORGED, FORGED, FORGED, IRON_PLATE, IRON_PLATE, IRON], about=about)
        s.hbox(0.46, about[0], about[1], 0.062, 0.16, 0.062)
    # the tug dock, on a boom to the station's right between the tanks and the head
    s.cradle(0.7, 0.3, hoop)


# -------------------------------------------------------------------------------------------------
# The Vellid's great lantern
# -------------------------------------------------------------------------------------------------
def lectern(s):
    fine = s.fine
    sides = 24 if fine else 12
    mast = 0.012
    s.lathe([(-0.96, 0.0), (-0.96, mast), (0.9, mast), (0.9, 0.0)], 6, [POLE, POLE, POLE])
    s.hbox(-0.03, 0.0, np.pi / 2, mast, 0.93, mast)
    # three bulbs of paper, one on another, ribbed and capped; the first has one lit belt, the second two,
    # the third three
    for count, (middle, radius, half) in enumerate(((-0.44, 0.22, 0.19), (0.08, 0.26, 0.2), (0.52, 0.19, 0.17)), start=1):
        paper = lambda j: PAPER if j % 2 else PAPER_SHADE
        belts = [middle + half * 0.3 * (n - (count - 1) / 2) for n in range(count)]
        thin = half * 0.045

        def bulge(a):
            """The bulb's radius at `a`: a ball flattened at its two ends."""
            t = (a - middle) / half
            return radius * (0.34 + 0.66 * np.sqrt(max(0.0, 1.0 - t * t)) ** 0.9)

        cuts = [middle - half * 0.92, middle - half * 0.72, middle - half * 0.42] + \
            [a + k * thin for a in belts for k in (-1, 1)] + [middle + half * 0.42, middle + half * 0.72, middle + half * 0.92]
        cuts = sorted(cuts)
        profile = [(middle - half, mast), (middle - half, radius * 0.3), (cuts[0], radius * 0.36)]
        mats = [CAP, CAP]
        for a in cuts:
            if a > cuts[0]:
                lit = any(abs((a + profile[-1][0]) / 2 - b) < thin * 0.6 for b in belts)
                mats.append(BELT if lit else paper)
            profile.append((a, bulge(a)))
        profile[2] = (cuts[0], bulge(cuts[0]))
        del profile[3]
        profile += [(middle + half, radius * 0.3), (middle + half, mast)]
        mats += [CAP, CAP]
        s.lathe(profile, sides, mats)
        for b in belts:
            s.lamps.append((place(b), bulge(b), BELT[2]))
        for lo, hi in ((-1.0, -0.5), (-0.5, 0.5), (0.5, 1.0)):
            widest = max(bulge(middle + half * t) for t in np.linspace(lo, hi, 9))
            s.squares(middle + half * lo, middle + half * hi, widest * 0.9)
    # the necklace round the middle bulb: twelve archive cells, small lanterns, on a hoop held by four spokes
    ring_at, ring_r, cells = 0.08, 0.54, 12
    s.ring(ring_at, ring_r, 0.012, cells, lambda i: HOOP)
    for n in range(4):
        s.spoke(ring_at, np.radians(45.0 + 90.0 * n), 0.25, ring_r - 0.006, 0.007, 3, POLE)
    for n in range(cells):
        angle = 2 * np.pi * n / cells
        s.lathe([(ring_at - 0.07, 0.0), (ring_at - 0.058, 0.03), (ring_at - 0.008, 0.05), (ring_at + 0.008, 0.05), (ring_at + 0.058, 0.03),
                 (ring_at + 0.07, 0.0)], 8 if fine else 5, [CAP, CELL, CELL_LAMP, CELL, CAP], about=(ring_r, angle), turn=angle)
        s.lamps.append((place(ring_at, ring_r, angle), 0.05, CELL_LAMP[2]))
        s.hbox(ring_at, ring_r, angle, 0.046, 0.066, 0.046)
    # the lamp on its pole at the top
    s.lathe([(0.9, 0.0), (0.91, 0.03), (0.935, 0.04), (0.96, 0.02), (0.96, 0.0)], 8 if fine else 6, [CAP, BELT, BELT, CAP])
    s.lamps.append((place(0.935), 0.06, BELT[2]))
    s.hbox(0.93, 0.0, np.pi / 2, 0.034, 0.03, 0.034)
    # the foot: a cap, and four creased vanes of paper
    s.lathe([(-0.96, 0.0), (-0.96, 0.07), (-0.9, 0.07), (-0.88, mast)], 8, [CAP, CAP, CAP])
    s.hbox(-0.925, 0.0, np.pi / 2, 0.06, 0.035, 0.06)
    for n in range(4):
        angle = np.radians(45.0 + 90.0 * n)
        side = np.array([-np.sin(angle), np.cos(angle), 0.0])
        root_lo, root_hi = place(-0.92, 0.03, angle), place(-0.7, 0.03, angle)
        tip_lo, tip_hi, crease = place(-0.93, 0.32, angle), place(-0.8, 0.29, angle), place(-0.85, 0.18, angle) + side * 0.03
        for a, b, c, mat in ((root_lo, tip_lo, crease, VANE), (tip_lo, tip_hi, crease, VANE_SHADE), (tip_hi, root_hi, crease, VANE),
                             (root_hi, root_lo, crease, VANE_SHADE)):
            normal = np.cross(b - a, c - a)
            # (its two sides are a little apart, so that neither shows through the other)
            back = -0.002 * normal / np.sqrt((normal * normal).sum())
            s.tri(a, b, c, normal, mat)
            s.tri(a + back, b + back, c + back, -normal, VANE_SHADE if mat is VANE else VANE)
        s.hbox(-0.815, 0.175, angle, 0.032, 0.115, 0.145)
    # the tug dock, on a boom to the station's right between the first bulb and the second
    s.cradle(-0.185, 0.33, mast)


# -------------------------------------------------------------------------------------------------
# The Sesh's riding station
# -------------------------------------------------------------------------------------------------
def shepherd(s):
    fine = s.fine
    mast = 0.012
    s.lathe([(-0.44, 0.0), (-0.44, mast), (0.88, mast), (0.88, 0.0)], 6, [RIB, RIB, RIB])
    s.hbox(0.22, 0.0, np.pi / 2, mast, 0.66, mast)
    # three hoops on the mast, each smaller towards the comet, three spokes to each
    hoops = ((0.14, 0.86, 0.016, 12), (-0.16, 0.56, 0.013, 8), (-0.4, 0.3, 0.011, 6))
    for k, (along, radius, tube, chords) in enumerate(hoops):
        s.ring(along, radius, tube, chords, lambda i: RIB, turn=np.pi / chords if k else 0.0)
        for n in range(3):
            s.spoke(along, np.radians(90.0 + 60.0 * k + 120.0 * n), mast, radius - tube * 0.5, 0.006, 3, LINE)
    # seven tents round the outer hoop, lit from inside, a bead of light on each one's peak, and lamps
    # round the hoop between them
    along, radius = hoops[0][0], hoops[0][1]
    tents = 7
    for n in range(tents):
        angle = 2 * np.pi * (n + 0.25) / tents
        out = place(0.0, 1.0, angle)
        side = np.array([-np.sin(angle), np.cos(angle), 0.0])
        wide, tall = (0.062, 0.2) if n % 3 == 0 else (0.054, 0.15)
        foot = place(along + 0.016, radius, angle)
        peak = foot + np.array([0.0, 0.0, tall])
        corners = [foot + wide * (a * side + b * out) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        for j in range(4):
            p, q = corners[j], corners[(j + 1) % 4]
            s.tri(p, q, peak, (p + q) / 2 - foot + np.array([0.0, 0.0, wide * 0.4]), TENTS[(n + j) % 3])
        s.quad(corners[0], corners[1], corners[2], corners[3], (0, 0, -1), TENT_FLOOR)
        s.lamp(peak + np.array([0.0, 0.0, 0.006]), side * 0.008, out * 0.008, (0, 0, 1), BEAD, glow=0.03)
        s.hbox(along + 0.016 + tall * 0.34, radius, angle, wide * 0.85, tall * 0.34, wide * 0.85)
        mid = 2 * np.pi * (n + 0.75) / tents
        s.lamp(place(along, radius + 0.018, mid), np.array([-np.sin(mid), np.cos(mid), 0.0]) * 0.012, np.array([0, 0, 0.012]),
               place(0.0, 1.0, mid), RING_LAMP)
    # two battened sails in a V above the hoops
    for angle in (np.radians(58.0), np.radians(122.0)):
        side = np.array([-np.sin(angle), np.cos(angle), 0.0])
        c = [place(0.36, 0.03, angle), place(0.78, 0.03, angle), place(0.84, 0.46, angle), place(0.5, 0.42, angle)]
        # (its two sides are a little apart, so that neither shows through the other)
        s.quad(c[0], c[1], c[2], c[3], side, SAIL)
        s.quad(*(q - 0.003 * side for q in c), -side, SAIL_SHADE)
        for t in (0.0, 0.34, 0.67, 1.0):
            A.bar(s, c[0] + (c[1] - c[0]) * t - 0.0015 * side, c[3] + (c[2] - c[3]) * t - 0.0015 * side, 0.006, 3, BATTEN)
        s.hbox(0.6, 0.245, angle, 0.007, 0.24, 0.215)
    # the lamp at the masthead
    s.lathe([(0.88, 0.0), (0.89, 0.026), (0.915, 0.034), (0.94, 0.016), (0.94, 0.0)], 8 if fine else 6, [RIB, RING_LAMP, RING_LAMP, RIB])
    s.lamps.append((place(0.915), 0.05, RING_LAMP[2]))
    s.hbox(0.91, 0.0, np.pi / 2, 0.03, 0.03, 0.03)
    # the wake line's coil at the mast's foot
    s.lathe([(-0.52, 0.0), (-0.52, 0.05), (-0.5, 0.06), (-0.46, 0.06), (-0.44, 0.05), (-0.44, 0.0)], 12 if fine else 8,
            [COIL, COIL, lambda j: COIL if j % 2 else HOOK, COIL, COIL])
    s.hbox(-0.48, 0.0, np.pi / 2, 0.052, 0.04, 0.052)
    # four tethers from the last hoop down to the comet, each to a grapnel set in a block of its ice
    along, radius = hoops[2][0], hoops[2][1]
    for n in range(4):
        angle = np.radians(45.0 + 90.0 * n)
        s.lathe([(-0.8, 0.007), (along, 0.007)], 3, [LINE], about=(radius, angle))
        s.hbox((along - 0.8) / 2, radius, angle, 0.007, (along + 0.8) / 2, 0.007)
        middle = place(-0.83, radius, angle)
        out, side = place(0.0, 1.0, angle), np.array([-np.sin(angle), np.cos(angle), 0.0])
        lump = (0.062, 0.05, 0.07, 0.056)[n]
        top, bottom = middle + np.array([0.0, 0.0, 0.045]), middle - np.array([0.0, 0.0, lump * 0.8])
        girdle = [middle + lump * (np.cos(t) * out + np.sin(t) * side) * w + np.array([0.0, 0.0, dip])
                  for t, w, dip in ((0.3, 1.0, 0.01), (1.5, 0.8, -0.012), (2.7, 1.05, 0.004), (3.9, 0.85, -0.008), (5.2, 0.95, 0.012))]
        for j in range(5):
            p, q = girdle[j], girdle[(j + 1) % 5]
            s.tri(p, q, top, (p + q + top) / 3 - middle, ICE if j % 2 else ICE_SHADE)
            s.tri(p, q, bottom, (p + q + bottom) / 3 - middle, ICE_SHADE if j % 2 else ICE)
        for j in range(3):
            t = angle + 2 * np.pi * j / 3
            A.bar(s, middle + np.array([0.0, 0.0, 0.06]), middle + 0.034 * np.array([np.cos(t), np.sin(t), 0.0]) + np.array([0.0, 0.0, 0.02]),
                  0.005, 3, HOOK)
        s.hbox(-0.835, radius, angle, lump * 0.74, 0.045, lump * 0.74)
    # the tug dock, on a boom to the station's right between the first hoop and the second
    s.cradle(-0.01, 0.13, mast)


MAKERS = {"lectern": lectern, "anvil": anvil, "shepherd": shepherd}


def build(name, detail=1):
    """A station. `detail` 1 is the model; 3 is the picture's (round things of more sides)."""
    made = Station(name, detail)
    MAKERS[name](made)
    return made


def reach(made):
    """How far the farthest point is from the origin."""
    p = np.array(made.tris).reshape(-1, 3)
    return float(np.sqrt((p * p).sum(-1)).max())


def size(made):
    """How large it is in the fight's units: across (x), high (y) and along its spine (z)."""
    p = np.array(made.tris).reshape(-1, 3)
    return [int(round(float(v) * made.unit)) for v in p.max(axis=0) - p.min(axis=0)]


def hull(made):
    """Its hit boxes as a body of the fight's space, as the ark's are given (content/cockpit.json's `hull`): boxes
    in the body's frame (x to its right, y along its spine, z up), `from` a box's low corner and `size`, and
    `turn` where it is turned about its own middle (only rolls, about the spine's way, are used); but in whole
    numbers of HULL_UNIT units of the fight."""
    h = HULL_UNIT
    out = []
    for middle, half, roll in made.boxes:
        half = [max(1, int(round(v / h))) for v in half]
        box = {"from": [int(round(m / h)) - v for m, v in zip(middle, half)], "size": [2 * v for v in half]}
        units = int(round(roll / 360.0 * 65536)) % 65536
        if units:
            box["turn"] = [0, 0, units - 65536 if units >= 32768 else units]
        out.append(box)
    for low, wide in made.slabs:
        assert all(v % h == 0 for v in tuple(low) + tuple(wide))
        out.append({"from": [v // h for v in low], "size": [v // h for v in wide]})
    return out


def dock(made):
    """Where the tug docks, in the body's frame and the fight's units, as ark.py's dock() gives the ark's: the mark
    its middle comes to in the bay, how it lies there (a quarter turn to the left of the station's own attitude:
    its nose inward, towards the spine, its up the station's), and the terms of having docked."""
    (x0, x1), (y0, y1), (z0, z1) = made.bay
    tug = A.TUG
    at = [(x0 + x1 + tug["ahead"] - tug["behind"]) // 2, (y0 + y1) // 2, (z0 + z1 + tug["down"] - tug["up"]) // 2]
    return {"at": at, "turn": [-16384, 0, 0], "tolerance": 40, "approach": 120, "speed": 2, "lined": 2048, "hold": 15}


def lamps(made):
    """Its lamps' middles in the body's frame and the fight's units, each with its size: [x, y, z, size]."""
    k = made.unit
    return [[int(round(-p[0] * k)), int(round(p[2] * k)), int(round(p[1] * k)), max(1, int(round(wide * k)))]
            for p, wide, _ in made.lamps]


def inside(boxes, points):
    """Which of `points` (the body's frame, hit box units) lie in one of `boxes` (as hull() gives them)."""
    points = np.asarray(points, dtype=np.float64)
    hit = np.zeros(len(points), dtype=bool)
    for box in boxes:
        half = np.array(box["size"], dtype=np.float64) / 2
        local = points - (np.array(box["from"], dtype=np.float64) + half)
        roll = box.get("turn", (0, 0, 0))[2] / 65536.0 * 2 * np.pi
        # (the box's own right is (cos roll, -sin roll) and its own up (sin roll, cos roll) in (x, z))
        right = local[:, 0] * np.cos(roll) - local[:, 2] * np.sin(roll)
        up = local[:, 0] * np.sin(roll) + local[:, 2] * np.cos(roll)
        hit |= (np.abs(right) <= half[0] + 1e-6) & (np.abs(local[:, 1]) <= half[1] + 1e-6) & (np.abs(up) <= half[2] + 1e-6)
    return hit


def coverage(made, boxes):
    """The share of points spread over its triangles that lie in a box (or within three hit box units of one,
    which is under a thousandth of its length)."""
    tris = np.array(made.tris)
    rnd = np.random.RandomState(7)
    area = np.sqrt((np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]) ** 2).sum(-1)) / 2
    pick = rnd.choice(len(tris), 20000, p=area / area.sum())
    u, v = rnd.rand(20000), rnd.rand(20000)
    over = u + v > 1
    u[over], v[over] = 1 - u[over], 1 - v[over]
    p = tris[pick, 0] + u[:, None] * (tris[pick, 1] - tris[pick, 0]) + v[:, None] * (tris[pick, 2] - tris[pick, 0])
    k = made.unit / HULL_UNIT
    points = np.stack([-p[:, 0], p[:, 2], p[:, 1]], axis=1) * k
    grown = [dict(b, **{"from": [v - 3 for v in b["from"]], "size": [v + 6 for v in b["size"]]}) for b in boxes]
    return float(inside(grown, points).mean())


def way_in_is_clear(made, boxes):
    """True if no box holds a point of the tug bay or of the way into it: the bay's own space carried 24,000
    units outward, grown by 200 units to each side, above and below past the mouth."""
    (x0, x1), (y0, y1), (z0, z1) = made.bay
    h = HULL_UNIT
    xs = np.arange(x0 + 8, x1 + 24000, 96.0)
    points = []
    for x in xs:
        grow = 200 if x > x1 + 200 else -8
        for y in np.linspace(y0 - grow, y1 + grow, 7):
            for z in np.linspace(z0 - grow, z1 + grow, 7):
                points.append((x / h, y / h, z / h))
    hit = inside(boxes, points)
    # (the two arms stand at the mouth's sides, under it: they are the dock's own)
    arms = inside(boxes[len(made.boxes) - 2:len(made.boxes)], points)
    return not (hit & ~arms).any()


def record(lights):
    """content/stations.json: each station as a place's second body is given (tools/bodies_pair.md), by the name
    of its system in lower case, with the keys this record adds (tools/stations.md). `lights` is the way to each
    place's sun (tools/bodies.py's LIGHTS)."""
    out = {}
    for name in NAMES:
        made = build(name)
        light = np.asarray(lights[name], dtype=np.float64)
        light = [int(np.floor(v * 1000 + 0.5)) for v in light / np.sqrt((light * light).sum())]
        dock_of = dict(dock(made), docked=PLACING[name]["docked"])
        out[name] = {"model": BODIES[name]["model"], "body_radius": BODIES[name]["body_radius"], "size": size(made),
                     "place": PLACING[name]["place"], "axis": PLACING[name]["axis"], "light": light, "turn_seconds": 0,
                     "turned": PLACING[name]["turned"], "body_mass": BODIES[name]["body_mass"], "hull_unit": HULL_UNIT,
                     "hull": hull(made), "bay": [list(axis) for axis in made.bay], "dock": dock_of, "lamps": lamps(made)}
    return out


def record_text(lights):
    import json
    rows = []
    for name, body in record(lights).items():
        parts = []
        for key, value in body.items():
            if key in ("hull", "lamps"):
                parts.append("  \"%s\": [\n%s\n  ]" % (key, ",\n".join("   " + json.dumps(row) for row in value)))
            else:
                parts.append("  \"%s\": %s" % (key, json.dumps(value)))
        rows.append(" \"%s\": {\n%s\n }" % (name, ",\n".join(parts)))
    return "{\n" + ",\n".join(rows) + "\n}\n"


def main():
    for name in NAMES:
        made = build(name)
        boxes = hull(made)
        most = max(max(abs(v) for v in b["from"]) for b in boxes), max(max(b["size"]) for b in boxes)
        print("%-9s unit %6d  size %s  reach %.3f  %4d triangles  %2d boxes (numbers to %d, sizes to %d)  %2d lamps  "
              "covered %.3f  way in %s  dock %s" % (
                  name, made.unit, size(made), reach(made), len(made.tris), len(boxes), most[0], most[1], len(made.lamps),
                  coverage(made, boxes), "clear" if way_in_is_clear(made, boxes) else "BLOCKED", dock(made)["at"]))


if __name__ == "__main__":
    main()
