"""The shapes of the three stations, one a people: triangles, what each is made of, hit boxes, the tug's dock.

    import stations
    made = stations.build("anvil")             # the model's shape
    made = stations.build("anvil", detail=3)   # the picture's shape (round things rounder)
    made.tris, made.mats, made.lamps           # as ark.py's Parts has them
    stations.hull(made), stations.dock(made)   # its hit boxes and where the tug docks
    python3 tools/stations.py                  # prints each station's size, triangles, boxes and coverage

    lectern   the Vellid's great lantern: three paper bulbs one on another on a mast, the first with one lit
              belt, the second with two, the third with three (clause one, two, three), a necklace of twelve
              archive cells on a hoop round the middle one, four creased vanes at the foot, a lamp on a pole
    anvil     the Orrow's forge: an orbital factory on one long iron foundation in the shape of a smith's anvil,
              its deck crowded with works, round-cornered radiators in its sides and among the works, and bays
              let into both sides (tools/anvil_station.py has the shape)
    shepherd  the Sesh's turning station: a stalk of metal with three hubs, and on four enclosed passageways from
              each a great dome of glass with dry land in it: four domes that face up, four outward and four down,
              each joined at its underside; an aerial at the head, the tug's bay in the foot, open downward

Each is a thing of space, nothing that stands on ground, and nothing of any of them is laid out as a face. One builder serves the model of the set `bodies`
(tools/bodies3d.py), the ship viewer's mesh (tools/fight_tables.py) and Anvil's page (tools/systems.py), so the
three show the same station. tools/stations.md says what is of this script's own choosing.

Axes are the ships' (tools/models.md): +y up, +z along the spine, so +x is the station's left. The origin is on
the spine. One unit is `body_radius` units of the fight (BODIES), as a body's model has it: nothing lies further
than 1 from the origin. A place is given as (along the spine, out from it, the angle round it from +x towards
+y). A triangle's corners wind so that its face looks outward. Needs numpy only; the same on every run.

Every solid part is made by a call that adds its hit box with it, so the boxes follow the shape: a box is
square to the station or rolled about the spine's way, as the ark's are; the Sesh's station's are turned any way.
"""
import sys

sys.dont_write_bytecode = True

import numpy as np

import anvil_station
import ark as A
import ark_mk2 as M

# The stations as bodies of the fight's space: `model` is its mesh's name in the set `bodies`, `body_radius` the
# model's unit in the fight's units (so its size; the ark's is 17,000 and she is 31,050 long), `body_mass` its
# pull on a ship: the ark's 5,650,000 times the square of how much farther its middle is from where the tug
# arrives than hers (38,021), which gives the tug at its arrival the pull she gives, 0.0020 fine units a frame
# a frame (tools/stations.md). (Anvil's is nearer, so that its dock is under twice as far as the ark's.)
BODIES = {
    "lectern": {"model": "lectern_station", "body_radius": 33500, "body_mass": 39080000},
    "anvil": {"model": "anvil_station", "body_radius": 59000, "body_mass": 26500000},
    "shepherd": {"model": "shepherd_station", "body_radius": 30000, "body_mass": 27580000},
}
# Where each station lies and how it is turned, as a place's second body has them (tools/bodies_pair.md): `place`
# is [right, above, towards] from the world's middle in the units of the discs' distances (the game halves it),
# `axis` the way the model's +y (the station's up) points as a level ship that faces the world sees it, `turned`
# how far it is turned about that axis (65536 to a turn: its spine, which faces the ship at 0, goes to the ship's
# right), `docked` what the console says on docking. Chosen with pictures of the arrival (tools/stations.md).
PLACING = {
    "lectern": {"place": [-148657, 15566, -82887], "axis": [-480, -572, 665], "turned": 16657,
                "docked": "Docked at the great lantern."},
    "anvil": {"place": [127085, 19833, -52828], "axis": [-201, 932, 301], "turned": 20000,
              "docked": "Docked at the forge."},
    "shepherd": {"place": [53726, -20097, -107904], "axis": [338, 513, -789], "turned": 3987,
                 "turn_seconds": 1500, "docked": "Docked at Shepherd station."},
}
NAMES = tuple(BODIES)
# A hit box's numbers are whole numbers of this many units of the fight: the game's boxes hold numbers to 32,767
# and a station was up to 240,000 units long (112,690 now).
HULL_UNIT = 16
# The tug bay of a station's cradle, in the fight's units: how deep it goes in from the cradle's outer face, how
# wide it is along the spine, how high, and how thick the cradle is under it, over it, behind it and at each end.
# The tug is 1,040 long, 430 wide and 373 high and lies in it nose inward.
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
DOCKS = {"lectern": (("lit", "dust", 0.46), ("lit", "dust", 0.1)),
         "shepherd": (("lit", "grey", 0.6), ("lit", "grey", 0.1))}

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

METAL_PALE = ("lit", "grey", 0.8)
METAL = ("lit", "grey", 0.68)
METAL_DARK = ("lit", "grey", 0.5)
GLASS_LINE = ("lit", "ice", 0.86)
GLASS_THIN = ("lit", "ice", 0.72)
GLASS_FINE = ("lit", "ice", 0.66)
# The panes between the lines: one colour, which the game lays thinly over what is behind them (`glass` in
# content/model_looks.json), or leaves out where the player has glass turned off.
GLASS_PANE = ("fire", "ice", 0.5)
SAND = ("lit", "paint", 0.72)
SAND_PALE = ("lit", "paint", 0.86)
SAND_RED = ("lit", "paint", 0.6)
ROCK = ("lit", "paint", 0.46)
ROCK_DARK = ("lit", "paint", 0.32)
HOUSE = ("lit", "grey", 0.74)
HOUSE_ROOF = ("lit", "grey", 0.9)
ROAD = ("lit", "paint", 0.95)
HOME_LAMP = ("lamp", "glow", 0.84)
WINDOW = ("fire", "glow", 0.72)
WINDOW_DARK = ("lit", "grey", 0.3)


def place(along, out=0.0, angle=0.0):
    """A place (along the spine, out from it, the angle round it) in the model's axes."""
    return np.array([out * np.cos(angle), out * np.sin(angle), along])


class Station(A.Parts):
    """A station's triangles (ark.py's Parts), its hit boxes, where its smoke leaves it, and its dock."""

    def __init__(self, name, detail):
        super().__init__()
        self.name = name
        self.detail = detail
        self.fine = detail > 1
        self.unit = BODIES[name]["body_radius"]
        self.boxes = []          # (middle, half sizes, roll in degrees), in the body's frame and the fight's units
        self.slabs = []          # boxes square to the station given as whole units: (low corner, size)
        self.free = []           # boxes turned freely: (middle, half sides, its right, ahead and up as columns)
        self.vents = []          # (place, way): where smoke leaves it, in the model's axes
        self.bay = None          # the tug bay: ((x0, x1), (y0, y1), (z0, z1)) in the body's frame, the fight's units
        self.nose = (-1, 0, 0)   # the way the tug's nose points as it lies in the bay, in the body's frame
        self.berth = None        # where the tug docks, if not in the middle of the bay: the mark and how it lies
        self.arms = 0            # the arms at the bay's mouth, the last of its boxes
        self.dock = DOCKS.get(name)  # what its cradle is made of, and the dark of the bay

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

    def in_body(self, v):
        """A way or place of the model's axes in the body's frame (x to its right, y along the model's +z, z up)."""
        v = np.asarray(v, dtype=np.float64)
        return np.array([-v[0], v[2], v[1]])

    def box_of(self, middle, ahead, up, half):
        """A hit box about `middle` turned freely: half as far to its right, ahead and up as `half` says. `middle`,
        `ahead` and `up` are in the model's axes and its units."""
        ahead, up = self.in_body(ahead), self.in_body(up)
        frame = np.stack([np.cross(ahead, up), ahead, up], axis=1)
        self.free.append((self.in_body(middle) * self.unit, np.array(half) * self.unit, frame))

    def turned_box(self, middle, up, turn, half):
        """A hit box about `middle` whose own up is `up`, turned about it by `turn`."""
        side, other = up_and_round(up)
        self.box_of(middle, np.cos(turn) * side + np.sin(turn) * other, up, half)

    def beam_box(self, start, end, half):
        """A hit box along the line from `start` to `end`, `half` thick each way."""
        start, end = np.asarray(start, dtype=np.float64), np.asarray(end, dtype=np.float64)
        way = end - start
        long = np.sqrt((way * way).sum())
        self.box_of((start + end) / 2, way / long, up_and_round(way / long)[1], (half, long / 2, half))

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

    def alongside(self, across, along, up):
        """A bay in the station's own side as the tug's, in the model's units: from its back wall to its mouth, from end
        to end and from its floor to its roof. The tug lies along the back wall, low over the floor, as it lies at the
        ark: its nose along the spine, its left side the ark's DOCK_GAP off the wall, and as far off the floor. Gives
        the place on the wall, along and up, that the middle of its crew door comes to."""
        k, tug, door = self.unit, A.TUG, M.CREW_DOOR
        h = HULL_UNIT
        # (in whole hit box units, none of it in a wall for the rounding)
        self.bay = tuple((h * int(np.ceil(low * k / h - 0.01)), h * int(np.floor(high * k / h - 0.5))) for low, high in (across, along, up))
        (x, _), (y0, y1), (z, _) = self.bay
        mark = [x + M.DOCK_GAP + tug["side"], (y0 + y1) // 2 - door["ahead"], z + M.DOCK_GAP + tug["down"]]
        self.berth = mark, [0, 0, 0]
        return (mark[1] + door["ahead"]) / k, (mark[2] + door["up"]) / k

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
        self.arms = 2
        for y in (y0 + ARM["half"], y1 - ARM["half"]):
            p, q = (x1 - 160, z0 + 240), (x1 + ARM["out"], z0 - ARM["down"])
            A.bar(self, self.body(p[0], y, p[1]), self.body(q[0], y, q[1]), ARM["half"] / k, 3, self.dock[0], ends=True)
            long = float(np.hypot(q[0] - p[0], q[1] - p[1]))
            # (a rolled box's own right is (cos roll, -sin roll) in (x, z): it is laid along the arm)
            self.boxes.append((((p[0] + q[0]) / 2, y, (p[1] + q[1]) / 2), (long / 2, ARM["half"], ARM["half"]),
                               float(np.degrees(np.arctan2(p[1] - q[1], q[0] - p[0])))))
            for x, z in ((q[0] + 8, q[1]), (x1 + 8, z0 + 240)):
                self.lamp(self.body(x, y, z), along_y * 200 / k, up * 200 / k, outward, DOCK_LAMP)

    def foot(self, high, low):
        """The tug dock at the stalk's foot, on the line the station turns about, so that a turning station carries
        its mark nowhere: a square block from `high` to `low` with the tug bay in its lower face, open
        downward (the tug lies in it nose up, its own up towards the body's -y); lamps at the mouth's corners, two
        on the back wall, a beacon on the side the tug's up is on. On whole hit box units, as the cradle is."""
        h, k = HULL_UNIT, self.unit
        z0, z1 = h * int(round(low * k / h)), h * int(round(high * k / h))
        wide, deep = 1408, 1360
        bx, by = (-BAY["wide"] // 2, BAY["wide"] // 2), (-BAY["high"] // 2, BAY["high"] // 2)
        # (whole units of sixteen: 912 is 57 of them, so the bay lies eight units off the middle)
        bx = (h * (bx[0] // h), h * (bx[0] // h) + BAY["wide"])
        bz = (z0, z0 + BAY["deep"])
        self.bay, self.nose = (bx, by, bz), (0, 0, 1)

        def face(lo, hi, way, mat):
            flat = [n for n in range(3) if lo[n] == hi[n]][0]
            a, b = [n for n in range(3) if n != flat]
            c = []
            for pa, pb in ((lo[a], lo[b]), (hi[a], lo[b]), (hi[a], hi[b]), (lo[a], hi[b])):
                q = [0, 0, 0]
                q[flat], q[a], q[b] = lo[flat], pa, pb
                c.append(self.body(*q))
            self.quad(c[0], c[1], c[2], c[3], np.array([-way[0], way[2], way[1]], dtype=np.float64), mat)

        out, dark = self.dock
        for n, half in ((0, wide), (1, deep)):
            for way in (-1, 1):
                lo, hi, to = [-wide, -deep, z0], [wide, deep, z1], [0, 0, 0]
                lo[n] = hi[n] = way * half
                to[n] = way
                face(lo, hi, to, out)
                lo, hi = [bx[0], by[0], bz[0]], [bx[1], by[1], bz[1]]
                lo[n] = hi[n] = (bx, by)[n][0 if way < 0 else 1]
                face(lo, hi, [-v for v in to], dark)
        face((-wide, -deep, z1), (wide, deep, z1), (0, 0, 1), out)
        face((bx[0], by[0], bz[1]), (bx[1], by[1], bz[1]), (0, 0, -1), dark)
        for lo, hi in (((-wide, -deep), (bx[0], deep)), ((bx[1], -deep), (wide, deep)), ((bx[0], -deep), (bx[1], by[0])),
                       ((bx[0], by[1]), (bx[1], deep))):
            face((*lo, z0), (*hi, z0), (0, 0, -1), out)
            self.slabs.append(((*lo, z0), (hi[0] - lo[0], hi[1] - lo[1], bz[1] - z0)))
        self.slabs.append(((-wide, -deep, bz[1]), (2 * wide, 2 * deep, z1 - bz[1])))
        right, ahead, below = self.body(1, 0, 0) * k, self.body(0, 1, 0) * k, np.array([0.0, -1.0, 0.0])
        for x in bx:
            for y in by:
                self.lamp(self.body(x, y, z0 - 8), right * 110 / k, ahead * 110 / k, below, DOCK_LAMP)
            inward = 140 if x == bx[0] else -140
            self.lamp(self.body(x + inward, 0, bz[1] - 8), right * 80 / k, ahead * 80 / k, below, DOCK_LAMP)
        self.lamp(self.body(0, by[0] - 320, z0 - 8), right * 480 / k, ahead * 120 / k, below, DOCK_LAMP)
        # a lamp on each side of the block, to be seen from beside it
        for n, half in ((0, wide), (1, deep)):
            for way in (-1, 1):
                at, to = [0, 0, z0 + 480], [0, 0, 0]
                at[n], to[n] = way * (half + 8), way
                to = self.body(*to) * k
                self.lamp(self.body(*at), np.cross((0.0, 1.0, 0.0), to) * 480 / k, np.array([0.0, 120 / k, 0.0]), to, DOCK_LAMP)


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
# The Sesh's domes
# -------------------------------------------------------------------------------------------------
# How the domes stand about the stalk. "tiers": three hubs on the stalk with four domes each, the upper four facing
# up, the middle four outward, the lower four down. "even": twelve domes round one hub, each facing straight out from
# the station's middle, their ways spread evenly over a sphere (the corners of a twenty-sided solid).
FORM = "even"
# Everything here is in the model's units; the stalk is the model's +y (the body's up), about which the station turns.
STALK, HUB = 0.066, 0.1
DOME = {"tiers": 0.24, "even": 0.25}
# Each level of detail (the model is 1; the coarser forms are -1, -2, -3; tools/detail_levels.py's BUILT says how small
# on the picture each is shown), so that what is drawn is never much under a pixel wide and does not shimmer:
#   cuts     the lattice's cuts of a quarter of the dome's foot. Each form's lines are lines of the finer one too, so
#            that going farther off only leaves out the finest
#   lines    half the width of a rib, of a line between ribs and of the finest, as shares of the dome's radius
#   rim      the sides of the dome's rim (a multiple of the lattice's corners)
#   stalk    the sides of the stalk
#   land     how many rings of ground there are from the middle of a dome to its rim
DETAIL = {
    -3: {"cuts": 4, "lines": (0.018,), "rim": 16, "stalk": 8, "land": 3},
    -2: {"cuts": 4, "lines": (0.011,), "rim": 16, "stalk": 8, "land": 7},
    -1: {"cuts": 8, "lines": (0.0058, 0.0036), "rim": 16, "stalk": 12, "land": 13},
    1: {"cuts": 16, "lines": (0.0036, 0.002, 0.0013), "rim": 32, "stalk": 24, "land": 22},
}
DETAIL[3] = DETAIL[1]
GLASS_LINES = (GLASS_LINE, GLASS_THIN, GLASS_FINE)


def up_and_round(up):
    """Two directions square to `up` and to each other, the first as level as can be."""
    up = np.asarray(up, dtype=np.float64)
    side = np.cross((0.0, 1.0, 0.0), up)
    if np.sqrt((side * side).sum()) < 1e-6:
        side = np.array([1.0, 0.0, 0.0])
    side = side / np.sqrt((side * side).sum())
    return side, np.cross(up, side)


def turned_shape(s, base, up, around, profile, sides, mats, turn=0.0):
    """A shape turned about the line from `base` along `up`: `profile` is (height, radius) points, each stretch
    between two of them of the material `mats` has for it (or gives for a side's number). `around` is where its
    first corner is turned to."""
    base, up = np.asarray(base, dtype=np.float64), np.asarray(up, dtype=np.float64)
    other = np.cross(up, around)

    def at(h, r, t):
        return base + h * up + r * (np.cos(t) * around + np.sin(t) * other)

    for i, mat in enumerate(mats):
        (h0, r0), (h1, r1) = profile[i], profile[i + 1]
        for j in range(sides):
            t0, t1 = turn + 2 * np.pi * j / sides, turn + 2 * np.pi * (j + 1) / sides
            mid = (t0 + t1) / 2
            # (The profile runs so that outside is to the right of its way.)
            out = (h1 - h0) * (np.cos(mid) * around + np.sin(mid) * other) + (r0 - r1) * up
            s.quad(at(h0, r0, t0), at(h1, r1, t0), at(h1, r1, t1), at(h0, r0, t1), out, mat(j) if callable(mat) else mat)


def lattice(cuts):
    """The lines of half a ball, cut from an eight-sided solid: (one end, the other end, its rank) for each, of radius 1,
    its foot level at height 0 (the lines of the foot itself are left out: the rim is there). The rank is 0 for a rib (a
    line of the lattice of four cuts), 1 for a line of the lattice of eight, 2 for the rest."""
    points = {}
    for corner in range(4):
        x, y = np.array([np.cos(corner * np.pi / 2), np.sin(corner * np.pi / 2), 0]), \
            np.array([np.cos((corner + 1) * np.pi / 2), np.sin((corner + 1) * np.pi / 2), 0])
        for i in range(cuts + 1):
            for j in range(cuts + 1 - i):
                k = cuts - i - j
                # (Sines of the shares, so that the triangles are nearly of one size.)
                p = sum(np.sin(np.pi / 2 * n / cuts) * v for n, v in ((i, x), (j, y), (k, np.array([0.0, 0.0, 1.0]))))
                points[corner, i, j] = p / np.sqrt((p * p).sum())
    lines = {}
    for (corner, i, j), p in points.items():
        for di, dj, along in ((1, 0, j), (0, 1, i), (1, -1, cuts - i - j)):
            q = points.get((corner, i + di, j + dj))
            if q is not None and (p[2] > 1e-6 or q[2] > 1e-6):
                a, b = sorted((tuple(np.round(p, 9) + 0.0), tuple(np.round(q, 9) + 0.0)))
                # (how far along the solid's face the line runs, in lines of the finest lattice, says its rank)
                rank = 0 if along * 4 % cuts == 0 else 1 if along * 8 % cuts == 0 else 2
                lines[a, b] = (np.array(a), np.array(b), rank)
    return [lines[key] for key in sorted(lines)]


def panes(cuts):
    """The triangles between the lines of `lattice(cuts)`: 4 * cuts * cuts of them, each three places of radius 1."""
    out = []
    for corner in range(4):
        axes = [np.array([np.cos((corner + n) * np.pi / 2), np.sin((corner + n) * np.pi / 2), 0.0]) for n in (0, 1)]
        axes.append(np.array([0.0, 0.0, 1.0]))

        def place_of(i, j):
            p = sum(np.sin(np.pi / 2 * n / cuts) * v for n, v in zip((i, j, cuts - i - j), axes))
            return p / np.sqrt((p * p).sum())

        for i in range(cuts):
            for j in range(cuts - i):
                out.append((place_of(i, j), place_of(i + 1, j), place_of(i, j + 1)))
                if i + j < cuts - 1:
                    out.append((place_of(i + 1, j), place_of(i + 1, j + 1), place_of(i, j + 1)))
    return out


class Land:
    """The dry country in a dome, of a dome of radius 1: a range of mountains with its spurs and a lesser one across from
    it, foothills, plains, a dry river with two branches, and five small towns joined by roads. All of it is low and there
    is much of it, so that a dome looks as large as it is. `number` picks one of three countries."""

    def __init__(self, number, rings):
        self.number = number
        rnd = np.random.RandomState(4100 + 17 * number)
        self.tables = [rnd.rand(64, 64) for _ in range(5)]
        self.turn = 2.3 * number + 0.4
        self.ranges = [(-0.42, 0.0, 1.45, 0.75, 0.05, 1.0), (-0.6, 0.12, 1.7, 0.5, 0.04, 0.8), (-0.76, -0.1, 1.5, 0.4, 0.035, 0.6),
                       (-0.28, -0.6, 0.9, 0.24, 0.035, 0.6), (-0.3, 0.72, 0.3, 0.26, 0.035, 0.6)]
        for n in range(8):
            a, far = 0.8 * n + rnd.rand() * 0.5 - 2.6, 0.3 + 0.55 * rnd.rand()
            self.ranges.append((far * np.cos(a) + 0.12, far * np.sin(a), 3.1 * rnd.rand(), 0.09 + 0.12 * rnd.rand(), 0.022 + 0.014 * rnd.rand(),
                                0.35 + 0.3 * rnd.rand()))
        # the river's way: from the range down across the plain to the rim, winding
        t = np.linspace(0.0, 1.0, 40)
        self.river = self.own(-0.3 + 1.2 * t, 0.12 - 0.42 * t + 0.07 * np.sin(9.0 * t + number) + 0.025 * np.sin(23.0 * t))
        t = np.linspace(0.0, 1.0, 16)
        joins = [self.river[14], self.river[25]]
        self.branches = [np.stack([(1 - t) * j[0] + t * e[0] + 0.03 * np.sin(11 * t) * t * (1 - t) * 4,
                                   (1 - t) * j[1] + t * e[1] + 0.05 * np.sin(8 * t) * t * (1 - t) * 4], axis=1)
                         for j, e in zip(joins, (self.own(0.12, 0.42), self.own(0.08, -0.5)))]
        self.towns = [self.own(0.42, 0.27), self.own(-0.08, -0.38), self.own(0.62, -0.38), self.own(0.02, 0.62), self.own(-0.14, 0.3)]
        points, self.faces = self.rounds(rings)
        # (every corner but the rim's a little off its place, so that no ring shows)
        far = np.sqrt((points * points).sum(-1))
        loose = np.where(far < 0.97, 0.3 / rings, 0.0)[:, None]
        points = points + loose * (np.random.RandomState(9 + number).rand(len(points), 2) * 2 - 1)
        self.points = np.concatenate([points, self.height(points[:, 0], points[:, 1])[:, None]], axis=1)

    def own(self, x, y):
        """Places of the country turned as this one lies in its dome."""
        c, n = np.cos(self.turn), np.sin(self.turn)
        return np.stack([c * np.asarray(x) - n * np.asarray(y), n * np.asarray(x) + c * np.asarray(y)], axis=-1)

    @staticmethod
    def rounds(rings):
        """A disc cut into triangles nearly alike: ring n has 6n corners."""
        points, starts, faces = [(0.0, 0.0)], [0], []
        for n in range(1, rings + 1):
            starts.append(len(points))
            for k in range(6 * n):
                a = 2 * np.pi * k / (6 * n)
                points.append((0.985 * n / rings * np.cos(a), 0.985 * n / rings * np.sin(a)))
        for n in range(1, rings + 1):
            inner, outer = max(1, 6 * (n - 1)), 6 * n
            for side in range(6):
                for k in range(n):
                    o = starts[n] + (side * n + k) % outer
                    p = starts[n] + (side * n + k + 1) % outer
                    i = starts[n - 1] + (side * (n - 1) + k) % inner
                    faces.append((i, o, p))
                    if k < n - 1:
                        faces.append((i, p, starts[n - 1] + (side * (n - 1) + k + 1) % inner))
        return np.array(points), np.array(faces)

    def noise(self, x, y, table):
        """Smooth chance numbers from 0 to 1, one hill to a unit."""
        t = self.tables[table]
        x, y = np.asarray(x) + 32.0, np.asarray(y) + 32.0
        i, j = np.floor(x).astype(int), np.floor(y).astype(int)
        u, v = x - i, y - j
        u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
        g = lambda a, b: t[a % 64, b % 64]
        return (g(i, j) * (1 - u) + g(i + 1, j) * u) * (1 - v) + (g(i, j + 1) * (1 - u) + g(i + 1, j + 1) * u) * v

    def range_at(self, x, y):
        """How much a place is of the mountains, 0 to 1: a dozen narrow winding ranges, thickest together on one side."""
        k = self.number
        most = np.zeros(np.broadcast(x, y).shape)
        for x0, y0, lean, long, wide, tall in self.ranges:
            c, n = np.cos(self.turn), np.sin(self.turn)
            a, b = c * x + n * y - x0, -n * x + c * y - y0        # (as the country lies)
            u, v = np.cos(lean) * a + np.sin(lean) * b, -np.sin(lean) * a + np.cos(lean) * b
            v = v - 0.05 * np.sin(7.0 * u + k + 9 * x0) - 0.015 * np.sin(23.0 * u + 5 * y0)
            most = np.maximum(most, tall * np.exp(-(v / wide) ** 2 - (u / long) ** 4))
        return most

    def height(self, x, y):
        x, y = np.asarray(x, dtype=np.float64), np.asarray(y, dtype=np.float64)
        mountains = self.range_at(x, y)
        ridge = 1 - np.abs(2 * self.noise(10 * x, 10 * y, 0) - 1)
        spur = 1 - np.abs(2 * self.noise(21 * x + 5, 21 * y, 1) - 1)
        hills = self.noise(11 * x, 11 * y, 2)
        rough = self.noise(25 * x, 25 * y, 3)
        h = mountains * (0.045 + 0.06 * ridge + 0.035 * spur) + 0.01 * hills + 0.007 * rough
        far = np.sqrt(x * x + y * y)
        return 0.012 + h * np.clip((0.985 - far) / 0.1, 0.0, 1.0)

    def on(self, x, y):
        """How high the ground, as it is cut into faces, is at a place."""
        a, b, c = (self.points[self.faces[:, n]] for n in range(3))
        d = (b[:, 1] - c[:, 1]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 1] - c[:, 1])
        u = ((b[:, 1] - c[:, 1]) * (x - c[:, 0]) + (c[:, 0] - b[:, 0]) * (y - c[:, 1])) / d
        v = ((c[:, 1] - a[:, 1]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (y - c[:, 1])) / d
        n = int(np.argmax(np.minimum(np.minimum(u, v), 1 - u - v)))
        return float(u[n] * a[n, 2] + v[n] * b[n, 2] + (1 - u[n] - v[n]) * c[n, 2])

    def colour(self, a, b, c):
        """What a face of the ground is made of."""
        m = (a + b + c) / 3
        normal = np.cross(b - a, c - a)
        steep = 1 - abs(normal[2]) / np.sqrt((normal * normal).sum())
        normal = normal * np.sign(normal[2])
        mountains, patch = self.range_at(m[0], m[1]), self.noise(8 * m[0] + 3, 8 * m[1], 4)
        # (the two flanks of a ridge are of two stones, so that it is told from the plain however the light falls)
        flank = normal[0] * np.cos(self.turn + 0.5) + normal[1] * np.sin(self.turn + 0.5) > 0
        if mountains > 0.6 or steep > 0.16:
            return ROCK if flank else ROCK_DARK
        if mountains > 0.25 or steep > 0.075:
            return SAND_RED if flank else ROCK
        return SAND_RED if patch < 0.1 else SAND if patch < 0.55 else SAND_PALE

    def strip(self, way, wide, wide_end, over=0.0035):
        """A flat strip laid on the ground along `way`: quads of four places each."""
        fine = [way[0]]
        for p, q in zip(way, way[1:]):
            n = max(1, int(np.ceil(np.sqrt(((q - p) ** 2).sum()) / 0.02)))
            fine += [p + (q - p) * (k + 1) / n for k in range(n)]
        fine = np.array([p for p in fine if (p * p).sum() < 0.955 ** 2 and self.range_at(p[0], p[1]) < 0.35])
        go = np.gradient(fine, axis=0)
        across = np.stack([-go[:, 1], go[:, 0]], axis=1) / np.sqrt((go * go).sum(-1))[:, None]
        half = np.linspace(wide, wide_end, len(fine))[:, None]
        rows = []
        for p in (fine - across * half, fine + across * half):
            rows.append([np.array([q[0], q[1], self.on(q[0], q[1]) + over]) for q in p])
        return [(rows[0][n], rows[0][n + 1], rows[1][n + 1], rows[1][n]) for n in range(len(fine) - 1)
                if ((fine[n + 1] - fine[n]) ** 2).sum() < 0.03 ** 2]


LANDS = {}


def land(number, rings):
    """A country, made once."""
    if (number, rings) not in LANDS:
        LANDS[number, rings] = Land(number, rings)
    return LANDS[number, rings]


def dome(s, base, up, radius, number):
    """A dome whose foot's middle is `base` and which faces `up`: the ring of its foot with the socket under it, the
    lattice of its glass with the panes between its lines, and the dry country in it."""
    look = DETAIL[s.detail]
    sides = look["rim"]
    base, up = np.asarray(base, dtype=np.float64), np.asarray(up, dtype=np.float64)
    side, other = up_and_round(up)
    k = radius

    def at(p):
        return base + k * (p[0] * side + p[1] * other + p[2] * up)

    def way(p):
        return p[0] * side + p[1] * other + p[2] * up

    # the rim: a low wall with a step in it, over a plate that thins toward its edge, over the socket
    plate = lambda j: METAL if j // max(1, sides // 16) % 2 else METAL_PALE
    if s.detail > -2:
        turned_shape(s, base, up, side, [(-0.4 * k, 0.15 * k), (-0.33 * k, 0.15 * k), (-0.33 * k, 0.19 * k), (-0.22 * k, 0.22 * k),
                                         (-0.13 * k, 0.6 * k), (-0.085 * k, 0.98 * k), (-0.085 * k, 1.03 * k), (-0.045 * k, 1.03 * k),
                                         (-0.045 * k, 1.045 * k), (0.012 * k, 1.045 * k), (0.012 * k, 1.005 * k), (0.03 * k, 1.005 * k),
                                         (0.03 * k, 0.985 * k)],
                     sides, [METAL, METAL_DARK, METAL, METAL, METAL_DARK, METAL_DARK, METAL_DARK, METAL, plate, METAL_PALE, METAL,
                             METAL_PALE])
    else:
        turned_shape(s, base, up, side, [(-0.4 * k, 0.15 * k), (-0.22 * k, 0.22 * k), (-0.085 * k, 1.0 * k), (-0.06 * k, 1.045 * k),
                                         (0.02 * k, 1.045 * k), (0.02 * k, 0.985 * k)],
                     sides, [METAL, METAL_DARK, METAL_DARK, METAL_PALE, METAL_PALE])
    turned_shape(s, base, up, side, [(-0.4 * k, 0.0), (-0.4 * k, 0.15 * k)], sides, [METAL_DARK])
    # the glass
    for a, b, rank in lattice(look["cuts"]):
        out = (a + b) / 2
        wide = np.cross(b - a, out)
        wide = wide * look["lines"][rank] / np.sqrt((wide * wide).sum())
        # (a rib stands a little proud of the finer lines that meet it)
        proud = 1.0 + 0.0012 * (2 - rank)
        s.quad(at((a - wide) * proud), at((b - wide) * proud), at((b + wide) * proud), at((a + wide) * proud), way(out),
               GLASS_LINES[rank])
    # (the panes a little inside the lines that hold them)
    for a, b, c in panes(look["cuts"]):
        s.tri(at(0.998 * a), at(0.998 * b), at(0.998 * c), way(a + b + c), GLASS_PANE)
    # the country
    country = land(number, look["land"])
    for face in country.faces:
        a, b, c = country.points[face]
        s.tri(at(a), at(b), at(c), up, country.colour(a, b, c))
    if s.detail > -2:
        for strip in [country.strip(country.river, 0.007, 0.017)] + [country.strip(w[::-1], 0.003, 0.007) for w in country.branches]:
            for quad in strip:
                s.quad(*(at(p) for p in quad), up, ROCK)
    if s.detail > 0:
        towns = country.towns
        for a, b in ((towns[0], towns[1]), (towns[1], towns[2]), (towns[3], towns[4]), (towns[4], towns[0]), (towns[0], country.own(0.86, 0.42))):
            for quad in country.strip([np.asarray(a), (np.asarray(a) + b) / 2 + country.own(0.02, 0.03), np.asarray(b)], 0.0022, 0.0022, 0.0045):
                s.quad(*(at(p) for p in quad), up, ROAD)
        houses(s, at, way, country)
        underside(s, at, way, sides)
    # two lit places: the larger towns
    for town in country.towns[:2]:
        p = np.array([town[0], town[1], country.on(*town) + 0.012])
        s.lamp(at(p), side * 0.006 * k, other * 0.006 * k, up, HOME_LAMP)
    # its hit boxes: an eight-sided slab from under the rim up, two squares over it and a cap
    for turn in range(4):
        s.turned_box(base + 0.115 * k * up, up, np.radians(45.0 * turn), (0.43 * k, 1.045 * k, 0.315 * k))
    for turn in (22.5, 67.5):
        s.turned_box(base + 0.59 * k * up, up, np.radians(turn), (0.72 * k, 0.72 * k, 0.16 * k))
    s.turned_box(base + 0.86 * k * up, up, 0.0, (0.47 * k, 0.47 * k, 0.11 * k))
    s.turned_box(base - 0.275 * k * up, up, 0.0, (0.2 * k, 0.2 * k, 0.125 * k))


def houses(s, at, way, country):
    """The towns of a dome: a few rows of small flat-roofed houses, some with a lit window."""
    for n, town in enumerate(country.towns):
        rnd = np.random.RandomState(70 + 10 * country.number + n)
        for i in range(-2, 3):
            for j in range(-1, 2):
                if (i, j) == (0, 0) or rnd.rand() < 0.3:
                    continue
                mid = town + country.own(0.021 * i, 0.024 * j)
                wide, deep, tall = 0.004 + 0.004 * rnd.rand(), 0.004 + 0.003 * rnd.rand(), 0.006 + 0.012 * rnd.rand() ** 2
                low = country.on(*mid) - 0.004
                x, y = country.own(wide, 0.0), country.own(0.0, deep)
                c = [np.array([*(mid + a * x + b * y), low]) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                top = np.array([0.0, 0.0, tall + 0.004])
                for m in range(4):
                    a, b = c[m], c[(m + 1) % 4]
                    out = (a + b) / 2 - (c[0] + c[2]) / 2
                    s.quad(at(a), at(b), at(b + top), at(a + top), way(out), HOUSE)
                    if m == n % 4 and rnd.rand() < 0.7:
                        out = out / np.sqrt((out * out).sum()) * 0.0006
                        g, h = (a * 0.75 + b * 0.25) + out, (a * 0.25 + b * 0.75) + out
                        s.quad(at(g + top * 0.55), at(h + top * 0.55), at(h + top * 0.8), at(g + top * 0.8), way(out), WINDOW)
                s.quad(*(at(p + top) for p in c), way((0, 0, 1)), HOUSE_ROOF)


def underside(s, at, way, sides):
    """The windows round a dome's rim, and the ribs and tanks on the plate under it."""
    ring = lambda t, r, h: np.array([r * np.cos(t), r * np.sin(t), h])
    for j in range(sides):
        t0, t1 = 2 * np.pi * j / sides, 2 * np.pi * (j + 1) / sides
        a, b = ring(t0, 1.0465, 0.0), ring(t1, 1.0465, 0.0)
        for n, (u, v) in enumerate(((0.08, 0.17), (0.33, 0.42), (0.58, 0.67), (0.83, 0.92))):
            p, q = a + (b - a) * u, a + (b - a) * v
            lit_up = (j * 5 + n * 3) % 7 not in (0, 3)
            s.quad(at(p + [0, 0, -0.02]), at(q + [0, 0, -0.02]), at(q + [0, 0, -0.014]), at(p + [0, 0, -0.014]), way(p + q),
                   WINDOW if lit_up else WINDOW_DARK)
    for j in range(16):
        t = 2 * np.pi * (j + 0.5) / 16
        across = ring(t + np.pi / 2, 0.012, 0.0)
        a, b, c, d = ring(t, 0.24, -0.22), ring(t, 0.6, -0.148), ring(t, 0.6, -0.12), ring(t, 0.24, -0.2)
        for w in (across, -across):
            s.quad(at(a + w), at(b + w), at(c + w), at(d + w), way(w), METAL)
        s.quad(at(a - across), at(b - across), at(b + across), at(a + across), way((0, 0, -1)), METAL_PALE)
    for j in range(8):
        t = 2 * np.pi * j / 8
        out, across = ring(t, 1.0, 0.0), ring(t + np.pi / 2, 1.0, 0.0)
        s.block(at(out * 0.76 + [0, 0, -0.135]), (at(out) - at((0, 0, 0))) * 0.045, (at(across) - at((0, 0, 0))) * 0.028,
                (at((0, 0, 1)) - at((0, 0, 0))) * 0.022, METAL_PALE if j % 2 else METAL)


def passage(s, start, end, half, boxed=True):
    """An enclosed square passageway from `start` to `end`, with hoops along it and, near by, a row of windows on each side."""
    start, end = np.asarray(start, dtype=np.float64), np.asarray(end, dtype=np.float64)
    way = end - start
    long = np.sqrt((way * way).sum())
    way = way / long
    side, other = up_and_round(way)
    s.block((start + end) / 2, side * half, other * half, way * long / 2, METAL, {2: METAL_DARK, 3: METAL_PALE}, skip=(4, 5))
    if s.detail > -2:
        for n in range(2, 9) if s.detail > 0 else (3, 6):
            s.block(start + way * long * n / 9.0, side * half * 1.14, other * half * 1.14, way * half * 0.16, METAL_PALE)
    if s.detail > 0:
        for n in range(2, 8):
            for m in range(3):
                p = start + way * long * (n + 0.25 + 0.25 * m) / 9.0
                for out in (side, -side, other, -other):
                    across = np.cross(way, out)
                    s.quad(*(p + out * half * 1.01 + way * a * 0.0032 + across * b * 0.0016 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))),
                           out, WINDOW if (n + m) % 4 else WINDOW_DARK)
    if boxed:
        s.beam_box(start, end, half * 1.1)


def places_of_domes(form):
    """Where each dome's foot is and the way it faces, with where its passageway leaves the stalk's hub."""
    out = []
    if form == "tiers":
        for tier, height in ((1, 0.28), (0, 0.0), (-1, -0.28)):
            for n in range(4):
                angle = np.radians(45.0 + 90.0 * n)
                level = np.array([np.cos(angle), 0.0, np.sin(angle)])
                up = np.array([0.0, float(tier), 0.0]) if tier else level
                base = level * 0.6 + np.array([0.0, 0.46 * tier, 0.0])
                out.append((base, up, level * HUB * 0.9 + np.array([0.0, height, 0.0]), n))
        return out
    golden = (1 + np.sqrt(5)) / 2
    corners = [np.array(p, dtype=np.float64) for a in (-1, 1) for b in (-golden, golden)
               for p in ((0, a, b), (a, b, 0), (b, 0, a))]
    # (the stalk goes through the middles of two opposite faces, so that no dome stands in its way)
    y = np.ones(3) / np.sqrt(3)
    x = np.array([1.0, -1.0, 0.0]) / np.sqrt(2)
    axes = np.stack([x, y, np.cross(x, y)])
    ways = sorted((tuple(axes @ (p / np.sqrt((p * p).sum()))) for p in corners),
                  key=lambda w: (-round(w[1], 6), round(np.arctan2(w[2], w[0]), 6)))
    return [(np.array(w) * 0.63, np.array(w), np.array(w) * STALK * 0.5, n % 3) for n, w in enumerate(ways)]


def shepherd(s, form=None):
    form = form or FORM
    sides = DETAIL[s.detail]["stalk"]
    y, x = np.array([0.0, 1.0, 0.0]), np.array([1.0, 0.0, 0.0])
    plate = lambda j: METAL if j % 2 else METAL_PALE
    # the stalk with its hoops, and the hubs the passageways leave from
    hubs = (-0.28, 0.0, 0.28) if form == "tiers" else (0.0,)
    half = 0.055 if form == "tiers" else 0.13
    profile, mats = [(-0.8, STALK)], []

    def to(h, r, mat):
        profile.append((h, r))
        mats.append(mat)

    def band(h, wide=0.012, r=STALK * 1.1):
        to(h - wide, STALK, plate)
        to(h - wide, r, METAL_DARK)
        to(h + wide, r, METAL_PALE)
        to(h + wide, STALK, METAL_PALE)

    if s.detail > -2:
        band(-0.72, 0.03, STALK * 1.22)
    for h in ([-0.51] if s.detail > -2 else []):
        band(h)
    for hub in hubs:
        if hub and hub > 0 and s.detail:
            band(hub / 2)
        to(hub - half, STALK, plate)
        to(hub - half * 0.8, HUB, METAL_DARK)
        to(hub + half * 0.8, HUB, lambda j: METAL if j % 2 else METAL_PALE)
        to(hub + half, STALK, METAL_PALE)
        if hub < 0 and s.detail:
            band(hub / 2)
    if s.detail > -2:
        band(0.51)
        band(0.78, 0.035, STALK * 1.22)
    to(0.83, STALK, plate)
    to(0.83, 0.0, METAL)
    turned_shape(s, (0, 0, 0), y, x, profile, sides, mats, turn=np.pi / sides)
    # the masthead: a block, a railing round it and the aerial with its lamp
    turned_shape(s, (0, 0, 0), y, x, [(0.83, 0.03), (0.88, 0.03), (0.9, 0.012), (0.9, 0.0)], 6, [METAL, METAL_DARK, METAL])
    if s.detail > 0:
        for j in range(sides):
            a, b = (2 * np.pi * (j + k) / sides for k in (0, 1))
            p, q = (np.array([0.062 * np.cos(t), 0.865, 0.062 * np.sin(t)]) for t in (a, b))
            A.bar(s, p, q, 0.0022, 3, METAL_PALE)
            if j % 3 == 0:
                A.bar(s, p - y * 0.035, p, 0.0022, 3, METAL_PALE)
    A.bar(s, (0, 0.9, 0), (0, 0.97, 0), 0.005, 3 if s.detail < 0 else 4, METAL_PALE, ends=True)
    for angle in (0.0, np.pi / 2, np.pi, 1.5 * np.pi):
        out = np.array([np.cos(angle), 0.0, np.sin(angle)])
        s.lamp(y * 0.955 + out * 0.008, np.cross(y, out) * 0.007, y * 0.007, out, DOCK_LAMP)
    # its hit boxes: the stalk as two squares, each hub as two
    for turn in (0.0, np.pi / 4):
        s.turned_box(y * 0.015, y, turn, (STALK * 0.98, STALK * 0.98, 0.815))
        for hub in hubs:
            s.turned_box(y * hub, y, turn + np.pi / 8, (HUB * 0.95, HUB * 0.95, half))
    s.turned_box(y * 0.9, y, 0.0, (0.03, 0.03, 0.07))
    # the domes, each on its passageway
    radius = DOME[form]
    middles = []
    for base, up, start, number in places_of_domes(form):
        dome(s, base, up, radius, number % 3)
        level = np.array([up[0], 0.0, up[2]]) if form == "even" or abs(up[1]) < 0.5 else None
        foot = base - up * radius * 0.3
        if form == "tiers" and level is None:
            # (it comes to the socket's side, under the dome)
            inward = -np.array([base[0], 0.0, base[2]]) / np.sqrt(base[0] ** 2 + base[2] ** 2)
            foot = foot + inward * radius * 0.2
            pad = -inward
        else:
            foot = base - up * radius * 0.38
            pad = up if form == "even" else level
        # (two passageways on one line through the stalk share a box)
        opposite = [m for m in middles if np.allclose(m, -foot, atol=1e-6)]
        passage(s, start, foot, 0.026, boxed=False)
        if opposite:
            s.beam_box(-foot, foot, 0.028)
        elif np.allclose(np.cross(start, foot), 0, atol=1e-6):
            middles.append(foot)
        else:
            s.beam_box(start, foot, 0.028)
        if s.detail > -2 and form == "tiers":
            side = np.cross(y, pad)
            s.block(start + pad * 0.015, side * 0.042, y * 0.042, pad * 0.014, METAL_PALE)
    if s.detail > 0:
        # rows of windows round the stalk, floor over floor, between its hoops, and a thin hoop between the groups
        for group in range(-11, 12):
            h = group * 0.066 + (0.012 if group > 0 else -0.012 if group < 0 else 0.0)
            if not 0.17 < abs(h) < 0.68:
                continue
            for floor in range(3):
                for j in range(sides):
                    t = 2 * np.pi * (j + 1) / sides
                    out = np.array([np.cos(t), 0.0, np.sin(t)])
                    across = np.cross(y, out)
                    if (j * 3 + floor + group) % 8 < 5:
                        p = out * (STALK * np.cos(np.pi / sides) * 1.004) + y * (h + 0.012 * (floor - 1))
                        s.quad(*(p + across * a * 0.0042 + y * b * 0.0014 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))), out,
                               WINDOW if (j + floor * 2 + group * 3) % 5 else WINDOW_DARK)
    s.foot(-0.8, -0.9)


MAKERS = {"lectern": lectern, "anvil": anvil_station.anvil, "shepherd": shepherd}


def build(name, detail=1, form=None):
    """A station. `detail` 1 is the model; 3 is the picture's (round things of more sides); -1 and -2 are the Sesh's
    station's coarser forms. `form` is how its domes stand, if not as FORM says."""
    made = Station(name, detail)
    if form:
        shepherd(made, form)
    else:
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


def turn_of(yaw, pitch, roll):
    """The game's attitude of three angles: its right, ahead and up as columns (x right, y ahead, z up)."""
    (cy, cp, cr), (sy, sp, sr) = np.cos((yaw, pitch, roll)), np.sin((yaw, pitch, roll))
    return np.array([[cy, sy, 0], [-sy, cy, 0], [0, 0, 1]]) @ np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]]) @ \
        np.array([[cr, 0, sr], [0, 1, 0], [-sr, 0, cr]])


def angles_of(frame):
    """The yaw, pitch and roll of an attitude (`turn_of` backwards)."""
    level = np.hypot(frame[0, 1], frame[1, 1])
    if level < 1e-9:
        pitch = np.copysign(np.pi / 2, frame[2, 1])
        return np.arctan2(-frame[1, 0], frame[0, 0]), pitch, 0.0
    return np.arctan2(frame[0, 1], frame[1, 1]), np.arctan2(frame[2, 1], level), np.arctan2(-frame[2, 0], frame[2, 2])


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
    for middle, half, frame in made.free:
        half = [max(1, int(round(v / h))) for v in half]
        box = {"from": [int(round(m / h)) - v for m, v in zip(middle, half)], "size": [2 * v for v in half]}
        units = [int(round(v / (2 * np.pi) * 65536)) % 65536 for v in angles_of(frame)]
        if any(units):
            box["turn"] = [v - 65536 if v >= 32768 else v for v in units]
        out.append(box)
    for low, wide in made.slabs:
        assert all(v % h == 0 for v in tuple(low) + tuple(wide))
        out.append({"from": [v // h for v in low], "size": [v // h for v in wide]})
    return out


def dock(made):
    """Where the tug docks, in the body's frame and the fight's units, with the ark's terms: the mark
    its middle comes to in the bay, how it lies there (a quarter turn to the left of the station's own attitude:
    its nose inward, towards the spine, its up the station's; in a bay at a stalk's foot, nose up, its own up
    towards the body's -y), and the terms of having docked. Or as the station's `berth` has it."""
    (x0, x1), (y0, y1), (z0, z1) = made.bay
    tug = A.TUG
    if made.nose == (0, 0, 1):
        at = [(x0 + x1) // 2, (y0 + y1 + tug["up"] - tug["down"]) // 2, (z0 + z1 - tug["ahead"] + tug["behind"]) // 2]
        return {"at": at, "turn": [0, 16384, 0], "tolerance": 40, "approach": 120, "speed": 2, "lined": 2048, "hold": 15}
    at = [(x0 + x1 + tug["ahead"] - tug["behind"]) // 2, (y0 + y1) // 2, (z0 + z1 + tug["down"] - tug["up"]) // 2]
    at, turn = made.berth or (at, [-16384, 0, 0])
    return {"at": at, "turn": turn, "tolerance": 40, "approach": 120, "speed": 2, "lined": 2048, "hold": 15}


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
        # (along the box's own right, ahead and up)
        own = local @ turn_of(*(v / 65536.0 * 2 * np.pi for v in box.get("turn", (0, 0, 0))))
        hit |= (np.abs(own) <= half + 1e-6).all(axis=1)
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
    if made.nose == (0, 0, 1):
        points = [(x / h, y / h, z / h) for z in np.arange(z1 - 8, z0 - 24000, -96.0) for grow in (200 if z < z0 - 200 else -8,)
                  for x in np.linspace(x0 - grow, x1 + grow, 7) for y in np.linspace(y0 - grow, y1 + grow, 7)]
        return not inside(boxes, points).any()
    xs = np.arange(x0 + 8, x1 + 24000, 96.0)
    points = []
    for x in xs:
        grow = 200 if x > x1 + 200 else -8
        for y in np.linspace(y0 - grow, y1 + grow, 7):
            for z in np.linspace(z0 - grow, z1 + grow, 7):
                points.append((x / h, y / h, z / h))
    hit = inside(boxes, points)
    # (the two arms stand at the mouth's sides, under it: they are the dock's own)
    arms = inside(boxes[len(made.boxes) - made.arms:len(made.boxes)], points)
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
                     "place": PLACING[name]["place"], "axis": PLACING[name]["axis"], "light": light,
                     "turn_seconds": PLACING[name].get("turn_seconds", 0),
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
    for name, form in [(name, None) for name in NAMES] + [("shepherd", "tiers")]:
        made = build(name, form=form)
        boxes = hull(made)
        most = max(max(abs(v) for v in b["from"]) for b in boxes), max(max(b["size"]) for b in boxes)
        print("%-9s unit %6d  size %s  reach %.3f  %4d triangles  %2d boxes (numbers to %d, sizes to %d)  %2d lamps  "
              "covered %.3f  way in %s  dock %s" % (
                  name, made.unit, size(made), reach(made), len(made.tris), len(boxes), most[0], most[1], len(made.lamps),
                  coverage(made, boxes), "clear" if way_in_is_clear(made, boxes) else "BLOCKED", dock(made)["at"]))


if __name__ == "__main__":
    main()
