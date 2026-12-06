"""The three peoples' own ships from inside: the caller's ship, as seen on the translator screen,
when a speaker calls from its ship and not from its hall. A Vellid kite's cabin, the citadel of
an Orrow hammer, the well of a Sesh skiff. Every talk is a call from ship to ship, so nothing
here is a place the player has gone to: what stands in front is the speaker's own.

rooms.py runs these (`vellid_ship`, `orrow_ship`, `sesh_ship`); pictures.py reads SHIPS from here
without Blender and writes each as a terrain, scenes/<name>.png and .json. Each is a terrain for
the speaker its people already has: the same eye, the same size and the same lights on the
speaker as its hall (vellid.py, orrow.py, sesh.py), and the same thing standing before it (the
reading desk, the anvil, the gaming drum, built by those files), since the speaker's frames are
clear exactly where that thing hides them. The speaker stands in each unseen, so that its shadow
lies where it would.

What each shows is what its ship's model shows (ships.py, models.md), from inside:

- the kite: a folded-paper moth's body in bands, dark ribs and pale veins, lanterns on cords, a
  courier's pigeonholes of scrolls and sealed slips, the dust through a round port;
- the hammer: forged, riveted plate in eight sides, the citadel's lit slit under its hood, a
  grated fire with slit eyes and a stack, chains, pipes, pigs of iron;
- the skiff: an open canoe looking aft, its gold strake, the two battened sails raked back in a
  V, the lump of comet ice lashed down aft under its strap of kelp, a float on arched struts each
  side, nets of ice, crates of toll; no cabin and no wall, but the field that holds the riders'
  air, a faint dome over their place across the keel with its ribs of light.
"""
import math
import random

try:
    import bpy
    from mathutils import Vector

    import blend as B
    from blend import pal
    import orrow
    import sesh
    import vellid
    from orrow import Clay, rod
    from vellid import Heap
except ImportError:  # read by pictures.py, outside Blender, for the names
    bpy = None

R = math.radians

# The ship's scene of each people, and the speaker whose terrain it is.
SHIPS = {"vellid_ship": "vellid", "orrow_ship": "orrow", "sesh_ship": "sesh"}

TERRAIN = (1920, 680)
EYE = (0, -9.2, 1.6)  # the halls' eye: the speakers' frames were rendered from here


def eye():
    return B.camera(EYE, look=(0, 0, 1.6), lens=28.0)


def lights(aim, lamps):
    """Area lamps turned on the speaker's place: (where, power, colour, size) each."""
    aim = Vector(aim)
    for at, power, col, size in lamps:
        rot = (aim - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        B.lamp(at, power, col, kind="AREA", size=size, rot=rot)


def bore(target, loc, radius, depth):
    """Cuts a round hole through target along the cabin's length."""
    c = B.cyl(loc, radius, depth, rot=(R(90), 0, 0), verts=48)
    c.hide_render = True
    b = target.modifiers.new("bore", "BOOLEAN")
    b.operation = "DIFFERENCE"
    b.object = c
    b.solver = "EXACT"
    return c


def staged(build, figure, samples=72):
    """Builds a cabin and stands its speaker in it unseen (its shadow is kept)."""
    build()
    cabin = set(bpy.data.objects)
    figure(0)
    for o in bpy.data.objects:
        if o not in cabin:
            o.visible_camera = False
    return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, shimmer=True)


# ---------------------------------------------------------------------------------------------
# The Vellid kite: the cabin in the moth's body

KITE_RIBS = (-10.6, -8.4, -6.2, -4.0, -1.8, 0.4)
KITE_END = 0.4


def kite_section(a, grow=0.0):
    """The body's section: `a` degrees round from the deck at the viewer's right, over the back,
    to the deck at the left; `grow` is how far outside the ribs."""
    c, s = math.cos(R(a)), math.sin(R(a))
    return Vector((math.copysign(abs(c) ** 0.7, c) * (3.4 + grow), 0.0, (3.55 + grow) * max(0.0, s) ** 0.85))


def kite_mats():
    M = vellid.terrain_mats()
    M.update({
        "frame": B.mat("kite_frame", pal("vellid", 3), 0.55, bump=0.3, bscale=24, wear=pal("vellid", 1), wscale=3.0,
                       wamount=0.55, grain=0.45),
        "band_a": B.mat("kite_band_a", pal("dust", 6), 0.85, bump=0.25, bscale=60, wear=pal("dust", 4), wscale=1.6,
                        wamount=0.55, grain=0.35),
        "band_b": B.mat("kite_band_b", pal("vellid", 5), 0.85, bump=0.25, bscale=60, wear=pal("vellid", 3), wscale=1.6,
                        wamount=0.55, grain=0.35),
        "vein": B.mat("kite_vein", pal("vellid", 14), 0.6, grain=0.25, bscale=40),
        "seal": B.mat("kite_seal", pal("stop", 3), 0.4),
        "deck": B.mat("kite_deck", (48, 30, 38), 0.6, bump=0.4, bscale=30, wear=(30, 20, 30), wscale=2.0, wamount=0.5,
                      grain=0.5),
    })
    return M


def kite_body(M, rnd):
    """The body: dark ribs, the folded paper between them in the bands the body has outside, pale
    veins along it, a planked deck with a runner."""
    for y in KITE_RIBS:
        B.tube([kite_section(a) + Vector((0, y, 0)) for a in range(0, 181, 10)], 0.11, M["frame"])
    for k, (y0, y1) in enumerate(zip(KITE_RIBS, KITE_RIBS[1:])):
        paper = Clay()
        grid = []
        for y in (y0, (y0 + y1) / 2, y1):
            # folded: each crease along the body stands in or out of the one beside it
            grid.append([kite_section(a, 0.1 + (0.09 if (a // 6) % 2 else 0.0)) + Vector((0, y, 0)) for a in range(0, 181, 6)])
        paper.sheet(grid)
        paper.make("paper_band", M["band_a"] if k % 2 else M["band_b"], solid=0.03, flat=True)
    for a in (32, 62, 90, 118, 148):
        p, q = kite_section(a, -0.02), kite_section(a, -0.02)
        rod(p + Vector((0, KITE_RIBS[0], 0)), q + Vector((0, KITE_END, 0)), 0.04, M["vein"], 8)
    B.box((0, -5.1, -0.1), (7.4, 11.4, 0.2), M["deck"])
    for i in range(-8, 9):
        B.box((i * 0.42 + 0.21, -5.1, 0.003), (0.025, 11.4, 0.01), M["black"])
    B.box((0, -5.1, 0.012), (2.3, 11.0, 0.024), M["carpet"])
    for sx in (-1, 1):
        B.box((sx * 1.05, -5.1, 0.016), (0.08, 11.0, 0.026), M["brass"])
        B.box((sx * 0.9, -5.1, 0.016), (0.03, 11.0, 0.026), M["paper_old"])
    B.box((0, KITE_RIBS[0] - 0.2, 1.8), (7.6, 0.2, 4.0), M["wood_dark"])  # behind the eye


def kite_port(M, rnd):
    """The end of the cabin: a bulkhead with a round port ribbed like a lantern, the dust beyond
    it and its cold light."""
    wall = B.box((0, KITE_END + 0.25, 1.8), (7.4, 0.3, 3.9), M["wood_dark"])
    cz, r = 1.95, 1.3
    bore(wall, (0, KITE_END + 0.25, cz), r, 1.0)
    B.torus((0, KITE_END + 0.08, cz), r, 0.09, M["brass"], rot=(R(90), 0, 0))
    B.torus((0, KITE_END + 0.2, cz), 0.5, 0.035, M["frame"], rot=(R(90), 0, 0))
    for k in range(8):
        a = R(22.5 + 45 * k)
        rod((0.5 * math.cos(a), KITE_END + 0.2, cz + 0.5 * math.sin(a)), (r * math.cos(a), KITE_END + 0.2, cz + r * math.sin(a)),
            0.03, M["frame"], 8)
    for sx in (-1, 1):  # panels of the bulkhead beside the port, a pale vein round each
        B.box((sx * 2.45, KITE_END + 0.07, 1.5), (1.1, 0.06, 2.3), M["wood"], 0.02)
        for dx in (-0.55, 0.55):
            B.box((sx * 2.45 + dx, KITE_END + 0.03, 1.5), (0.04, 0.03, 2.3), M["vein"])
        # the archive's seal, as the sail carries it
        B.cyl((sx * 2.45, KITE_END + 0.02, 2.2), 0.24, 0.04, M["brass"], rot=(R(90), 0, 0), verts=24)
        B.cyl((sx * 2.45, KITE_END - 0.005, 2.2), 0.19, 0.04, M["seal"], rot=(R(90), 0, 0), verts=24)
    B.lamp((0, KITE_END + 2.6, 2.4), 1500, pal("ice", 11), kind="AREA", size=2.6, rot=(R(-88), 0, 0))
    for i in range(26):  # dust in the port's light
        o = B.ball((rnd.uniform(-1.6, 1.6), rnd.uniform(-3.0, 0.0), rnd.uniform(1.0, 3.0)), rnd.uniform(0.01, 0.022),
                   M["mote"], segs=6)
        B.shimmer(o, "cool", 2, rnd.uniform(3.0, 8.0), 2.0)


def kite_racks(M, rnd):
    """A courier's load: pigeonholes down both sides, every hole with scrolls seen end on or with
    books and slips; chart tubes, books and a small lamp on top."""
    lumps = {name: Heap() for name in ("paper", "paper_old", "core", "brass", "wax")}
    lumps.update({"book%d" % i: Heap() for i in range(10)})
    y0, y1, top = -8.6, KITE_END - 0.05, 1.86
    wide, high = 0.62, 0.4
    cols, rows = int((y1 - y0) / wide), 4
    for side in (-1, 1):
        face = side * 2.42
        B.box((side * 2.9, (y0 + y1) / 2, top / 2), (0.9, y1 - y0, top), M["wood_dark"])
        B.box((side * 2.82, (y0 + y1) / 2, top + 0.03), (1.0, y1 - y0 + 0.1, 0.07), M["wood"], 0.015)
        B.box((side * 2.82, (y0 + y1) / 2, 0.1), (1.0, y1 - y0 + 0.1, 0.2), M["wood"], 0.015)
        for c in range(cols + 1):
            B.box((face + side * 0.06, y0 + c * wide, top / 2), (0.16, 0.05, top), M["wood"], 0.008)
        for r in range(rows + 1):
            B.box((face + side * 0.06, (y0 + y1) / 2, 0.2 + r * high), (0.16, y1 - y0, 0.04), M["wood"], 0.006)
        for c in range(cols):
            for r in range(rows):
                cy, cz = y0 + (c + 0.5) * wide, 0.22 + r * high
                kind = rnd.random()
                if kind < 0.62:  # scrolls
                    rad = rnd.uniform(0.045, 0.065)
                    per = int((wide - 0.08) / (2 * rad))
                    for layer in range(rnd.randint(2, 3)):
                        for i in range(per - layer % 2):
                            if rnd.random() < 0.14:
                                continue
                            at = Vector((face + side * (0.2 + rnd.uniform(0.0, 0.08)), cy - (per - 1 - layer % 2) * rad + i * 2 * rad,
                                         cz + rad + layer * rad * 1.74))
                            if at.z + rad > cz + high - 0.05:
                                continue
                            lumps["paper" if rnd.random() < 0.6 else "paper_old"].coin(at, (1, 0, 0), rad, 0.42, 12)
                            lumps["core"].coin(at - Vector((side * 0.212, 0, 0)), (1, 0, 0), rad * 0.3, 0.012, 8)
                            if rnd.random() < 0.2:  # sealed
                                lumps["wax"].coin(at - Vector((side * 0.214, 0, 0)), (1, 0, 0), rad * 0.55, 0.012, 8)
                elif kind < 0.9:  # books, their spines to the aisle
                    y = cy - wide / 2 + 0.06
                    while y < cy + wide / 2 - 0.09:
                        w = rnd.uniform(0.035, 0.08)
                        tall = rnd.uniform(0.24, 0.33)
                        lumps["book%d" % rnd.randrange(10)].slab(Vector((face + side * 0.2, y + w / 2, cz + tall / 2)),
                                                                 Vector((0.17, 0, 0)), Vector((0, w / 2, 0)), Vector((0, 0, tall / 2)))
                        if rnd.random() < 0.5:
                            lumps["brass"].slab(Vector((face + side * 0.028, y + w / 2, cz + tall * rnd.uniform(0.55, 0.8))),
                                                Vector((0.004, 0, 0)), Vector((0, w * 0.36, 0)), Vector((0, 0, 0.012)))
                        y += w + 0.004
                else:  # slips lying flat
                    for i in range(rnd.randint(2, 6)):
                        lumps["paper" if i % 2 else "paper_old"].slab(Vector((face + side * 0.2, cy, cz + 0.02 + i * 0.04)),
                                                                      Vector((0.17, 0, 0)), Vector((0, 0.2, 0)), Vector((0, 0, 0.018)))
        # on top: chart tubes standing in a rack, piles of books
        for y in (-6.9, -4.6, -2.4, -0.5):
            B.box((side * 2.85, y, top + 0.2), (0.5, 0.7, 0.05), M["wood_light"], 0.01)
            for i in range(4):
                tall = rnd.uniform(0.5, 0.8)
                B.cyl((side * 2.85 + rnd.uniform(-0.1, 0.1), y - 0.24 + i * 0.16, top + 0.07 + tall / 2), 0.05, tall,
                      M["paper_old"] if i % 2 else M["paper"], rot=(R(rnd.uniform(-7, 7)), R(rnd.uniform(-7, 7)), 0), verts=10)
        for y, n in ((-5.7, 4), (-3.5, 3), (-1.4, 5)):
            z = top + 0.07
            for k in range(n):
                thick = rnd.uniform(0.05, 0.09)
                B.box((side * 2.75, y, z + thick / 2), (rnd.uniform(0.3, 0.38), rnd.uniform(0.24, 0.3), thick),
                      M["book"][rnd.randrange(10)], 0.008, rot=(0, 0, R(rnd.uniform(-20, 20))))
                z += thick
    for name, c in lumps.items():
        c.make("load_" + name, M["book"][int(name[4:])] if name.startswith("book") else M[name])


def kite_hung(M, rnd):
    """What hangs from the ribs: lanterns on cords, and strings of sealed slips along the veins."""
    for x, y, z, size, power in ((-2.0, -1.5, 2.5, 0.6, 70.0), (2.05, -3.3, 2.55, 0.62, 80.0), (1.9, -0.4, 2.7, 0.55, 60.0),
                                 (-2.2, -5.4, 2.6, 0.6, 60.0)):
        top = (3.55 ** (1 / 0.85) * (1 - (abs(x) / 3.4) ** (2 / 0.7)) ** 0.5) ** 0.85  # the body's skin over x
        vellid.lantern(M, x, y, z, top, power, size)
    slips, seals = Clay(), Clay()
    for a in (62, 118):
        p = kite_section(a, -0.06)
        y = -7.4
        while y < KITE_END - 0.3:
            drop = rnd.uniform(0.22, 0.5)
            at = p + Vector((0, y, -drop))
            B.cyl((at.x, at.y, at.z + drop / 2 + 0.07), 0.004, drop, M["wood_dark"], verts=5)
            turn = R(rnd.uniform(-35, 35))
            ax = Vector((math.cos(turn), math.sin(turn), 0))
            slips.slab(at, ax * 0.06, Vector((-ax.y, ax.x, 0)) * 0.003, Vector((0, 0, 0.085)))
            seals.coin(at + Vector((-ax.y, ax.x, 0)) * 0.006 * (-1 if at.x > 0 else 1) - Vector((0, 0, 0.04)),
                       (-ax.y, ax.x, 0), 0.024, 0.008, 8)
            y += rnd.uniform(0.2, 0.36)
    slips.make("slips", M["paper"], flat=True)
    seals.make("slip_seals", M["wax"], flat=True)
    # an instrument at the viewer's right, a tub of rolled charts at the left
    vellid.armillary(M, (1.85, -0.5, 1.2), 0.4)
    B.cyl((-1.85, -0.45, 0.3), 0.3, 0.6, M["wood"], verts=20)
    for z in (0.1, 0.5):
        B.torus((-1.85, -0.45, z), 0.305, 0.02, M["brass"])
    for i in range(7):
        a = i * 0.9
        tall = rnd.uniform(0.9, 1.3)
        B.cyl((-1.85 + 0.15 * math.cos(a), -0.45 + 0.15 * math.sin(a), 0.2 + tall / 2), 0.045, tall,
              M["paper_old"] if i % 3 else M["paper"], rot=(R(8 * math.sin(a)), R(8 * math.cos(a)), 0), verts=10)


def kite_cabin():
    rnd = random.Random(31)
    M = kite_mats()
    kite_body(M, rnd)
    kite_port(M, rnd)
    kite_racks(M, rnd)
    kite_hung(M, rnd)
    vellid.desk(M, rnd)
    B.world(pal("dust", 1), 0.6, dust=pal("dust", 5), dust2=pal("dust", 8), scale=1.6, stars=5.0, seed=9.0)
    # as in the stacks: the desk lamp's glow from below at the viewer's left, a lantern's from over
    # the other shoulder, low fills from before (the port's cold light from behind is the port's own)
    lights((0, vellid.FIGURE_Y, 1.65), (((-1.9, -5.3, 1.9), 190, pal("glow", 22), 1.0),
                                        ((-1.7, -1.6, 2.7), 300, pal("glow", 20), 1.2),
                                        ((1.9, -7.8, 2.6), 150, pal("vellid", 13), 3.0),
                                        ((0.2, -5.6, 0.7), 16, pal("glow", 23), 1.5)))
    eye()


def vellid_ship():
    return staged(kite_cabin, vellid.keeper)


# ---------------------------------------------------------------------------------------------
# The Orrow hammer: the citadel on the head

CIT_W, CIT_KNEE, CIT_TOP, CIT_CROWN = 3.5, 2.0, 3.45, 2.2  # half its width, where the sides lean in, its height
CIT_END = 1.0
CIT_RIBS = (-7.4, -5.0, -2.6, -0.2)
CIT_LEAN = math.atan2(CIT_W - CIT_CROWN, CIT_TOP - CIT_KNEE)
CIT_SLANT = math.hypot(CIT_W - CIT_CROWN, CIT_TOP - CIT_KNEE)


def citadel_mats():
    M = orrow.terrain_mats()
    M.update({
        "plate": B.mat("cit_plate", pal("grey", 5), 0.5, 0.8, bump=0.35, bscale=18, wear=pal("orrow", 2), wscale=1.6,
                       wamount=0.58, grain=0.45),
        "deck": B.mat("cit_deck", pal("grey", 3), 0.55, 0.75, bump=0.4, bscale=40, wear=pal("grey", 1), wscale=2.0,
                      wamount=0.52, grain=0.45),
        "dial": B.mat("cit_dial", pal("paint", 14), 0.5),
    })
    return M


def studs(clay, a, b, step, r=0.045):
    """A row of rivet heads from a to b."""
    a, b = Vector(a), Vector(b)
    n = max(1, int((b - a).length / step))
    for i in range(n + 1):
        clay.ball(a + (b - a) * (i / n), r, segs=6)


def citadel_shell(M, rnd):
    """Eight sides of riveted plate: upright sides that lean in to a flat crown, frames of iron
    round them, a plated deck."""
    riv = Clay()
    y0, long_ = -10.6, CIT_END + 10.6
    mid = (y0 + CIT_END) / 2
    B.box((0, mid, -0.1), (2 * CIT_W + 0.6, long_, 0.2), M["deck"])
    for y in (-8.0, -6.2, -4.4, -2.6, -0.8):
        B.box((0, y, 0.003), (2 * CIT_W, 0.04, 0.01), M["black"])
        studs(riv, (-CIT_W + 0.2, y + 0.12, 0.0), (CIT_W - 0.2, y + 0.12, 0.0), 0.35, 0.035)
    for x in (-2.1, -0.7, 0.7, 2.1):
        B.box((x, mid, 0.003), (0.04, long_, 0.01), M["black"])
    B.box((0, mid, CIT_TOP + 0.1), (2 * CIT_CROWN + 0.5, long_, 0.2), M["iron_dark"])
    B.box((0, y0 - 0.1, 1.8), (2 * CIT_W + 0.6, 0.2, 4.0), M["iron_dark"])  # behind the eye
    for side in (-1, 1):
        B.box((side * (CIT_W + 0.1), mid, CIT_KNEE / 2), (0.2, long_, CIT_KNEE + 0.1), M["plate"])
        cx, cz = side * ((CIT_W + CIT_CROWN) / 2 + 0.1 * math.cos(CIT_LEAN)), (CIT_KNEE + CIT_TOP) / 2 + 0.1 * math.sin(CIT_LEAN)
        B.box((cx, mid, cz), (0.2, long_, CIT_SLANT + 0.3), M["plate"], rot=(0, -side * CIT_LEAN, 0))
        # a strap along each side half way up, and one at the knee, riveted
        for z in (1.0, CIT_KNEE):
            B.box((side * (CIT_W - 0.02), mid, z), (0.06, long_, 0.18), M["iron_worn"], 0.01)
            studs(riv, (side * (CIT_W - 0.06), y0, z), (side * (CIT_W - 0.06), CIT_END, z), 0.3)
        # the seams of the plates, upright, between the frames
        for y in (-8.6, -6.2, -3.8, -1.4):
            B.box((side * (CIT_W - 0.005), y, CIT_KNEE / 2), (0.02, 0.05, CIT_KNEE), M["black"])
    for y in CIT_RIBS:  # the frames
        for side in (-1, 1):
            B.box((side * (CIT_W - 0.12), y, CIT_KNEE / 2), (0.24, 0.34, CIT_KNEE), M["iron"], 0.02)
            studs(riv, (side * (CIT_W - 0.25), y - 0.1, 0.15), (side * (CIT_W - 0.25), y - 0.1, CIT_KNEE - 0.1), 0.28)
            cx = side * ((CIT_W + CIT_CROWN) / 2 - 0.12 * math.cos(CIT_LEAN))
            cz = (CIT_KNEE + CIT_TOP) / 2 - 0.12 * math.sin(CIT_LEAN)
            B.box((cx, y, cz), (0.24, 0.34, CIT_SLANT + 0.1), M["iron"], 0.02, rot=(0, -side * CIT_LEAN, 0))
            a = Vector((side * (CIT_W - 0.25 * math.cos(CIT_LEAN)), y - 0.1, CIT_KNEE - 0.25 * math.sin(CIT_LEAN) + 0.15))
            b = Vector((side * (CIT_CROWN - 0.25 * math.cos(CIT_LEAN) + 0.1), y - 0.1, CIT_TOP - 0.25 * math.sin(CIT_LEAN) - 0.05))
            studs(riv, a, b, 0.28)
            # a gusset in the knee
            B.poly([(side * (CIT_W - 0.24), y, CIT_KNEE - 0.7), (side * (CIT_W - 0.24), y, CIT_KNEE + 0.1),
                    (side * (CIT_W - 0.95), y, CIT_KNEE + 0.72)], [(0, 1, 2)], M["iron_worn"], solid=0.08)
        B.box((0, y, CIT_TOP - 0.12), (2 * CIT_CROWN + 0.3, 0.34, 0.24), M["iron"], 0.02)
        studs(riv, (-CIT_CROWN, y - 0.1, CIT_TOP - 0.25), (CIT_CROWN, y - 0.1, CIT_TOP - 0.25), 0.28)
    riv.make("rivets", M["iron_light"])


def citadel_slit(M, rnd):
    """The end of the citadel: the bulkhead with its slit under a hood, the dust beyond and its
    cold light; dials, and a wheel of a hatch."""
    riv = Clay()
    y = CIT_END
    wall = B.box((0, y + 0.2, 1.8), (2 * CIT_W + 0.4, 0.4, 3.9), M["plate"])
    B.cut(wall, (0, y + 0.2, 2.5), (5.0, 1.0, 0.36))
    for z in (2.26, 2.74):
        B.box((0, y - 0.02, z), (5.4, 0.08, 0.14), M["iron"], 0.015)
        studs(riv, (-2.6, y - 0.07, z), (2.6, y - 0.07, z), 0.3)
    for x in (-2.62, -0.9, 0.9, 2.62):  # the bars that part the slit
        B.box((x, y - 0.02, 2.5), (0.14, 0.1, 0.5), M["iron"], 0.015)
    B.box((0, y - 0.24, 2.95), (5.6, 0.6, 0.1), M["iron_dark"], 0.02, rot=(R(-24), 0, 0))  # the hood
    for z in (0.5, 1.5):
        B.box((0, y - 0.02, z), (2 * CIT_W, 0.06, 0.16), M["iron_worn"], 0.01)
        studs(riv, (-CIT_W + 0.3, y - 0.07, z), (CIT_W - 0.3, y - 0.07, z), 0.3)
    B.lamp((0, y + 2.4, 2.9), 1700, pal("ice", 9), kind="AREA", size=3.0, rot=(R(-98), 0, 0))
    # dials at the viewer's right of the smith, under the slit
    for i, (x, z, r) in enumerate(((2.25, 1.85, 0.2), (2.75, 1.85, 0.2), (2.5, 1.38, 0.26))):
        B.cyl((x, y - 0.05, z), r, 0.08, M["brass"], rot=(R(90), 0, 0), verts=24)
        B.cyl((x, y - 0.085, z), r * 0.85, 0.03, M["dial"], rot=(R(90), 0, 0), verts=24)
        a = R(40 + 95 * i)
        rod((x, y - 0.105, z), (x + r * 0.7 * math.cos(a), y - 0.105, z + r * 0.7 * math.sin(a)), 0.012, M["black"], 6)
    # and at the left, a small hatch with its wheel
    B.box((-2.5, y - 0.04, 1.3), (1.1, 0.1, 1.5), M["iron"], 0.05)
    studs(riv, (-2.95, y - 0.1, 0.65), (-2.95, y - 0.1, 1.95), 0.26)
    studs(riv, (-2.05, y - 0.1, 0.65), (-2.05, y - 0.1, 1.95), 0.26)
    B.torus((-2.5, y - 0.2, 1.35), 0.3, 0.035, M["iron_light"], rot=(R(90), 0, 0))
    for k in range(3):
        a = R(60 * k)
        rod((-2.5 - 0.3 * math.cos(a), y - 0.2, 1.35 - 0.3 * math.sin(a)), (-2.5 + 0.3 * math.cos(a), y - 0.2, 1.35 + 0.3 * math.sin(a)),
            0.022, M["iron_light"], 6)
    rod((-2.5, y - 0.2, 1.35), (-2.5, y - 0.05, 1.35), 0.05, M["iron_dark"], 8)
    riv.make("end_rivets", M["iron_light"])


def citadel_fire(M, rnd):
    """The fire, against the side at the viewer's left: an iron face with slit eyes and a grated
    mouth, as the Orrow build them, and its stack up through the crown."""
    fx, fy = -2.75, -0.9
    stove = B.box((fx, fy, 1.05), (1.3, 1.5, 2.1), M["iron"], 0.06)
    B.cut(stove, (fx + 0.1, fy - 0.6, 0.75), (0.8, 0.8, 0.8))
    fire = B.box((fx + 0.1, fy - 0.3, 0.75), (0.8, 0.06, 0.8), M["fire"])
    B.shimmer(fire, "warm", 2, 1.2, 0.9)
    for i in range(5):
        B.cyl((fx - 0.22 + i * 0.16, fy - 0.77, 0.75), 0.03, 0.86, M["iron_dark"], verts=8)
    for z in (0.3, 1.2):
        B.box((fx + 0.1, fy - 0.77, z), (1.0, 0.07, 0.1), M["iron_worn"], 0.01)
    for sx in (-0.2, 0.42):  # the eyes
        o = B.box((fx + sx, fy - 0.755, 1.62), (0.36, 0.03, 0.07), M["fire"], rot=(0, R(8 if sx < 0 else -8), 0))
        B.shimmer(o, "warm", 0, 2.5, 0.6)
    riv = Clay()
    for z in (0.12, 1.95):
        studs(riv, (fx - 0.55, fy - 0.76, z), (fx + 0.55, fy - 0.76, z), 0.2, 0.04)
    studs(riv, (fx + 0.66, fy - 0.7, 0.15), (fx + 0.66, fy + 0.7, 0.15), 0.2, 0.04)
    studs(riv, (fx + 0.66, fy - 0.7, 1.95), (fx + 0.66, fy + 0.7, 1.95), 0.2, 0.04)
    riv.make("fire_rivets", M["iron_light"])
    B.cyl((fx, fy + 0.1, 2.75), 0.3, 1.4, M["iron"], verts=20)
    for z in (2.25, 2.9):
        B.torus((fx, fy + 0.1, z), 0.31, 0.04, M["iron_worn"])
    B.lamp((fx + 0.2, fy - 1.3, 0.9), 520, pal("glow", 15), radius=0.3)
    for i in range(14):  # sparks
        o = B.ball((fx + rnd.uniform(-0.3, 0.9), fy - rnd.uniform(0.9, 2.2), rnd.uniform(0.8, 2.6)), rnd.uniform(0.012, 0.028),
                   M["spark"], segs=6)
        B.shimmer(o, "warm", 2, rnd.uniform(4.0, 9.0), 3.0)


def citadel_gear(M, rnd):
    """What is fitted and stowed: caged embers on the frames, pipes along the crown with a horn to
    speak into, chains, a rack of tools and pigs of iron."""
    for side in (-1, 1):
        for y in CIT_RIBS[1:]:
            if side < 0 and y == CIT_RIBS[-1]:
                continue  # the fire's stack is here
            x = side * (CIT_W - 0.42)
            B.box((x + side * 0.1, y - 0.2, 1.72), (0.26, 0.16, 0.08), M["iron_dark"], 0.01)
            o = B.ball((x, y - 0.2, 1.5), 0.1, M["ember"], segs=12)
            B.shimmer(o, "warm", 2, 3.0, 1.5)
            B.cyl((x, y - 0.2, 1.5), 0.15, 0.38, M["cage"], verts=8, smooth=False)
            B.lamp((x - side * 0.22, y - 0.2, 1.5), 26, pal("glow", 16), radius=0.12)
    # pipes along the crown at the viewer's right; one comes down a frame and ends in a horn
    for k, dx in enumerate((0.0, 0.2, 0.4)):
        x, z = CIT_CROWN - 0.25 - dx * 0.6, CIT_TOP - 0.34
        B.cyl((x, -4.8, z), 0.055, 11.6, M["iron_light"] if k == 1 else M["iron_worn"], rot=(R(90), 0, 0), verts=10)
        for y in CIT_RIBS:
            B.torus((x, y + 0.3, z), 0.06, 0.02, M["iron_dark"], rot=(R(90), 0, 0))
    hx = CIT_CROWN - 0.25
    B.tube([(hx, -2.2, CIT_TOP - 0.34), (hx + 0.1, -2.25, CIT_TOP - 0.6), (hx + 0.55, -2.3, CIT_KNEE + 0.5), (hx + 0.75, -2.35, 1.95),
            (hx + 0.6, -2.5, 1.75)], 0.045, M["brass"])
    B.cyl((hx + 0.54, -2.56, 1.7), 0.045, 0.16, M["brass"], rot=(R(56), 0, R(-40)), verts=14, r2=0.1)
    # a valve wheel on the pipes
    B.torus((0.95, -1.3, CIT_TOP - 0.52), 0.17, 0.025, M["stock"], rot=(0, 0, 0))
    for k in range(2):
        a = R(90 * k + 20)
        rod((0.95 - 0.17 * math.cos(a), -1.3 - 0.17 * math.sin(a), CIT_TOP - 0.52),
            (0.95 + 0.17 * math.cos(a), -1.3 + 0.17 * math.sin(a), CIT_TOP - 0.52), 0.016, M["stock"], 6)
    B.cyl((0.95, -1.3, CIT_TOP - 0.43), 0.025, 0.2, M["iron_dark"], verts=8)
    for cx, cy, bottom in ((-1.75, -1.3, 2.35), (1.9, -0.2, 2.6), (-1.2, 0.4, 2.85), (2.45, -3.4, 2.75)):
        orrow.chain(cx, cy, bottom, CIT_TOP, M["iron"])
    # a rack of tools on the side at the viewer's right
    B.box((CIT_W - 0.12, -1.4, 1.75), (0.1, 1.9, 0.1), M["iron_dark"], 0.01)
    for i in range(6):
        y = -2.2 + i * 0.32
        length = 0.85 + 0.2 * ((i * 5) % 3)
        B.cyl((CIT_W - 0.2, y, 1.72 - length / 2), 0.028, length, M["iron_light"] if i % 2 else M["iron"], verts=8)
        if i % 3 == 0:
            B.box((CIT_W - 0.2, y, 1.72 - length), (0.12, 0.24, 0.13), M["iron_dark"], 0.015)
        else:
            B.box((CIT_W - 0.2, y, 1.72 - length), (0.05, 0.06, 0.26), M["iron"], 0.01)
    # pigs of iron, stacked and chained down, at the right; a tub of slag at the left near the eye
    for row in range(3):
        for i in range(3 - row):
            B.box((2.2 + i * 0.46 + row * 0.23, 0.25, 0.1 + row * 0.19), (0.4, 1.1, 0.17), M["pig"], 0.04)
    tub = B.cyl((-2.6, -3.3, 0.36), 0.42, 0.72, M["iron_dark"], verts=20, r2=0.5)
    for z in (0.12, 0.6):
        B.torus((-2.6, -3.3, z), 0.46 + 0.05 * (z > 0.3), 0.03, M["iron_worn"])
    o = B.cyl((-2.6, -3.3, 0.725), 0.45, 0.02, M["fire"], verts=20)
    B.shimmer(o, "warm", 0, 1.4, 1.0)
    B.lamp((-2.6, -3.3, 1.1), 60, pal("glow", 15), radius=0.25)
    del tub


def citadel():
    rnd = random.Random(37)
    M = citadel_mats()
    citadel_shell(M, rnd)
    citadel_slit(M, rnd)
    citadel_fire(M, rnd)
    citadel_gear(M, rnd)
    orrow.anvil_block(M)
    B.world(pal("dust", 1), 0.6, dust=pal("dust", 4), dust2=pal("orrow", 5), scale=1.4, stars=5.0, seed=13.0)
    # as in the smithy: the fire's glow from behind at the viewer's left, a cold light from the
    # right, a glow from over the hump and low fills from before
    lights((0, orrow.FIGURE_Y, 1.7), (((-2.7, -1.2, 2.5), 520, pal("glow", 16), 1.2), ((2.3, -1.2, 2.5), 380, pal("ice", 9), 1.2),
                                      ((-1.8, -8.4, 2.6), 200, pal("paint", 13), 3.5),
                                      ((-0.6, -1.6, 3.2), 160, pal("glow", 17), 1.2),
                                      ((2.6, -7.6, 0.9), 40, pal("steel", 11), 3.0)))
    eye()


def orrow_ship():
    return staged(citadel, orrow.smith)


# ---------------------------------------------------------------------------------------------
# The Sesh skiff: the well of the canoe, looking aft

WELL = 1.75  # half the width of the bottom boards
BEAM = 3.15  # half the width at the gunwale
SHEER = 1.38  # the gunwale's height


def narrow(y):
    """How much of its width the canoe keeps at y: all of it by the rider, less towards the stern."""
    t = max(0.0, min(1.0, (y - 1.0) / 13.0))
    return 1.0 - 0.9 * t * t * (3 - 2 * t)


def hull_at(side, t, y, off=0.0):
    """A place on the canoe's inside: t from the bottom boards (0) up the flank to the gunwale (1)."""
    k = narrow(y)
    t = max(0.0, min(1.0, t))
    x = WELL + (BEAM - WELL) * (1 - (1 - t) ** 1.7) - off * 0.8
    z = SHEER * t ** 1.25 + 0.5 * (1 - k) + off * 0.6
    return Vector((side * x * k, y, z))


def skiff_mats():
    M = sesh.terrain_mats()
    M.update({
        "hull": B.mat("skiff_hull", pal("sesh", 7), 0.6, bump=0.4, bscale=22, wear=pal("sesh", 4), wscale=2.2, wamount=0.52,
                      grain=0.5),
        "hull_dark": B.mat("skiff_dark", pal("sesh", 4), 0.65, bump=0.4, bscale=22, wear=pal("sesh", 2), wscale=2.0,
                           wamount=0.5, grain=0.5),
        "trim": B.mat("skiff_trim", pal("glow", 24), 0.4, 0.7, wear=pal("paint", 8), wscale=8.0, wamount=0.6, grain=0.3),
        "sail": B.mat("skiff_sail", pal("sesh", 12), 0.85, bump=0.4, bscale=40, wear=pal("sesh", 10), wscale=1.4,
                      wamount=0.52, grain=0.35),
        "lump": B.mat("skiff_lump", pal("ice", 11), 0.2, emit=0.22, ecol=pal("ice", 9), bump=0.3, bscale=9, wear=pal("ice", 8),
                      wscale=2.5, wamount=0.55),
        "kelp": B.mat("skiff_kelp", pal("sesh", 3), 0.5, bump=0.4, bscale=30, wear=pal("sesh", 5), wscale=5.0, wamount=0.55,
                      grain=0.4),
    })
    return M


def kelp(M, root, length, sway, rnd, wide=0.11):
    """A streamer of kelp hanging from root: a ribbon that waves as it falls."""
    root = Vector(root)
    grid = []
    turn = rnd.uniform(0, 3.14)
    for i in range(13):
        v = i / 12
        mid = root + Vector((sway * math.sin(v * 5.0 + turn) * v, 0.5 * sway * math.sin(v * 3.1 + turn) * v, -length * v))
        w = wide * (0.5 + math.sin(math.pi * min(1.0, v * 1.15)) * 0.8)
        ax = Vector((math.cos(turn + v * 1.6), math.sin(turn + v * 1.6), 0))
        grid.append([mid - ax * w, mid, mid + ax * w])
    c = Clay()
    c.sheet(grid)
    return c.make("kelp", M["kelp"], solid=0.012)


def skiff_hull(M, rnd):
    """The canoe: bottom boards, lapped strakes up each flank on ribs of comet-bone, the gold
    strake at the gunwale, thwarts, and the hull drawing in to the stern."""
    y0, y1 = -10.8, 14.0
    ys = [y0 + (y1 - y0) * i / 40 for i in range(41)]
    boards = Clay()
    boards.sheet([[hull_at(-1, 0, y) - Vector((0, 0, 0.0)), hull_at(1, 0, y)] for y in ys])
    boards.make("boards", M["deck"], solid=0.05)
    for i in range(-4, 5):
        rod((i * 0.4, y0, 0.006), (i * 0.4 * narrow(9.0), 9.0, 0.5 * (1 - narrow(9.0)) + 0.006), 0.012, M["black"], 4)
    for side in (-1, 1):
        for k in range(5):  # strakes, each lapped over the one below
            t0, t1 = k / 5, (k + 1) / 5 + 0.02
            c = Clay()
            c.sheet([[hull_at(side, t0, y, -0.02 - 0.03), hull_at(side, t1, y, -0.02)] for y in ys])
            c.make("strake", M["hull"] if k % 2 else M["hull_dark"], solid=0.05)
        B.tube([hull_at(side, 1.0, y, 0.03) for y in ys[::2]], 0.085, M["trim"])
        B.tube([hull_at(side, 0.62, y, 0.05) for y in ys[::2]], 0.03, M["rope"])
    lash = Clay()
    y = -9.4
    while y < 11.0:  # the ribs
        for side in (-1, 1):
            B.tube([hull_at(side, t / 8, y, 0.07) for t in range(9)], 0.07, M["rib"])
            lash.ball(hull_at(side, 1.0, y, 0.05), 0.12, (0.8, 1, 1), segs=8)
        rod(hull_at(-1, 0.0, y, 0.07), hull_at(1, 0.0, y, 0.07), 0.06, M["rib"], 8)
        y += 1.55
    lash.make("lashings", M["rope"])
    for y in (2.9, 6.4):  # thwarts abaft the rider
        rod(hull_at(-1, 0.8, y), hull_at(1, 0.8, y), 0.075, M["pole"], 10)
    # the stern: the hull's point, and the kelp that streams from it
    end = hull_at(1, 1.0, y1)
    end.x = 0.0
    for i in range(3):
        kelp(M, end + Vector((0.2 * (i - 1), 0.3, 0.2)), 3.4 + 0.5 * i, 0.5, rnd, 0.22)


def skiff_rig(M, rnd):
    """The two sails, raked back and leaning out in a V: a mast and a boom each, the cloth in
    panels with two battens and a patch; a line from mast to mast with pennants on it."""
    cloth, patch = Clay(), Clay()
    tops = {}
    for side in (-1, 1):
        foot = Vector((side * 1.95, 0.9, 0.55))
        top = Vector((side * 6.3, 8.6, 10.6))
        boom = Vector((side * 3.5, 8.4, 1.75))
        peak = Vector((side * 8.2, 13.6, 8.6))
        tops[side] = (foot, top)
        rod(foot - (top - foot).normalized() * 0.5, top, 0.13, M["pole"], 12, r2=0.07)
        rod(foot + Vector((0, 0, 0.25)), boom, 0.085, M["pole"], 10)
        B.cyl((foot.x, foot.y, 0.32), 0.26, 0.4, M["trim"], verts=12)
        for t in (0.12, 0.3, 0.5):
            B.torus(foot + (top - foot) * t, 0.13, 0.03, M["rope"], rot=(top - foot).to_track_quat("Z", "Y").to_euler())
        grid = []
        for i in range(13):
            v = i / 12
            a, b = foot + Vector((0, 0, 0.3)) + (top - foot) * (0.04 + 0.92 * v), boom + (peak - boom) * v
            belly = Vector((-side * 0.5, -0.3, 0)) * math.sin(math.pi * v)
            grid.append([a + (b - a) * (u / 8) + belly * math.sin(math.pi * u / 8) for u in range(9)])
        cloth.sheet(grid)
        for v in (4, 8):  # the battens
            rod(grid[v][0], grid[v][8], 0.05, M["trim"], 8)
        patch.sheet([[grid[1 + i][2 + u] + Vector((-side * 0.03, -0.03, 0)) for u in range(3)] for i in range(3)])
        rod(grid[12][0], grid[12][8], 0.06, M["pole"], 8)
        # kelp from the boom
        for t in (0.3, 0.55, 0.8):
            kelp(M, foot + Vector((0, 0, 0.25)) + (boom - foot) * t, rnd.uniform(0.7, 1.1), 0.12, rnd)
    cloth.make("sails", M["sail"], solid=0.03)
    patch.make("sail_patch", M["kelp"], solid=0.02)
    # the line between the masts, low enough to be seen, with pennants and two nets of ice
    ends = [tops[s][0] + (tops[s][1] - tops[s][0]) * 0.34 for s in (-1, 1)]
    pts = [ends[0] + (ends[1] - ends[0]) * (i / 24) - Vector((0, 0, 0.55 * math.sin(math.pi * i / 24))) for i in range(25)]
    B.tube(pts, 0.014, M["rope"])
    for i in range(1, 24):
        p = pts[i]
        B.poly([p + Vector((-0.11, 0, 0)), p + Vector((0.11, 0, 0)), p + Vector((0.02 * math.sin(i), 0, -0.34))], [(0, 1, 2)],
               M[("cloth_w", "rug_pale", "cloth_c", "rug_c")[i % 4]], solid=0.008)
    for i, r in ((3, 0.34), (7, 0.3)):
        sesh.ice_net((pts[i].x, pts[i].y, pts[i].z - 0.95), pts[i].z, M, rnd, r)


def skiff_floats(M, rnd):
    """A float each side on two arched struts with a web of sailcloth between them: seen over the
    gunwale."""
    web = Clay()
    for side in (-1, 1):
        fx, fz = side * 6.7, -0.1
        B.ball((fx, 2.0, fz), 0.85, M["hull_dark"], scale=(1, 6.5, 0.9), segs=24)
        B.torus((fx, 2.6, fz), 0.84, 0.07, M["trim"], rot=(R(90), 0, 0))
        o = B.ball((fx, -2.6, fz + 0.55), 0.16, M["lantern"], segs=12)
        B.shimmer(o, "warm", 2, 3.0)
        B.poly([(fx, 4.0, fz - 0.5), (fx, 6.6, fz - 0.5), (fx, 6.0, fz - 1.6)], [(0, 1, 2)], M["hull"], solid=0.08)
        arcs = []
        for y in (-0.6, 3.6):
            root = hull_at(side, 0.9, y, -0.1)
            pts = [root + (Vector((fx, y + 0.4, fz + 0.5)) - root) * (i / 10) + Vector((0, 0, 1.05 * math.sin(math.pi * i / 10)))
                   for i in range(11)]
            B.tube(pts, 0.1, M["hull"])
            arcs.append(pts)
        web.sheet([[arcs[0][i] + (arcs[1][i] - arcs[0][i]) * (u / 6) - Vector((0, 0, 0.12 * math.sin(math.pi * u / 6)))
                    for u in range(7)] for i in range(1, 10)])
        kelp(M, (fx, 7.2, fz), 2.6, 0.4, rnd, 0.2)
    web.make("webs", M["sail"], solid=0.02)


def skiff_ice(M, rnd):
    """The lump of comet ice lashed down aft, under a strap of kelp."""
    at = Vector((0, 2.0, 1.05))
    o = B.ball(at, 1.0, M["lump"], scale=(1.25, 1.0, 0.95), segs=9)
    for p in o.data.polygons:
        p.use_smooth = False
    B.shimmer(o, "cool", 2, 0.9, 0.8)
    for i in range(7):
        a = rnd.uniform(0, 6.28)
        o = B.ball(at + Vector((math.cos(a) * 0.85, math.sin(a) * 0.55, rnd.uniform(-0.3, 0.6))), rnd.uniform(0.3, 0.5), M["lump"],
                   scale=(1, rnd.uniform(0.7, 1.0), rnd.uniform(0.7, 1.2)), rot=(a, a * 0.7, 0), segs=7)
        for p in o.data.polygons:
            p.use_smooth = False
        B.shimmer(o, "cool", 2, 1.4, 0.8)
    pts = [Vector((1.5 * math.cos(R(a)), 2.0, 0.12 + 1.98 * math.sin(R(a)))) for a in range(0, 181, 12)]
    c = Clay()
    c.sheet([[p + Vector((0, -0.28, 0)), p + Vector((0, 0.28, 0))] for p in pts])
    c.make("strap", M["kelp"], solid=0.04)
    for dy in (-0.75, 0.75):
        B.tube([p * 1.0 + Vector((0, dy, 0)) - Vector((0, 0, 0.1 * abs(dy))) for p in pts], 0.03, M["rope"])
    B.lamp((0, 1.0, 2.4), 420, pal("ice", 11), radius=0.6)


def skiff_load(M, rnd):
    """What the riders carry: crates of toll, cushions, a lantern on a crook, coiled wake lines,
    kelp over the gunwale."""
    sesh.crate((-2.05, -1.3, 0.02), (0.9, 0.8, 0.7), 12, M, rnd, "coil")
    sesh.crate((-2.2, 0.1, 0.02), (0.95, 0.85, 0.8), -8, M, rnd, "bell")
    sesh.crate((2.1, -0.3, 0.02), (1.0, 0.85, 0.65), 9, M, rnd, "jars")
    sesh.crate((2.15, 1.0, 0.02), (0.9, 0.8, 0.9), -14, M, rnd)
    for (x, y, z), r, turn, m in (((-1.75, -2.6, 0.05), 0.5, 20, "cush_a"), ((1.8, -2.1, 0.05), 0.5, -15, "cush_b"),
                                  ((1.5, -2.7, 0.3), 0.42, 50, "cush_c"), ((0.0, sesh.FIGURE_Y + 0.15, 0.03), 0.6, 0, "cush_c")):
        sesh.cushion((x, y, z), r, turn, M[m], M)
    B.box((0, -1.6, 0.03), (2.6, 6.0, 0.03), M["rug"])
    for sx in (-1, 1):
        B.box((sx * 1.15, -1.6, 0.036), (0.12, 6.0, 0.03), M["rug_pale"])
    # the lantern, on a crook stepped by the gunwale at the viewer's right
    foot = hull_at(1, 0.55, -2.4, 0.1)
    sesh.crook(foot, foot + Vector((-0.25, 0.0, 2.75)), M["staff"], M["horn"], M["brass"], -1.0)
    sesh.lantern((foot.x - 0.75, -2.4, 2.45), 3.2, M, 1, 170.0)
    rod(foot + Vector((-0.2, 0, 2.6)), (foot.x - 0.75, -2.4, 3.2), 0.02, M["iron"], 6)
    sesh.lantern((-2.5, 2.6, 2.5), 3.3, M, 4, 120.0, 0.17)
    rod((-2.5, 2.6, 3.3), hull_at(-1, 1.0, 2.9), 0.025, M["pole"], 6)
    # wake lines, coiled on the thwart's end
    for side in (-1, 1):
        at = hull_at(side, 0.85, -0.2, 0.2)
        for i in range(6):
            B.torus((at.x - side * 0.02 * i, at.y - 0.03 * i, at.z - 0.3 - 0.01 * i), 0.3 - 0.006 * i, 0.03, M["line"],
                    rot=(R(90), 0, R(side * (24 + 3 * (i % 3)))))
    for side, y, length in ((-1, -3.4, 0.8), (-1, -1.9, 1.0), (1, -1.0, 0.9), (1, 1.8, 0.8), (-1, 1.2, 0.7), (-1, 4.2, 0.9),
                            (1, 4.6, 0.8)):
        kelp(M, hull_at(side, 1.0, y, 0.16), length, 0.1, rnd)


def skiff_field(M):
    """The field that holds the riders' air: the canoe has no cabin and no wall, only a dome of the
    field over the riders' place, from gunwale to gunwale across the keel and no further, like the
    canopy of a one-seat craft. The eye is inside it, so it is seen as a faint sheen over the well,
    its after end coming down across the keel before the masts and the ice, which lie outside it;
    its ribs of light are a hoop there, a hoop by the rider and a ridge along the top between them."""
    centre, semi = Vector((0, -5.4, 1.1)), (BEAM + 0.25, 6.0, 3.5)
    sesh.of_field(B.ball(centre, 1.0, sesh.field_mat(1.3), scale=semi, segs=64, name="field"))

    def over(x, y, sink):
        """A place on the dome over (x, y) of the well, `sink` inside it."""
        k = max(0.0, 1 - (x / semi[0]) ** 2 - ((y - centre.y) / semi[1]) ** 2)
        return Vector((x, y, centre.z + semi[2] * math.sqrt(k) - sink))

    for y in (-0.5, -3.3):
        half = semi[0] * math.sqrt(1 - ((y - centre.y) / semi[1]) ** 2)
        sesh.of_field(B.tube([over(half * math.cos(R(a)), y, 0.03) for a in range(0, 181, 5)], 0.009, M["field_rib"]), True)
    sesh.of_field(B.tube([over(0.0, centre.y + semi[1] * math.sin(R(a)), 0.03) for a in range(-80, 56, 5)], 0.009,
                         M["field_rib"]), True)


def skiff_well():
    rnd = random.Random(41)
    M = skiff_mats()
    skiff_hull(M, rnd)
    skiff_rig(M, rnd)
    skiff_floats(M, rnd)
    skiff_ice(M, rnd)
    skiff_load(M, rnd)
    sesh.drum(M, rnd)
    skiff_field(M)
    B.world(pal("dust", 1), 0.55, dust=pal("dust", 5), dust2=pal("dust", 8), scale=1.6, stars=5.0, seed=17.0)
    # as in the tent: a lantern's warm light from before at the viewer's right, a cold light from
    # behind at the left, a glow from over the head, low fills from before
    lights((0, sesh.FIGURE_Y, 1.6), (((3.4, -6.6, 3.3), 800, pal("glow", 21), 1.6), ((-3.6, 0.6, 3.4), 1500, pal("ice", 11), 1.5),
                                     ((-2.2, -8.4, 2.4), 110, pal("ice", 13), 4.0), ((0.6, 0.6, 5.2), 260, pal("ice", 12), 1.5),
                                     ((1.5, -7.8, 0.8), 45, pal("paint", 13), 3.0)))
    eye()


def sesh_ship():
    return staged(skiff_well, sesh.rider)


SCENES = {"vellid_ship": vellid_ship, "orrow_ship": orrow_ship, "sesh_ship": sesh_ship}
