"""The ark's bridge as a room to walk about, built in code.

rooms.py renders its scene (SCENES, below), `bridge_room`, pictures.py packs it, and

    python3 tools/bridge_room.py .          # writes rooms/bridge.json
    python3 tools/bridge_room.py --check .  # exits 1 if it is not what this would write, or scripts/bridge.lua differs

makes the room's set file from the same measures, with no Blender: everything of the room that is walked on, pointed at or stood behind is given here once, in the room's own measure (a unit is about 0.75 of
a metre: x to the right, y away from the eye, z up; the Warden's desk stands at the middle), and `seen` says where
the camera puts it. Move a thing here and its picture, its area, its place to stand and what it hides move together.

The room is made for people, 2.45 units tall. The Warden walks about it as the pilot does (scripts/bridge.lua), so its
desk (warden.py's, brought down to a person's height) is scenery like the rest, to stand behind. WARDEN is the costume
it wears, which tools/warden_body makes in this room's camera and light. The player chooses one of three pilots
(PILOTS, the suits of pilot.json) as a game is begun, and the room's pilot wears it; bridge_pilots.py renders them with
this room's camera and light and bridge_pilot_sheets.py packs them.
"""
import hashlib
import json
import math
import os
import random
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import warden as warden_figure  # noqa: E402  (its tables; Blender is asked for only as it builds)

R = math.radians
WIDTH, HEIGHT = 1920, 1080

# ---------------------------------------------------------------------------------------------
# The camera, and where it puts things

EYE = (0.0, -22.0, 9.0)
DOWN = 17.0  # degrees the eye looks down
LENS = 52.0
FOCUS = WIDTH * LENS / 36.0


def seen(x, y, z=0.0):
    """Where a place of the bridge is in the picture, in its pixels (which are the room's units)."""
    c, s = math.cos(R(DOWN)), math.sin(R(DOWN))
    dx, dy, dz = x - EYE[0], y - EYE[1], z - EYE[2]
    deep = dy * c - dz * s
    return (WIDTH / 2 + FOCUS * dx / deep, HEIGHT / 2 - FOCUS * (dy * s + dz * c) / deep)


def unit(y):
    """How many pixels one unit across takes on the floor at `y`."""
    return seen(1.0, y)[0] - seen(0.0, y)[0]


def at(x, y, z=0.0):
    px, py = seen(x, y, z)
    return [int(round(px)), int(round(py))]


def box_of(points):
    """The box about places of the bridge, in the picture."""
    p = [seen(*q) for q in points]
    x0, y0 = min(a for a, _ in p), min(b for _, b in p)
    x1, y1 = max(a for a, _ in p), max(b for _, b in p)
    return [int(round(x0)), int(round(y0)), int(round(x1 - x0)), int(round(y1 - y0))]


def hull(points):
    """The outline round places of the bridge, in the picture (the smallest with no dent)."""
    p = sorted(set(tuple(at(*q)) for q in points))

    def half(run):
        out = []
        for c in run:
            while len(out) > 1 and ((out[-1][0] - out[-2][0]) * (c[1] - out[-2][1])
                                    - (out[-1][1] - out[-2][1]) * (c[0] - out[-2][0])) <= 0:
                out.pop()
            out.append(c)
        return out[:-1]
    return [list(q) for q in half(p) + half(p[::-1])]


def solid_box(x, y, z, w, d, h):
    """The eight corners of an upright box: its middle on the floor, its foot's height, its sizes."""
    return [(x + sx * w / 2, y + sy * d / 2, z + k * h) for sx in (-1, 1) for sy in (-1, 1) for k in (0, 1)]


# ---------------------------------------------------------------------------------------------
# The bridge's measures

BACK = 9.0            # the window's wall
BULKHEAD = 4.0        # the two bulkheads that stand forward of it, left and right
BULKHEAD_IN = 6.1     # where they begin, each side of the middle
HATCH = dict(x=-7.55, w=1.7, h=2.95)
PANEL = dict(x=7.5, w=1.7, z=0.9, h=1.7)       # a closed panel in the right bulkhead: the automatons' work place
CONSOLE = dict(x=4.45, y=6.7, w=2.5)           # a watch console, one each side
SEATS = (3.95, 4.98)                           # its two seats, each side
SEAT_Y = 4.95
TABLE = dict(x=4.45, y=-1.7, r=0.95, z=1.12)   # the chart desk
CASE = dict(x=-4.75, y=-2.1, w=1.36, d=0.8, h=0.74)  # the garden seed
PLANTER = dict(x=-6.12, y=3.42, r=0.36)         # what grows in the light by the hatch
POTS = ((-5.35, 3.62, 0.24, 0.4), (-2.82, 8.42, 0.33, 0.55), (2.86, 8.42, 0.36, 0.62),   # and more of it on the floor: by the
        (-6.05, -4.05, 0.3, 0.5), (6.4, -3.35, 0.38, 0.66))                              # window, and near the eye (x, y, r, h)
CRATES = dict(x=7.12, y=0.35, w=1.5, d=1.15, h=0.95)  # the cargo by the right wall: the larger of the stack
MENDING = dict(x=-1.9, y=5.6, w=1.9, d=0.66)    # the cloth of things to mend, back between the watch consoles
BIN = dict(w=0.62, d=0.5, h=0.53)               # the low cases a part is fetched from and set down on
BINS = ((2.5, 5.6), (6.35, 2.5))                # one between the consoles, one before the closed panel
PAINTING = dict(x=7.45, z=4.55, w=1.9, h=1.25)  # Harbour's world, on the right bulkhead
BOTTLE = dict(x=-0.99, y=-0.4)                  # the ship in a bottle, on the desk's left wing
SILL = 1.35
WINDOW_TOP = 5.6
MULLIONS = (2.9, 6.3)
NEAR = -4.55          # the nearest and the farthest the pilot walks: the scale's two ends
FAR = 8.1

# Who the view out of the window is drawn for: the eyes of one who stands at the near end of the floor, in the middle.
# And where on the glass Harbour's sun is for them (across, up); its world falls where the game has it from there.
STOOD = (0.0, -4.5, 2.25)
SUN_SEEN = (-4.6, 2.9)

# What the game shows in the window (`windows` of the set file): how many degrees across and from top to bottom, the way its
# middle looks up from level, for the eyes at STOOD; and where on the ark they are, in units from her middle, to her right,
# ahead and up: in her bow, behind the bridge's own glass. She is turned so that her sun and her world are ahead of her
# (bodies.py, ARK_LIES), so the window looks straight along her.
OUTSIDE = dict(wide=55, high=18, up=5)
ABOARD = (0, 15000, 0)

TALL = 2.45           # a person's height, the pilot's and the Warden's
# The desk of warden.py brought down to that height: its figure's cap's top (3.44 there) at a person's, its back edge
# (0.98 there) at a standing desk's height.
DESK_TOP = 1.3
STEWARD = (TALL + 0.05 - DESK_TOP) / (3.44 - 0.98)
STEWARD_UP = DESK_TOP - 0.98 * STEWARD
DESK_SIZE = (2.5, 0.8)
DESK_Y = -0.36        # the desk's middle

DESK = (-1.8, -0.55)  # where the pilot stands to talk to the Warden at its desk

# The places the Warden goes round between, and the way it faces at each: behind its desk, at the window, over the seed
# case, by the hatch. None is where the pilot stands to look at a thing.
ROUNDS = (("desk", (0.0, 0.62), "s"), ("window", (1.5, 7.5), "n"), ("seed", (-5.15, -0.75), "s"), ("hatch", (-6.85, 1.75), "n"))

# The automatons (tools/automaton_frames.py makes their costumes): the fitter, who works at the closed panel, and the
# places the porter carries a part between, before each of the low cases, with the way it faces there.
AUTOMATON_SPEED = 104         # what their walk is timed for
FITTER = ((7.72, 3.1), "nw")
PORTER = (("spares", (BINS[0][0] - 0.65, BINS[0][1]), "e"), ("panel", (BINS[1][0] - 0.65, BINS[1][1]), "e"))

BY_HATCH = (HATCH["x"], 3.3)  # where the pilot comes in

# The floor, and what stands on it: an outline and its holes (feet are kept a little off things).
FLOOR = [(-5.35, NEAR), (5.35, NEAR), (6.3, -1.5), (6.12, -0.5), (6.12, 1.2), (7.35, 1.3),
         (8.0, 3.45), (6.0, 3.45), (6.0, 4.1), (3.1, 4.1), (3.1, FAR), (-3.1, FAR),
         (-3.1, 4.1), (-5.5, 4.1), (-5.5, 2.95), (-6.7, 2.95), (-6.7, 3.45), (-8.35, 3.45), (-6.5, -1.5)]
DESK_HOLE = [(-1.5, -1.0), (1.5, -1.0), (1.5, 0.3), (-1.5, 0.3)]
TABLE_HOLE = [(TABLE["x"] + 1.12 * math.cos(R(a)), TABLE["y"] + 1.05 * math.sin(R(a))) for a in range(0, 360, 45)]
CASE_HOLE = [(CASE["x"] + sx * (CASE["w"] / 2 + 0.2), CASE["y"] + sy * (CASE["d"] / 2 + 0.2))
             for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]

MENDING_HOLE = [(MENDING["x"] + sx * (MENDING["w"] / 2 + 0.15), MENDING["y"] + sy * (MENDING["d"] / 2 + 0.12))
                for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
BIN_HOLES = [[(x + sx * (BIN["w"] / 2 + 0.06), y + sy * (BIN["d"] / 2 + 0.1)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
             for x, y in BINS]

# ---------------------------------------------------------------------------------------------
# The Warden: the costume it wears (tools/warden_body), and the speed its walk is timed for

WARDEN = "bridge_warden"
WARDEN_SPEED = 167

# ---------------------------------------------------------------------------------------------
# The pilots the player chooses among (the first is worn where none is chosen), and the frame each is rendered in
# (bridge_pilot_sheets.py keeps the middle 210 of its 300 across in the sprites, the feet at 105)

PILOTS = ("bridge_pilot_1", "bridge_pilot_2", "bridge_pilot_3")
PILOT_BOX = (300, 450)
PILOT_FEET = (150, 385)
PILOT_SPEED = 290      # what their walks are timed for (tools/pilot_frames.py)

# ---------------------------------------------------------------------------------------------
# What lies outside: Harbour's sun and world as the game has them from where the ark lies

def _dot(a, b):
    return sum(p * q for p, q in zip(a, b))


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _unit(a):
    n = math.sqrt(_dot(a, a))
    return tuple(p / n for p in a)


def _sum(weights, axes):
    return tuple(sum(w * a[i] for w, a in zip(weights, axes)) for i in range(3))


def _axes_of(axis, turned, level):
    """A body's own axes (x, y, z) in the fight's, as the game sets them (scenery_facing): +y the way `axis` is seen,
    +z toward the arriving ship, then turned about +y (65536 to a turn). `level` is that ship's right, up and back."""
    y = _unit(_sum(axis, level))
    z = _unit(_sum((1, -_dot(level[2], y)), (level[2], y)))
    x, a = _cross(y, z), turned / 65536 * 2 * math.pi
    return _sum((math.cos(a), -math.sin(a)), (x, z)), y, _sum((math.cos(a), math.sin(a)), (z, x))


def harbour_from_the_ark():
    """Harbour's sun and world by the cockpit's own numbers (content/cockpit.json), in the ark's axes: x to her right, y
    to her bow, z up. The way to each, how large each is seen (the sine of half its width; the sun's with its corona),
    the way the world's light comes from and the world's own axes."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "content", "cockpit.json"), encoding="utf-8") as f:
        scenery = json.load(f)["scenery"]
    number = 2166136261                                  # (the system's direction: campaign::scenery_direction)
    for letter in b"harbour":
        number = ((number ^ letter) * 16777619) & 0xFFFFFFFF
    ahead = _unit(scenery["directions"][number % len(scenery["directions"])])
    right = _unit(_cross(ahead, (0, 0, 1)))
    level = (right, _cross(right, ahead), tuple(-v for v in ahead))
    off = R(scenery["sun"]["offsets"].get("harbour", scenery["sun"]["offset_degrees"]))
    side = _unit(_sum(scenery["world"]["sun_side"], level[:2]))
    world, ark = scenery["models"]["places"]["harbour"], scenery["second"]["places"]["harbour"]
    left, up, bow = _axes_of(ark["axis"], ark["turned"], level)

    def hers(way):
        return (-_dot(way, left), _dot(way, bow), _dot(way, up))
    # (The two are so far off that the way to each is the same from her as from the tug as it arrives.)
    far = scenery["bodies"]["world_distance"]
    return dict(sun=hers(_sum((math.cos(off), math.sin(off)), (ahead, side))), world=hers(ahead),
                sun_size=scenery["sun"]["body_radius"] / far, world_size=scenery["world"]["body_radius"] / far,
                light=hers(_unit(_sum(world["light"], level))),
                axes=[hers(a) for a in _axes_of(world["axis"], world.get("turned", 0), level)])


def turned_to_the_window(sky, back=BACK, stood=STOOD, sun_seen=SUN_SEEN):
    """`sky` with its ways in the room's axes, and how the window has to be turned from the ark's bow for its sun to be
    at `sun_seen`: (degrees to her right, degrees up). Her decks stay level across the glass."""
    want = _unit((sun_seen[0] - stood[0], back - stood[1], sun_seen[1] - stood[2]))
    heading = pitch = 0.0

    def seen_by(way):
        c, s = math.cos(heading), math.sin(heading)
        x, y, z = way[0] * c - way[1] * s, way[0] * s + way[1] * c, way[2]
        c, s = math.cos(pitch), math.sin(pitch)
        return (x, y * c + z * s, z * c - y * s)
    for _ in range(60):
        got = seen_by(sky["sun"])
        heading += math.atan2(got[0], got[1]) - math.atan2(want[0], want[1])
        got = seen_by(sky["sun"])
        pitch += math.atan2(got[2], got[1]) - math.atan2(want[2], want[1])
    out = dict(sky, sun=seen_by(sky["sun"]), world=seen_by(sky["world"]), light=seen_by(sky["light"]),
               axes=[seen_by(a) for a in sky["axes"]])
    return out, (math.degrees(heading), math.degrees(pitch))


def on_the_glass(way, back=BACK, stood=STOOD):
    """Where on the window (across, up) one at `stood` sees what lies that way."""
    k = (back - stood[1]) / way[1]
    return stood[0] + way[0] * k, stood[2] + way[2] * k


# ---------------------------------------------------------------------------------------------
# The files

def pane_window(ident, corners, **more):
    """A window of a set file and the box its mask is as large as: `corners` are the pane's, from the top left round by
    the right, and `more` its other keys."""
    corners = [at(*c) for c in corners]
    xs, ys = zip(*corners)
    return dict({"id": ident, "corners": corners}, **more), (min(xs), min(ys), max(xs), max(ys))


def ark_window():
    """The bridge's window, as pane_window() gives it."""
    far = BACK - STOOD[1]
    x = far * math.tan(R(OUTSIDE["wide"] / 2))
    low, high = (STOOD[2] + far * math.tan(R(OUTSIDE["up"] + s * OUTSIDE["high"] / 2)) for s in (-1, 1))
    return pane_window("ahead", [(-x, BACK, high), (x, BACK, high), (x, BACK, low), (-x, BACK, low)], glass="bridge_glass",
                       on="sys.second", system="Harbour", eye=list(ABOARD), faces=[0, OUTSIDE["up"]],
                       wide=OUTSIDE["wide"], high=OUTSIDE["high"])


def write_glass(path, cover, box):
    """The mask of a window's glass: `cover`, how much of each pixel of the room's picture is glass (0 to 1), in its box."""
    import numpy as np
    from PIL import Image
    x0, y0, x1, y1 = box
    mask = np.zeros((y1 - y0, x1 - x0), dtype=np.uint8)
    x, y = max(x0, 0), max(y0, 0)
    part = cover[y:min(y1, HEIGHT), x:min(x1, WIDTH)]
    mask[y - y0:y - y0 + part.shape[0], x - x0:x - x0 + part.shape[1]] = np.round(np.clip(part, 0, 1) * 255)
    Image.fromarray(mask, "L").save(path, optimize=True)


DESK_LINE = at(0, DESK_Y)[1]  # who stands nearer than this is before the desk


# Dust in the sun's light (content/particles.json): in the shaft from the middle of the window to the light it
# throws on the floor, in the picture's units, before everything in the room.
DUST = {"id": "sunlight", "effect": "bridge_dust", "at": [0, 0],
        "area": {"poly": [[760, 400], [1040, 400], [1420, 1040], [1040, 1040]]}}


def set_file():
    left, right = -1, 1
    window = [(-MULLIONS[1], BACK, SILL + 0.3), (MULLIONS[1], BACK, SILL + 0.3), (-MULLIONS[1], BACK, WINDOW_TOP), (MULLIONS[1], BACK, WINDOW_TOP)]

    def seats(side):
        x = side * sum(SEATS) / 2
        return box_of(solid_box(x, SEAT_Y, 0.0, 2.0, 0.9, 2.05))

    def spot(ident, name, area, stand, facing, **more):
        out = {"id": ident, "name": name, "area": {"box": area}, "walk_to": at(*stand), "facing": facing}
        out.update(more)
        return out

    objects = [
        spot("window", "The window", box_of(window), (-2.45, 7.6), "n", layer=-1),
        spot("hatch", "The hatch to the airlock", box_of(solid_box(HATCH["x"], BULKHEAD, 0, HATCH["w"], 0, HATCH["h"])),
             (HATCH["x"], 3.4), "n"),
        spot("seats_left", "Empty seats", seats(left), (-3.0, 4.0), "w"),
        spot("seats_right", "Empty seats", seats(right), (3.0, 4.0), "e"),
        spot("chart", "The chart desk", box_of(solid_box(TABLE["x"], TABLE["y"], 0.2, 2 * TABLE["r"], 2 * TABLE["r"], 1.05)),
             (3.22, -2.55), "e"),
        spot("seed", "A case of garden seed", box_of(solid_box(CASE["x"], CASE["y"], 0, CASE["w"], CASE["d"], 1.1)),
             (-3.72, -2.65), "w"),
        spot("bottle", "A ship in a bottle", box_of(solid_box(BOTTLE["x"], BOTTLE["y"], DESK_TOP - 0.2, 0.56, 0.2, 0.32)), DESK, "e"),
        spot("painting", "A painting of Harbour",
             box_of(solid_box(PAINTING["x"], BULKHEAD - 0.25, PAINTING["z"] - PAINTING["h"] / 2, PAINTING["w"], 0, PAINTING["h"])),
             (4.35, 2.7), "e"),
        spot("plants", "Plants from Harbour", box_of(solid_box(PLANTER["x"], PLANTER["y"], 0, 0.9, 0.5, 1.75)), (-5.3, 2.8), "w"),
        spot("cargo", "Cargo containers", box_of(solid_box(CRATES["x"], CRATES["y"], 0, CRATES["w"], CRATES["d"], 1.65)), (6.1, -1.75), "n"),
        spot("mending", "Things to mend", box_of(solid_box(MENDING["x"], MENDING["y"], 0, MENDING["w"], MENDING["d"], 0.4)),
             (-0.7, 5.5), "w"),
    ]
    # What stands before those who walk: the chart desk (its top, its column with the struts, its foot: an outline round all
    # three would take in bare floor), the case and the Warden's desk. A thing hides who is farther than its middle.
    def round_of(r, z, lean=0.0):
        c, s = math.cos(R(lean)), math.sin(R(lean))
        return [(TABLE["x"] + r * math.cos(R(a)), TABLE["y"] + r * math.sin(R(a)) * c, z + r * math.sin(R(a)) * s) for a in range(0, 360, 20)]

    top = hull(round_of(1.135 * TABLE["r"], TABLE["z"] - 0.15, 13) + round_of(1.135 * TABLE["r"], TABLE["z"] + 0.09, 13))
    column = hull(round_of(0.44, 0.1) + round_of(0.62, 0.72))
    foot = hull(round_of(0.86, 0.0) + round_of(0.86, 0.12))
    case = hull(solid_box(CASE["x"], CASE["y"], 0, CASE["w"] + 0.18, CASE["d"] + 0.16, 0.14)
                + solid_box(CASE["x"], CASE["y"], 0.14, CASE["w"] + 0.02, CASE["d"] + 0.08, CASE["h"]))
    handle = hull(solid_box(CASE["x"], CASE["y"], CASE["h"], 0.44, 0.06, 0.29))
    pot = hull(solid_box(PLANTER["x"], PLANTER["y"], 0, 0.72, 0.5, 0.6) + solid_box(PLANTER["x"], PLANTER["y"], 1.0, 0.8, 0.3, 0.6))
    crates = hull(solid_box(CRATES["x"], CRATES["y"], 0, CRATES["w"], CRATES["d"], CRATES["h"]))
    upper = hull(solid_box(CRATES["x"] + 0.14, CRATES["y"] + 0.05, CRATES["h"], 1.02, 0.84, 0.66))
    pump = hull(solid_box(MENDING["x"] - 0.45, MENDING["y"] + 0.05, 0, 0.66, 0.4, 0.44))
    desk = hull(solid_box(0, DESK_Y, 0, DESK_SIZE[0] + 0.04, DESK_SIZE[1], DESK_TOP - 0.18))
    board = hull(solid_box(0, DESK_Y + 0.14, DESK_TOP - 0.24, 1.46, 0.06, 0.24))
    pots = [(at(0, y)[1], (hull(solid_box(x, y, 0, 2 * r + 0.04, r, h) + solid_box(x, y, h + 0.3, 2 * r + 0.12, 0.2, 0.35)),))
            for x, y, r, h in POTS]
    # (A case hides who is farther than its far side: the porter and its part are before it.)
    cases = [(at(0, y + BIN["d"] / 2)[1], (hull(solid_box(x, y, 0, BIN["w"], BIN["d"], BIN["h"])),)) for x, y in BINS]
    walk_behinds = [{"poly": p, "baseline": line} for line, polys in
                    ((DESK_LINE, (desk, board)), (at(0, TABLE["y"])[1], (top, column, foot)), (at(0, CASE["y"])[1], (case, handle)),
                     (at(0, PLANTER["y"])[1], (pot,)), (at(0, CRATES["y"])[1], (crates, upper)), (at(0, MENDING["y"])[1], (pump,)), *pots, *cases)
                    for p in polys]
    far, near = seen(0, FAR)[1], seen(0, NEAR)[1]
    return {
        "format": 5, "made_by": "tools/bridge_room.py", "made_print": NO_PRINT, "space": [WIDTH, HEIGHT], "backdrop": "bridge_room", "outline": False, "seed": 5, "windows": [ark_window()[0]], "emitters": [DUST], "objects": objects,
        "entries": [{"id": name, "at": at(*BY_HATCH), "facing": "s"} for name in ("hatch", "walked")],
        "walkable": [{"outline": [at(*p) for p in FLOOR],
                      "holes": [[at(*p) for p in h] for h in (DESK_HOLE, TABLE_HOLE, CASE_HOLE, MENDING_HOLE, *BIN_HOLES)]}],
        "walk_behinds": walk_behinds,
        "scale": {"far": [int(round(far)), int(round(100 * unit(FAR) / unit(NEAR)))], "near": [int(round(near)), 100]},
        "actors": [{"id": "pilot", "costume": PILOTS[0], "at": at(*BY_HATCH), "facing": "s", "speed": PILOT_SPEED,
                    "player": True, "pilot": True},
                   {"id": "warden", "name": "The Warden", "costume": WARDEN, "at": at(*ROUNDS[0][1]), "facing": ROUNDS[0][2],
                    "speed": WARDEN_SPEED},
                   # (The part before the porter, whose hands are drawn over it. None of these has a name: not pointed at.)
                   {"id": "part", "costume": "automaton_part", "at": at(*PORTER[0][1]), "facing": PORTER[0][2]},
                   {"id": "porter", "costume": "automaton_porter", "at": at(*PORTER[0][1]), "facing": PORTER[0][2],
                    "speed": AUTOMATON_SPEED},
                   {"id": "fitter", "costume": "automaton_fitter", "at": at(*FITTER[0]), "facing": "n", "speed": AUTOMATON_SPEED}],
    }


def text(value, depth=0):
    """JSON with one short thing to a line."""
    flat = json.dumps(value)
    if len(flat) + 2 * depth <= 118 or not isinstance(value, (dict, list)):
        return flat
    pad = "  " * (depth + 1)
    if isinstance(value, dict):
        inside = ["%s%s: %s" % (pad, json.dumps(k), text(v, depth + 1)) for k, v in value.items()]
        return "{\n" + ",\n".join(inside) + "\n" + "  " * depth + "}"
    return "[\n" + ",\n".join(pad + text(v, depth + 1) for v in value) + "\n" + "  " * depth + "]"


FILES = {"rooms/bridge.json": set_file}

# The place of the fingerprint as it is worked out (see "made_print" in docs/modding/schemas/room.schema.json).
NO_PRINT = "0" * 64


def fingerprint(written):
    return hashlib.sha256(written.replace("\r\n", "\n").encode("utf-8")).hexdigest()


def stamped(written):
    """`written`, which holds NO_PRINT, with its own fingerprint there."""
    return written.replace(NO_PRINT, fingerprint(written), 1)


def version_of(written):
    """Which version of a generated set file `written` is."""
    made = json.loads(written).get("made_print")
    return made if isinstance(made, str) else fingerprint(written)


def improved(have):
    """Why the file holding `have` is a person's and not to be written over, or None."""
    try:
        doc = json.loads(have)
        if "improved_from" in doc:
            return "it is marked as an improved version of what %s wrote" % doc["improved_from"]
        made = doc.get("made_print")
    except (ValueError, TypeError, AttributeError):
        return "it cannot be read as JSON, so somebody has been changing it"
    if isinstance(made, str) and fingerprint(have.replace(made, NO_PRINT, 1)) != made:
        return "it was changed by hand since it was made"
    return None


def differences(was, now):
    """What differs between two versions of a set file, as sentences ("": nothing)."""
    def things(doc):
        return {("the entry " if name == "entries" else "") + one.get("id", ""): one
                for name in ("objects", "actors", "entries") for one in doc.get(name, [])}

    def listed(names):
        return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]

    was, now = json.loads(was), json.loads(now)
    before, after = things(was), things(now)
    other = set(was) | set(now)
    other -= {"objects", "actors", "entries", "made_by", "made_print", "improved_from", "base_print"}
    out = ""
    for told, names in (("Changed", [i for i in after if i in before and before[i] != after[i]]),
                        ("Added", [i for i in after if i not in before]),
                        ("Taken away", [i for i in before if i not in after]),
                        ("The room's own values that changed", [k for k in other if was.get(k) != now.get(k)])):
        if names:
            out += " %s: %s." % (told, listed(sorted(names)))
    return out


def moved_on(name, path, have, want):
    """What to tell where the file is a person's and what is made now is not the version they started from."""
    try:
        doc = json.loads(have)
        origin = doc.get("base_print") if "improved_from" in doc else doc.get("made_print")
    except (ValueError, TypeError, AttributeError):
        return None
    if not isinstance(origin, str) or version_of(want) == origin:
        return None
    what = " The version you started from was not kept, so which objects changed cannot be told."
    if os.path.exists(path + ".base"):
        with open(path + ".base", encoding="utf-8") as f:
            base = f.read()
        if version_of(base) == origin:
            what = differences(base, want)
            if not what:
                return None
    return ("Warning: %s is your own version, and what tools/bridge_room.py makes has changed since you started from it.%s "
            "Nothing is merged by itself: the studio's command room.merge takes what you did not change, or copy what "
            "you want by hand and then run room.seen_new." % (name, what))


# ---------------------------------------------------------------------------------------------
# Everything below is run by Blender.

def _materials():
    import blend as B
    from blend import pal
    return dict(
        wall=B.mat("wall", pal("warden", 5), 0.6, 0.4, bump=0.2, bscale=20, grain=0.35),
        wall_low=B.mat("wall_low", pal("warden", 3), 0.65, 0.35, bump=0.2, bscale=20, wear=pal("steel", 6), wscale=3.0,
                       wamount=0.66, grain=0.3),
        trim=B.mat("trim", pal("steel", 9), 0.4, 0.8, grain=0.2),
        dark=B.mat("dark", pal("warden", 2), 0.7),
        black=B.mat("black", pal("grey", 1), 0.8),
        floor=B.mat("floor", pal("steel", 5), 0.55, 0.45, bump=0.25, bscale=40, wear=pal("steel", 7), wscale=1.1,
                    wamount=0.6, grain=0.3),
        brass=B.mat("brass", pal("paint", 11), 0.36, 0.9, bump=0.1, bscale=50, wear=pal("paint", 6), wscale=7, wamount=0.6,
                    grain=0.2),
        line=B.mat("line", pal("glow", 21), 0.7, wear=pal("steel", 5), wscale=4.0, wamount=0.5, grain=0.3),
        board=B.mat("station_board", pal("grey", 2), 0.45, 0.3, bump=0.1, bscale=50, grain=0.2),
        seat=B.mat("station_seat", pal("warden", 4), 0.85, bump=0.4, bscale=40, wear=pal("warden", 6), wscale=4.0,
                   wamount=0.62, grain=0.3),
    )


def _console(side, M):
    """A watch console for two before the window: its board slopes to the seats, a glass along its top still runs."""
    import blend as B
    from blend import pal
    x, y, w = side * CONSOLE["x"], CONSOLE["y"], CONSOLE["w"]
    B.box((x, y, 0.45), (w, 1.0, 0.9), M["wall"], 0.08)
    B.box((x, y - 0.52, 0.42), (w - 0.4, 0.04, 0.5), M["dark"], 0.02)
    B.box((x, y, 0.07), (w + 0.16, 1.14, 0.14), M["dark"], 0.03)
    tilt = (R(28), 0, 0)
    B.box((x, y - 0.25, 1.0), (w + 0.1, 1.0, 0.1), M["wall"], 0.03, rot=tilt)
    B.box((x, y - 0.27, 1.045), (w - 0.1, 0.84, 0.03), M["board"], 0.01, rot=tilt)
    B.box((x, y + 0.02, 1.2), (w - 0.3, 0.2, 0.04), B.glow("desk", pal("signal", 7), 1.1), rot=tilt)
    c, s = math.cos(R(28)), math.sin(R(28))
    for row in range(2):
        for i in range(12):
            d = 0.34 + row * 0.2
            live = (i * 3 + row * 5 + (side > 0)) % 7 == 0
            col = pal("go", 4) if (i + row) % 3 == 0 else pal("signal", 10)
            B.box((x - (w - 0.4) / 2 + i * (w - 0.4) / 11, y + 0.02 - d * c, 1.21 - d * s), (0.12, 0.12, 0.04),
                  B.glow("skey", col, 3.0 if live else 0.12), 0.01, rot=tilt)
    B.lamp((x, y - 0.8, 1.7), 26, pal("warden", 13), radius=0.3)
    for k, sx in enumerate(SEATS):
        _seat(side * sx, side * R(10 + 13 * k), M)


def _seat(x, turn, M):
    import blend as B
    y = SEAT_Y + 0.1
    B.cyl((x, y, 0.3), 0.07, 0.6, M["trim"], verts=16)
    B.cyl((x, y, 0.04), 0.32, 0.06, M["dark"], verts=24, bevel=0.02)
    B.box((x, y, 0.66), (0.76, 0.76, 0.16), M["seat"], 0.07, rot=(0, 0, turn))
    bx, by = x + 0.34 * math.sin(turn), y - 0.34 * math.cos(turn)
    B.box((bx, by, 1.2), (0.7, 0.14, 1.05), M["seat"], 0.07, rot=(R(-7), 0, turn))
    B.box((bx, by - 0.01, 1.86), (0.44, 0.16, 0.28), M["seat"], 0.07, rot=(R(-7), 0, turn))
    for s in (-1, 1):                                    # the belts, buckled over nobody
        B.box((bx + s * 0.17 * math.cos(turn), by - 0.08 + s * 0.17 * math.sin(turn), 1.22), (0.07, 0.03, 0.95), M["black"],
              0.01, rot=(R(-7), 0, turn))
        ax, ay = x + s * 0.4 * math.cos(turn), y + s * 0.4 * math.sin(turn)
        B.box((ax, ay, 0.9), (0.08, 0.56, 0.07), M["trim"], 0.03, rot=(0, 0, turn))
        B.cyl((ax, ay, 0.78), 0.025, 0.2, M["dark"], verts=8)


def _hatch(M):
    """The way to the airlock: a round-cornered door in a heavy frame, a wheel on it, a lamp over it."""
    import blend as B
    from blend import pal
    x, w, h, y = HATCH["x"], HATCH["w"], HATCH["h"], BULKHEAD - 0.2
    door = B.mat("door", pal("steel", 7), 0.5, 0.5, bump=0.2, bscale=24, wear=pal("steel", 4), wscale=3.0, wamount=0.58, grain=0.3)
    B.box((x, y - 0.02, h / 2), (w + 0.5, 0.2, h + 0.3), M["trim"], 0.16)
    B.box((x, y - 0.1, h / 2), (w + 0.12, 0.12, h - 0.06), M["black"], 0.1)
    B.box((x, y - 0.14, h / 2), (w - 0.06, 0.14, h - 0.24), door, 0.14)
    for z in (0.62, h - 0.62):                           # its two stiffening bars, and the dogs that hold it
        B.box((x, y - 0.23, z), (w - 0.35, 0.08, 0.16), M["trim"], 0.03)
    for z in (0.45, 1.25, 2.05, 2.85):
        for s in (-1, 1):
            B.box((x + s * (w / 2 + 0.02), y - 0.21, z), (0.24, 0.1, 0.12), M["brass"], 0.03)
    B.torus((x, y - 0.36, 1.62), 0.36, 0.045, M["brass"], rot=(R(90), 0, 0))
    B.cyl((x, y - 0.3, 1.62), 0.09, 0.2, M["brass"], rot=(R(90), 0, 0), verts=20)
    for a in range(0, 180, 60):
        B.box((x, y - 0.36, 1.62), (0.7, 0.04, 0.05), M["brass"], 0.01, rot=(0, R(a + 15), 0))
    B.box((x, y - 0.06, h + 0.42), (0.7, 0.22, 0.26), M["dark"], 0.05)
    B.box((x, y - 0.18, h + 0.42), (0.5, 0.06, 0.12), B.glow("hatch_lamp", pal("go", 5), 4.0), 0.02)
    B.lamp((x, y - 0.7, h + 0.4), 24, pal("go", 6), radius=0.15)
    B.lamp((x + 0.3, y - 2.0, h + 1.0), 70, pal("glow", 26), radius=0.4)
    for i in range(9):                                   # the sill's band
        B.box((x - 0.88 + i * 0.22, y - 0.62, 0.012), (0.11, 0.34, 0.012), M["line"] if i % 2 == 0 else M["black"], rot=(0, 0, R(-30)))


def _panel(M):
    """The right bulkhead: a service panel, closed, with the pipes and the breakers it serves."""
    import blend as B
    from blend import pal
    x, y, z, w, h = PANEL["x"], BULKHEAD - 0.2, PANEL["z"], PANEL["w"], PANEL["h"]
    B.box((x, y - 0.02, z + h / 2), (w + 0.24, 0.1, h + 0.24), M["trim"], 0.05)
    B.box((x, y - 0.08, z + h / 2), (w, 0.08, h), M["wall_low"], 0.04)
    for sx in (-1, 1):
        for sz in (0, 1):
            B.cyl((x + sx * (w / 2 - 0.14), y - 0.14, z + 0.14 + sz * (h - 0.28)), 0.05, 0.05, M["brass"], rot=(R(90), 0, 0), verts=12)
    B.box((x, y - 0.15, z + h * 0.5), (0.5, 0.06, 0.09), M["brass"], 0.02)
    for i in range(5):
        B.box((x - 0.5 + i * 0.25, y - 0.1, z + h + 0.5), (0.15, 0.08, 0.2), M["dark"], 0.02)
        B.box((x - 0.5 + i * 0.25, y - 0.16, z + h + 0.46), (0.06, 0.06, 0.09),
              B.glow("breaker", pal("go", 5) if i in (0, 3) else pal("glow", 14), 2.5 if i in (0, 3) else 0.5), 0.01)
    for i, r in enumerate((0.09, 0.06, 0.06)):
        px = x - w / 2 - 0.42 - i * 0.2
        B.tube([(px, y - 0.12, 0.0), (px, y - 0.12, 2.0), (px, y - 0.12, 4.0), (px, y - 0.12, 7.0)], r, M["brass"] if i == 0 else M["trim"])
        for z2 in (0.7, 2.3, 3.7):
            B.cyl((px, y - 0.12, z2), r + 0.04, 0.09, M["dark"], verts=16)
    B.lamp((x - 0.3, y - 2.0, 4.3), 60, pal("glow", 26), radius=0.4)


def _chart_desk(M):
    """The chart desk: a round table, the Shoal's seven suns under its lit glass, forty marks round its rim."""
    import blend as B
    from blend import pal
    from mathutils import Matrix, Vector
    x, y, r, z = TABLE["x"], TABLE["y"], TABLE["r"], TABLE["z"]
    B.cyl((x, y, 0.06), 0.85, 0.12, M["dark"], verts=48, bevel=0.03)
    B.cyl((x, y, 0.5), 0.42, 0.9, M["wall"], verts=32, r2=0.3)
    for a in range(0, 360, 60):
        B.box((x + 0.5 * math.cos(R(a)), y + 0.5 * math.sin(R(a)), 0.42), (0.5, 0.07, 0.6), M["trim"], 0.02, rot=(0, R(38), R(a)))
    lean = Matrix.Rotation(R(13), 3, "X")

    def top(u, v, up=0.0):
        """A place of the table's top: across, toward the far rim, out of it."""
        return Vector((x, y, z)) + lean @ Vector((u, v, up))
    rot = (R(13), 0, 0)
    B.cyl(top(0, 0, -0.06), r * 1.12, 0.2, M["wall_low"], rot=rot, verts=64, bevel=0.04)
    B.torus(top(0, 0, 0.05), r * 1.08, 0.055, M["brass"], rot=rot)
    B.cyl(top(0, 0, 0.045), r * 1.02, 0.02, M["black"], rot=rot, verts=64)
    B.cyl(top(0, 0, 0.056), r * 0.86, 0.012, B.glow("chart_sea", pal("signal", 3), 0.8), rot=rot, verts=64)
    ring = B.glow("chart_ring", pal("signal", 8), 1.4)
    for k in (0.28, 0.55, 0.82):
        B.torus(top(0, 0, 0.064), r * k, 0.007, ring, rot=rot)
    for a in range(0, 180, 30):
        B.box(top(0, 0, 0.063), (r * 1.66, 0.008, 0.006), ring, rot=(lean @ Matrix.Rotation(R(a), 3, "Z")).to_euler())
    home = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "clusters", "1.json")
    with open(home, encoding="utf-8") as f:
        suns = [(s["name"], s["position"]) for s in json.load(f)["systems"]]
    mx = sum(p[0] for _, p in suns) / len(suns)
    my = sum(p[1] for _, p in suns) / len(suns)
    reach = max(math.hypot(p[0] - mx, p[1] - my) for _, p in suns)
    for name, p in suns:
        u, v = (p[0] - mx) / reach * r * 0.7, (p[1] - my) / reach * r * 0.7
        B.ball(top(u, v, 0.1), 0.06 if name == "Harbour" else 0.045,
               B.glow("chart_sun", pal("glow", 26) if name != "Harbour" else pal("go", 6), 5.0), segs=16)
        B.cyl(top(u, v, 0.075), 0.006, 0.05, ring, rot=rot, verts=6)
    for d in range(40):                                  # the days: forty marks, all still lit
        a = R(90 - d * 9)
        B.box(top(r * 0.94 * math.cos(a), r * 0.94 * math.sin(a), 0.062), (0.03, 0.1 if d % 5 else 0.15, 0.014),
              B.glow("day", pal("glow", 22), 3.0), rot=(lean @ Matrix.Rotation(a - R(90), 3, "Z")).to_euler())
    B.lamp(top(0, -0.1, 0.8), 16, pal("signal", 12), radius=0.4)


def _seed_case(M):
    """The garden seed: a sealed chest as the hold's own picture of one (icons.py), larger, a long window in its front
    with the green of the seed behind it, on a pallet and strapped down to the deck."""
    import blend as B
    from blend import pal
    x, y, w, d, h = CASE["x"], CASE["y"], CASE["w"], CASE["d"], CASE["h"]
    body = B.mat("casing", pal("paint", 9), 0.55, wear=pal("steel", 6), wscale=5, wamount=0.62, grain=0.2)
    leaf = B.mat("leaf", pal("go", 4), 0.7, grain=0.3)
    B.box((x, y, 0.06), (w + 0.16, d + 0.14, 0.12), M["dark"], 0.02)
    B.box((x, y, 0.12 + h * 0.36), (w, d, h * 0.72), body, 0.1)
    B.box((x, y, 0.12 + h * 0.73), (w - 0.05, d - 0.05, 0.08), M["black"], 0.02)
    B.box((x, y, 0.12 + h * 0.9), (w, d, h * 0.3), body, 0.09)
    for s in (-1, 1):
        B.box((x + s * 0.56, y, 0.12 + h * 0.53), (0.13, d + 0.06, h * 1.07), M["trim"], 0.03)
        B.box((x + s * 0.56, y - d / 2 - 0.05, 0.12 + h * 0.73), (0.2, 0.07, 0.2), M["brass"], 0.02)
        B.cyl((x + s * 0.56, y - d / 2 - 0.12, 0.03), 0.07, 0.06, M["brass"], verts=16)
    B.torus((x, y, 0.12 + h * 1.06), 0.2, 0.035, M["dark"], rot=(R(90), 0, 0))
    front = y - d / 2
    B.box((x, front - 0.01, 0.12 + h * 0.36), (0.86, 0.07, 0.34), M["brass"], 0.05)
    B.box((x, front - 0.035, 0.12 + h * 0.36), (0.76, 0.05, 0.25), B.glow("seed", pal("sesh", 9), 0.9), 0.03)
    for i in range(9):                                   # the trays behind the glass, and what stands in them
        B.box((x - 0.32 + i * 0.08, front - 0.064, 0.12 + h * 0.36 - 0.05), (0.05, 0.012, 0.09), leaf, 0.004)
        B.ball((x - 0.32 + i * 0.08, front - 0.066, 0.12 + h * 0.36 + 0.025), 0.02, leaf, scale=(1, 0.4, 1.3), segs=12)
    B.box((x, front - 0.066, 0.12 + h * 0.36 - 0.1), (0.76, 0.02, 0.03), M["dark"])
    B.lamp((x, y - 1.1, 1.9), 13, pal("glow", 27), radius=0.25)
    B.lamp((x, front - 0.25, 0.4), 3, pal("sesh", 11), radius=0.15)


def _leaf(root, way, lean, long, wide, m, bend=0.5):
    """A thick leaf from `root`: `way` round, `lean` out of the upright, bending over as it goes."""
    import blend as B
    pts, faces, n = [], [], 6
    for i in range(n + 1):
        t = i / n
        a = lean + bend * t * t
        out, up = long * t * math.sin(a), long * t * math.cos(a)
        w = wide * math.sin(math.pi * (0.12 + 0.88 * t)) * 0.5
        c = (root[0] + out * math.cos(way), root[1] + out * math.sin(way), root[2] + up)
        for s in (-1, 1):
            pts.append((c[0] - s * w * math.sin(way), c[1] + s * w * math.cos(way), c[2] + w * 0.35))
    for i in range(n):
        faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    return B.poly(pts, faces, m, solid=0.018, name="leaf", smooth=True)


def _plants(M):
    """What grows in Harbour's greenhouses, nothing growing outside on so dry a world: pots of fat red-edged leaves about the floor, small ones along the
    window's sill, and baskets that trail from the window's head. The pots are coolant tins."""
    import blend as B
    from blend import pal
    leaf = B.mat("harbour_leaf", pal("go", 3), 0.6, wear=pal("orrow", 9), wscale=6.0, wamount=0.52, grain=0.2)
    pale = B.mat("harbour_pale", pal("sesh", 9), 0.6, wear=pal("go", 4), wscale=7.0, wamount=0.5, grain=0.2)
    red = B.mat("harbour_red", pal("orrow", 10), 0.6, wear=pal("paint", 9), wscale=6.0, wamount=0.5, grain=0.2)
    tin = B.mat("coolant_tin", pal("steel", 9), 0.45, 0.6, wear=pal("paint", 7), wscale=4.0, wamount=0.55, grain=0.25)
    earth = B.mat("harbour_earth", pal("paint", 7), 0.95, bump=0.6, bscale=40, grain=0.4)
    rnd = random.Random(4)

    def pot(x, y, z, r, h, band):
        B.cyl((x, y, z + h / 2), r, h, tin, verts=32, bevel=0.02)
        B.cyl((x, y, z + h * 0.52), r + 0.008, h * 0.3, band, verts=32)
        B.torus((x, y, z + h), r, 0.02, M["trim"])
        B.cyl((x, y, z + h - 0.01), r * 0.93, 0.03, earth, verts=24)

    x, y, r = PLANTER["x"], PLANTER["y"], PLANTER["r"]
    pot(x, y, 0.0, r, 0.6, M["line"])
    for ring, (count, lean, long, wide, m) in enumerate(((7, 1.0, 0.62, 0.2, leaf), (6, 0.6, 0.82, 0.19, leaf), (4, 0.24, 1.0, 0.15, pale))):
        for i in range(count):
            _leaf((x, y, 0.6), i * 2 * math.pi / count + ring * 0.5 + rnd.uniform(-.15, .15), lean, long * rnd.uniform(.88, 1.1), wide, m)
    for a, h in ((0.4, 0.98), (2.3, 0.86)):              # two stalks in bud
        top = (x + 0.16 * math.cos(a), y + 0.1 * math.sin(a), 0.6 + h)
        B.tube([(x, y, 0.6), (x + 0.04 * math.cos(a), y, 0.6 + h / 2), top], 0.014, pale)
        B.ball(top, 0.06, red, scale=(1, 1, 1.5), segs=16)
    B.lamp((x + 0.3, y - 0.9, 2.3), 16, pal("glow", 27), radius=0.2)
    for k, (x, y, r, h) in enumerate(POTS):              # the others on the floor, no two alike
        pot(x, y, 0.0, r, h, (M["brass"], M["line"], M["wall"], M["line"], M["brass"])[k])
        big = r / 0.36
        for ring, (count, lean, long, wide) in enumerate(((7, 1.05, 0.62, 0.2), (6, 0.62, 0.86, 0.19), (4, 0.22, 1.05, 0.15))):
            m = ((leaf, red, pale), (pale, leaf, leaf), (red, leaf, pale), (leaf, pale, red), (leaf, leaf, red))[k][ring]
            for i in range(count + k % 2):
                _leaf((x, y, h), i * 2 * math.pi / (count + k % 2) + ring * 0.5 + rnd.uniform(-.15, .15), lean,
                      big * long * rnd.uniform(.85, 1.15), big * wide, m)
    for k, px in enumerate((-1.5, 1.62)):                # the baskets, on chains, trailing
        y, z = BACK - 0.62, 4.55
        B.ball((px, y, z), 0.27, tin, scale=(1, 1, 0.62), segs=24)
        B.torus((px, y, z + 0.05), 0.27, 0.022, M["brass"])
        for a in (0.5, 2.6, 4.7):
            B.tube([(px + 0.26 * math.cos(a), y + 0.26 * math.sin(a), z + 0.05), (px, y, z + 1.05)], 0.008, M["trim"])
        for i in range(9):
            _leaf((px, y, z + 0.08), i * 2 * math.pi / 9, 0.5 + 0.3 * (i % 2), 0.5, 0.13, (leaf, pale)[i % 2])
        for i in range(8):                               # each trail a stalk with leaves along it
            a, long = i * math.pi / 4 + 0.2 + k, rnd.uniform(0.5, 1.25)
            x0, y0 = px + 0.27 * math.cos(a), y + 0.2 * math.sin(a)
            B.tube([(x0, y0, z + 0.08), (x0 + 0.08 * math.cos(a), y0, z - long * 0.4), (x0 + 0.03 * math.cos(a), y0, z - long)], 0.01, pale)
            for j in range(int(long / 0.13)):
                _leaf((x0 + 0.06 * math.cos(a), y0, z - 0.06 - j * 0.13), a + (j % 2) * 2.4, 1.3, 0.16, 0.09,
                      (leaf, pale, red)[(i + j) % 3], bend=0.9)
    for i, px in enumerate((-4.7, -1.9, 0.45, 2.05, 4.6)):   # on the sill
        size = (0.13, 0.11, 0.14, 0.1, 0.13)[i]
        py, pz = BACK - 0.22, SILL + 0.13
        pot(px, py, pz, size, size * 1.7, (M["line"], M["brass"], M["wall"], M["line"], M["brass"])[i])
        for k in range(6):
            _leaf((px, py, pz + size * 1.7), k * math.pi / 3 + i, 0.45 + 0.3 * (k % 2), size * (3.0 + (i % 3)), size * 0.7,
                  (leaf, red, pale)[(i + k // 4) % 3])


def _painting(M):
    """Harbour's world as somebody painted it: straw-pale plains, dark uplands over two fifths of it, the long rift
    with its two arms, its small gold sun."""
    import blend as B
    from blend import pal
    x, z, w, h, y = PAINTING["x"], PAINTING["z"], PAINTING["w"], PAINTING["h"], BULKHEAD - 0.17
    paint = {n: B.mat("art_" + n, pal(*c), 0.75, bump=0.5, bscale=60, grain=0.25)
             for n, c in dict(sky=("warden", 2), plain=("glow", 26), sand=("glow", 28), upland=("paint", 7), dark=("paint", 5), rift=("grey", 1), sun=("glow", 30)).items()}
    for sx in (-1, 1):
        B.box((x + sx * w / 2, y - 0.05, z), (0.1, 0.12, h + 0.1), M["brass"], 0.02)
        B.box((x, y - 0.05, z + sx * h / 2), (w + 0.1, 0.12, 0.1), M["brass"], 0.02)
    B.box((x, y, z), (w, 0.04, h), paint["sky"])
    cx, cz, big = x + 0.2, z - 0.02, 0.54
    turn = (R(90), 0, 0)
    B.cyl((cx, y - 0.03, cz), big, 0.02, paint["plain"], rot=turn, verts=64)

    def daub(u, v, a, b, lean, m, layer):
        B.cyl((cx + u * big, y - 0.04 - layer * 0.004, cz + v * big), 1.0, 0.004, paint[m], rot=turn, verts=20)
        o = _active()
        o.scale = (a * big, b * big, 1)
        o.rotation_euler = (R(90), R(lean), 0)
    for u, v, a, b, lean, m in ((-.6, -.1, .2, .34, 12, "sand"), (-.05, -.18, .34, .14, 14, "sand"), (.18, .62, .3, .1, 8, "sand"),
                                (-.42, .55, .36, .22, -32, "upland"), (.66, -.02, .24, .56, 4, "upland"), (.2, -.62, .5, .24, 12, "upland"),
                                (-.4, -.62, .24, .14, -34, "upland"), (.3, .28, .24, .13, 24, "upland")):
        daub(u, v, a, b, lean, m, 0)
    for u, v, a, b, lean in ((-.46, .58, .2, .1, -32), (.7, -.16, .13, .3, 4), (.3, -.62, .26, .1, 12)):   # the heights of them
        daub(u, v, a, b, lean, "dark", 1)
    for pts, thick in (([(-.93, .1), (-.7, .02), (-.5, .12), (-.22, .2), (-.02, .14), (.18, .24), (.42, .2), (.6, .34), (.78, .5)], 0.012),
                       ([(-.22, .2), (-.3, -.02), (-.2, -.2), (-.3, -.42), (-.24, -.66)], 0.008), ([(.42, .2), (.5, 0), (.44, -.2)], 0.007)):
        B.tube([(cx + u * big, y - 0.05, cz + v * big) for u, v in pts], thick, paint["rift"])
    B.cyl((x - 0.7, y - 0.03, z + 0.34), 0.09, 0.02, paint["sun"], rot=turn, verts=32)
    B.box((x, y - 0.06, z - h / 2 - 0.13), (0.4, 0.03, 0.09), M["brass"], 0.01)
    B.lamp((x - 0.1, y - 1.1, z + 0.75), 26, pal("glow", 28), radius=0.25)


def _active():
    import bpy
    return bpy.context.active_object


def _bottle(M):
    """A ship under four sails in a bottle, on the desk's left wing."""
    import blend as B
    from blend import pal
    x, y, z = BOTTLE["x"], BOTTLE["y"], DESK_TOP - 0.17
    glass = B.mat("bottle_glass", pal("ice", 12), 0.05)
    shader = next(n for n in glass.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Alpha"].default_value = 0.16
    for s in (-1, 1):
        B.box((x + s * 0.12 - 0.03, y, z + 0.02), (0.04, 0.17, 0.06), M["brass"], 0.01)
    up, side = z + 0.145, (0, R(90), 0)
    B.cyl((x - 0.04, y, up), 0.115, 0.36, glass, rot=side, verts=32, bevel=0.03)
    B.cyl((x + 0.18, y, up), 0.1, 0.09, glass, rot=side, verts=32, r2=0.038)
    B.cyl((x + 0.245, y, up), 0.036, 0.08, glass, rot=side, verts=20)
    B.cyl((x + 0.29, y, up), 0.034, 0.05, M["seat"], rot=side, verts=16)
    B.box((x - 0.04, y, up - 0.078), (0.29, 0.13, 0.022), B.mat("bottle_sea", pal("signal", 6), 0.4), 0.008)
    B.box((x - 0.04, y, up - 0.052), (0.18, 0.045, 0.036), B.mat("bottle_hull", pal("paint", 8), 0.6), 0.014)
    sail = B.mat("bottle_sail", pal("glow", 30), 0.8, emit=0.06, ecol=pal("glow", 30))
    for i, h in enumerate((0.085, 0.115, 0.105, 0.075)):
        mx = x - 0.115 + i * 0.05
        B.cyl((mx, y, up - 0.035 + h / 2), 0.003, h + 0.01, M["black"], verts=6)
        B.box((mx + 0.006, y - 0.004, up - 0.028 + h / 2), (0.036, 0.05, h * 0.78), sail, 0.004, rot=(0, 0, R(24)))
    B.lamp((x, y - 0.35, z + 0.5), 1.6, pal("glow", 28), radius=0.08)


def _crate(x, y, z, w, d, h, body, M, turn=0.0, strap=True):
    """A cargo container: a ribbed box with steel corners, a latch, a strap over it and a number's plate."""
    import blend as B
    c, s = math.cos(turn), math.sin(turn)

    def put(u, v, up, size, m, bevel=0.01):
        B.box((x + u * c - v * s, y + u * s + v * c, z + up), size, m, bevel, rot=(0, 0, turn))
    put(0, 0, h / 2, (w - 0.04, d - 0.04, h - 0.02), body, 0.03)
    for i in range(int(w / 0.18)):
        put(-w / 2 + 0.17 + i * 0.18, -d / 2 + 0.01, h / 2, (0.07, 0.04, h - 0.24), body, 0.012)
    for su in (-1, 1):
        for sv in (-1, 1):
            put(su * (w / 2 - 0.04), sv * (d / 2 - 0.04), h / 2, (0.09, 0.09, h), M["trim"], 0.015)
        put(0, su * (d / 2 - 0.03), h - 0.03, (w, 0.08, 0.08), M["trim"], 0.015)
        put(0, su * (d / 2 - 0.03), 0.04, (w, 0.08, 0.08), M["trim"], 0.015)
    if strap:
        put(-w * 0.22, 0, h / 2, (0.1, d + 0.05, h + 0.03), M["black"], 0.01)
        put(-w * 0.22, -d / 2 - 0.03, h * 0.55, (0.15, 0.05, 0.13), M["brass"], 0.01)
    put(w * 0.2, -d / 2 - 0.018, h * 0.62, (w * 0.3, 0.03, h * 0.2), M["line"], 0.008)
    for i in range(3):
        put(w * 0.2 - 0.07 + i * 0.07, -d / 2 - 0.036, h * 0.62, (0.035, 0.012, h * 0.11), M["black"])


def _cargo(M):
    """Cargo waiting to go below: a stack by the right wall, and one container at the picture's near left edge."""
    import blend as B
    from blend import pal
    rust = B.mat("crate_rust", pal("paint", 7), 0.6, 0.2, wear=pal("steel", 5), wscale=4.0, wamount=0.58, bump=0.2, grain=0.3)
    blue = B.mat("crate_blue", pal("warden", 7), 0.6, 0.2, wear=pal("steel", 5), wscale=4.0, wamount=0.58, bump=0.2, grain=0.3)
    c = CRATES
    _crate(c["x"], c["y"], 0, c["w"], c["d"], c["h"], blue, M)
    _crate(c["x"] + 0.14, c["y"] + 0.05, c["h"], 1.02, 0.84, 0.62, rust, M, turn=R(5))
    _crate(-6.95, -3.05, 0, 1.3, 1.0, 0.9, rust, M, turn=R(-6))
    for (x, y), body in zip(BINS, (rust, blue)):         # the low cases the porter's part is set down on
        _crate(x, y, 0, BIN["w"], BIN["d"], BIN["h"], body, M, strap=False)
    B.lamp((c["x"] - 0.9, c["y"] - 1.6, 2.2), 26, pal("glow", 27), radius=0.3)


def _mending(M):
    """Things to mend, laid out on a cloth with the tools for them: a pump with its cover off, a dead lamp, a hinge."""
    import blend as B
    from blend import pal
    x, y, w, d = MENDING["x"], MENDING["y"], MENDING["w"], MENDING["d"]
    cloth = B.mat("mending_cloth", pal("paint", 5), 0.95, bump=0.5, bscale=60, wear=pal("paint", 7), wscale=3.0, wamount=0.5, grain=0.3)
    B.box((x, y, 0.012), (w, d, 0.02), cloth, 0.008, rot=(0, 0, R(2)))
    cast = B.mat("mending_cast", pal("go", 2), 0.5, 0.4, wear=pal("steel", 7), wscale=5.0, wamount=0.56, grain=0.3)
    px, py = x - 0.45, y + 0.05                          # the pump: open at the front, its copper showing, a pipe cut off
    B.box((px, py, 0.05), (0.62, 0.36, 0.07), M["dark"], 0.015)
    B.cyl((px - 0.05, py, 0.23), 0.165, 0.34, cast, rot=(0, R(90), 0), verts=32, bevel=0.02)
    B.cyl((px + 0.14, py, 0.23), 0.13, 0.05, M["brass"], rot=(0, R(90), 0), verts=32)
    for i in range(6):
        a = i * math.pi / 3
        B.cyl((px + 0.175, py + 0.095 * math.cos(a), 0.23 + 0.095 * math.sin(a)), 0.014, 0.04, M["trim"], rot=(0, R(90), 0), verts=8)
    B.tube([(px - 0.1, py, 0.38), (px - 0.1, py, 0.45), (px - 0.24, py - 0.02, 0.46)], 0.035, M["trim"])
    B.cyl((x - 0.02, y - 0.12, 0.045), 0.13, 0.05, cast, verts=32, bevel=0.012)      # its cover, and the bolts out of it
    for i, (bx, by) in enumerate(((0.02, 0.12), (0.09, 0.16), (0.13, 0.08), (0.18, 0.18))):
        B.cyl((x + bx, y + by, 0.035), 0.018, 0.03, M["trim"], verts=6)
    lx, ly = x + 0.42, y + 0.1                           # the lamp: its glass cracked across, its wires out
    B.cyl((lx, ly, 0.1), 0.13, 0.16, M["trim"], rot=(R(70), 0, R(-20)), verts=24, bevel=0.015)
    B.cyl((lx - 0.03, ly - 0.09, 0.12), 0.11, 0.03, B.mat("dead_glass", pal("ice", 5), 0.15), rot=(R(70), 0, R(-20)), verts=24)
    for k, col in enumerate((pal("stop", 4), pal("signal", 9))):
        B.tube([(lx + 0.08, ly + 0.06, 0.1), (lx + 0.2, ly + 0.08 - k * 0.06, 0.12), (lx + 0.27, ly - 0.02 - k * 0.07, 0.035)], 0.011, B.mat("wire%d" % k, col, 0.6))
    for s in (-1, 1):                                    # the hinge: two leaves, no pin
        B.box((x + 0.62 + s * 0.075, y - 0.16, 0.035), (0.12, 0.17, 0.02), M["brass"], 0.006, rot=(0, R(s * 8), R(14)))

    def spanner(sx, sy, turn, long):
        c, s = math.cos(turn), math.sin(turn)
        B.box((sx, sy, 0.035), (long, 0.035, 0.02), M["trim"], 0.006, rot=(0, 0, turn))
        for e in (-1, 1):
            B.cyl((sx + e * c * long / 2, sy + e * s * long / 2, 0.036), 0.042, 0.024, M["trim"], verts=6)
    spanner(x + 0.27, y - 0.2, R(8), 0.32)
    spanner(x + 0.24, y - 0.27, R(-3), 0.25)
    B.cyl((x - 0.32, y - 0.25, 0.045), 0.026, 0.16, B.mat("grip", pal("stop", 3), 0.6), rot=(0, R(90), R(-6)), verts=12)   # a screwdriver
    B.cyl((x - 0.13, y - 0.27, 0.045), 0.01, 0.22, M["trim"], rot=(0, R(90), R(-6)), verts=8)
    B.lamp((x, y - 0.9, 1.6), 9, pal("glow", 28), radius=0.25)


def shell():
    """The bridge, but for the Warden's desk."""
    import bpy
    import blend as B
    from blend import pal
    M = _materials()
    B.box((0, (BACK - 17.0) / 2, -0.05), (30, BACK + 17.0, 0.1), M["floor"])
    for i in range(-10, 11):                             # the deck's plates: seams, a stud at each crossing
        B.box((i * 1.5, (BACK - 17.0) / 2, 0.003), (0.045, BACK + 17.0, 0.01), M["dark"])
        for k in range(11):
            if i == -10:
                B.box((0, -6.5 + k * 1.5, 0.003), (30, 0.045, 0.01), M["dark"])
            B.cyl((i * 1.5 + 0.14, -6.5 + k * 1.5 + 0.14, 0.012), 0.035, 0.02, M["trim"], verts=10)
    for pts in ([(HATCH["x"], 3.2), (HATCH["x"], 2.5), (-3.6, -0.55), (-2.3, -0.55)],):   # the painted way from the hatch to the desk
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = math.hypot(x1 - x0, y1 - y0)
            B.box(((x0 + x1) / 2, (y0 + y1) / 2, 0.004), (n + 0.05, 0.07, 0.012), M["line"], rot=(0, 0, math.atan2(y1 - y0, x1 - x0)))
    # the window: a sill, mullions, a head; a rail before it
    B.box((0, BACK + 0.1, SILL / 2), (15, 0.5, SILL), M["wall"])
    B.box((0, BACK - 0.12, SILL + 0.05), (15, 0.7, 0.16), M["trim"], 0.05)
    B.box((0, BACK - 0.17, 0.12), (15, 0.12, 0.24), M["dark"], 0.03)
    for i in range(-4, 5):
        B.box((i * 1.45, BACK - 0.17, 0.72), (1.2, 0.05, 0.6), M["wall_low"], 0.04)
    for m in MULLIONS:
        for s in (-1, 1):
            B.box((s * m, BACK, 3.8), (0.32, 0.45, 6.0), M["trim"], 0.05)
            for k in range(6):
                B.cyl((s * m, BACK - 0.24, 1.8 + k * 0.7), 0.045, 0.04, M["brass"], rot=(R(90), 0, 0), verts=10)
    B.box((0, BACK, WINDOW_TOP + 0.75), (15, 0.6, 1.5), M["wall"], 0.05)
    B.cyl((0, BACK - 0.75, 1.75), 0.035, 12.0, M["brass"], rot=(0, R(90), 0), verts=16)
    for i in range(-3, 4):
        B.tube([(i * 1.9, BACK - 0.4, 1.45), (i * 1.9, BACK - 0.7, 1.5), (i * 1.9, BACK - 0.75, 1.75)], 0.025, M["brass"])
    # the bulkheads
    for s in (-1, 1):
        B.box((s * (BULKHEAD_IN + 3.0), BULKHEAD + 0.05, 3.6), (6.0, 0.4, 7.2), M["wall"], 0.04)
        B.box((s * (BULKHEAD_IN + 3.0), BULKHEAD - 0.17, 0.2), (6.0, 0.1, 0.4), M["dark"], 0.03)
        B.box((s * (BULKHEAD_IN + 0.12), BULKHEAD - 0.1, 3.6), (0.24, 0.5, 7.2), M["trim"], 0.05)
        B.box((s * (BULKHEAD_IN + 0.1), 6.6, 3.6), (0.3, 5.0, 7.2), M["wall"])
        B.box((s * 12.5, -3, 3.6), (0.4, 15, 7.2), M["wall"])
        B.lamp((s * 5.6, BACK - 1.0, 5.2), 90, pal("glow", 18), radius=0.3)
        _console(s, M)
    _hatch(M)
    _panel(M)
    _chart_desk(M)
    _seed_case(M)
    _plants(M)
    _painting(M)
    _bottle(M)
    _cargo(M)
    _mending(M)
    # the ring its desk stands in
    B.cyl((0, -0.1, 0.03), 1.62, 0.06, M["trim"], verts=64)
    B.torus((0, -0.1, 0.06), 1.52, 0.025, M["dark"])
    # overhead, never seen: it keeps the sky's light off the floor
    roof = B.box((0, 0, 7.3), (30, 34, 0.2), M["wall"])
    roof.visible_camera = False
    # outside: the dust of the Shoal (the sun and the world in it are outside()'s)
    B.world(pal("dust", 2), 1.0, dust=pal("dust", 6), dust2=pal("dust", 10), scale=2.2, stars=3.0, seed=9.0)
    light()
    B.camera(EYE, rot=(R(90 - DOWN), 0, 0), lens=LENS)
    return bpy


def outside(eye=EYE, back=BACK, stood=STOOD, sun_seen=SUN_SEEN):
    """Harbour's sun and the world the ark lies at, seen through the window as the game has them: the sun of the system
    pages and the title (system_bodies.py) and the ball of Harbour's page (harbour_world.py --page), in the colours its
    model has in the cockpit. Light alone: they throw none into the room. The room's own eye, its window's
    wall, who the view is drawn for and where the sun is on the glass are this room's, or those given: the bridge behind
    a talk (views.py) has its own."""
    import bmesh
    import bpy
    import numpy as np
    from mathutils import Matrix, Vector
    import blend as B
    import far_world
    import systems as S
    from blend import pal
    sky, _ = turned_to_the_window(harbour_from_the_ark(), back, stood, sun_seen)
    eye, stood = Vector(eye), Vector(stood)

    def stand(way, sine, far):
        """The middle and the radius of a ball `far` off that covers of the window, from the room's eye, what one of
        that size covers from `stood`; and the turn from the one's way of seeing it to the other's."""
        x, z = on_the_glass(way, back, stood)
        glass = Vector((x, back, z))
        across = (glass - stood).length * math.tan(math.asin(sine))
        near = (glass - eye).length
        turn = Vector(way).rotation_difference(glass - eye).to_matrix()
        return eye + (glass - eye) * (far / near), far * across / math.hypot(across, near), turn

    at, radius, _ = stand(sky["sun"], sky["sun_size"], 160.0)
    sun = S.flat("sun_harbour", (0, 0, 0), radius)
    # Its streamers are gold and thin out into the dust: drawn as they are for a black sky, near black at their ends, they
    # would stand before the lit dust as a cog.
    nt = sun.data.materials[0].node_tree
    parts = {n.type: n for n in nt.nodes}
    picture = parts["TEX_IMAGE"].outputs
    gold = S.node(nt, "ShaderNodeVectorMath", {"operation": "MAXIMUM"}, {0: picture["Color"], 1: B.lin(pal("glow", 18))[:3]})
    nt.links.new(gold.outputs[0], parts["EMISSION"].inputs[0])
    bright = S.node(nt, "ShaderNodeSeparateColor", None, {0: picture["Color"]}).outputs[0]
    nt.links.new(S.calc(nt, "MULTIPLY", picture["Alpha"], S.calc(nt, "MULTIPLY", bright, 6.0, True)), parts["MIX_SHADER"].inputs[0])
    sun.matrix_world = Matrix.Translation(at) @ (at - eye).to_track_quat("Y", "Z").to_matrix().to_4x4()
    made = np.load(os.path.join(S.BUILD, "harbour_world.npz"))
    at, radius, turn = stand(sky["world"], sky["world_size"] * float(made["radius"]), 120.0)
    axes = np.array([list(turn @ Vector(a)) for a in sky["axes"]])
    light = turn @ Vector(sky["light"])
    mesh = bpy.data.meshes.new("harbour_world")
    mesh.from_pydata((made["points"] @ axes * radius).tolist(), [], made["faces"].tolist())
    for name, colour in zip(made["names"], made["colours"]):
        m = bpy.data.materials.new("harbour_" + str(name))
        nt = S.new_tree(m)
        # (lit as a round ball, as its model is: the walls of the rift do not catch the sun by night)
        up = S.node(nt, "ShaderNodeVectorMath", {"operation": "NORMALIZE"}, {0: S.node(nt, "ShaderNodeTexCoord").outputs["Object"]})
        lit = S.dot(nt, up.outputs[0], light)
        # (its dusk kept warm: the palette has no such dull blues, and they come out in blots of ice and green)
        tones = [(shade, far_world.tone(colour, shade)) for shade in far_world.SHADES]
        stops = [(shade, B.lin((r, min(g, 0.8 * r), min(b, 0.5 * r)))) for shade, (r, g, b) in tones]
        glow = S.node(nt, "ShaderNodeEmission", None, {0: S.ramp(nt, lit, stops), 1: 1.0})
        nt.links.new(glow.outputs[0], S.node(nt, "ShaderNodeOutputMaterial").inputs[0])
        mesh.materials.append(m)
    mesh.polygons.foreach_set("material_index", made["grounds"].tolist())
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    world = bpy.data.objects.new("harbour_world", mesh)
    world.location = at
    bpy.context.collection.objects.link(world)
    S.ghost(world)
    air = S.air(tuple(at), radius * 1.012, pal("glow", 19), tuple(light), 0.6, 5.0)
    shape = bmesh.new()                                  # (its far half, seen from inside, would be lit on the night's edge)
    shape.from_mesh(air.data)
    bmesh.ops.delete(shape, geom=[f for f in shape.faces if f.normal.dot(at - eye) > 0], context="FACES")
    shape.to_mesh(air.data)
    shape.free()


def light():
    """The bridge's own light: even over the floor, so that a figure fits it wherever it stands."""
    import blend as B
    from blend import pal
    B.lamp((0, -4.5, 6.9), 1250, pal("glow", 28), kind="AREA", size=9.0, rot=(R(12), 0, 0))
    B.lamp((0, 4.6, 6.9), 620, pal("warden", 14), kind="AREA", size=9.0)
    B.lamp((-9, -9, 7), 520, pal("warden", 13), kind="AREA", size=5.0, rot=(R(50), 0, R(-45)))
    B.sun((R(80), 0, R(168)), 0.7, pal("glow", 24))


def desk(M):
    """The Warden's desk: that of warden.py, brought down to a person's height, on a frame of the room's own."""
    import bpy
    import blend as B
    before = set(bpy.data.objects)
    warden_figure.build({})
    warden_figure.lamps()
    made = set(bpy.data.objects) - before
    # (Its figure is all that hangs from a joint: it is not of the desk.)
    for o in [o for o in made if o.parent or (o.type == "EMPTY" and o.children)]:
        bpy.data.objects.remove(o)
    down = bpy.data.objects.new("desk", None)
    bpy.context.scene.collection.objects.link(down)
    for o in set(bpy.data.objects) - before - {down}:
        if o.type == "LIGHT":
            o.data.energy *= STEWARD ** 2                # (nearer by as much as it is smaller)
        o.parent = down
    down.location, down.scale = (0, 0, STEWARD_UP), (STEWARD,) * 3
    w, d = DESK_SIZE
    top = DESK_TOP - 0.2
    B.box((0, DESK_Y, 0.07), (w - 0.1, d, 0.14), M["dark"], 0.03)
    B.box((0, DESK_Y + 0.02, 0.5), (1.56, d - 0.1, 0.8), M["wall"], 0.05)
    B.box((0, DESK_Y - d / 2 + 0.06, 0.48), (1.2, 0.04, 0.5), M["dark"], 0.02)
    for s in (-1, 1):                                    # a wing each side: drawers, and a flat top to lay things on
        B.box((s * (w / 2 - 0.26), DESK_Y + 0.02, 0.56), (0.48, d - 0.08, 0.96), M["wall"], 0.05)
        for z in (0.34, 0.62, 0.9):
            B.box((s * (w / 2 - 0.26), DESK_Y - d / 2 + 0.05, z), (0.38, 0.04, 0.22), M["wall_low"], 0.02)
            B.box((s * (w / 2 - 0.26), DESK_Y - d / 2 + 0.02, z + 0.03), (0.16, 0.03, 0.03), M["brass"], 0.01)
        B.box((s * (w / 2 - 0.26), DESK_Y, top - 0.02), (0.54, d, 0.06), M["trim"], 0.02)


def black_sky():
    """The sky as the eye sees it black, as it is in flight. What it throws into the room is as before."""
    import bpy
    nt = bpy.context.scene.world.node_tree
    out = next(n for n in nt.nodes if n.type == "OUTPUT_WORLD")
    dust = out.inputs[0].links[0].from_socket
    black = nt.nodes.new("ShaderNodeBackground")
    black.inputs[0].default_value, black.inputs[1].default_value = (0, 0, 0, 1), 0.0
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(nt.nodes.new("ShaderNodeLightPath").outputs["Is Camera Ray"], mix.inputs[0])
    nt.links.new(dust, mix.inputs[1])
    nt.links.new(black.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])


def bridge_room():
    """The room's picture, nobody in it. (The game shows what is truly outside in its window; what is painted there is
    for where the game cannot look out.)"""
    shell()
    black_sky()
    outside()
    desk(_materials())
    return dict(width=WIDTH, height=HEIGHT, samples=96)


def bridge_glass():
    """The room with nothing outside: what is clear of it is the window's glass."""
    shell()
    desk(_materials())
    return dict(width=WIDTH, height=HEIGHT, samples=64, clear=True)


SCENES = {"bridge_room": bridge_room, "bridge_glass": bridge_glass}


def main():
    game = sys.argv[-1]
    wrong = 0
    for name, make in FILES.items():
        path, want = os.path.join(game, name), stamped(text(make()) + "\n")
        have = None
        if os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                have = f.read()
        why = None if have is None else improved(have)
        if "--check" in sys.argv[1:-1]:
            if why and not why.startswith("it cannot be read"):
                print("%s was not compared with what tools/bridge_room.py writes, because %s." % (name, why))
                told = moved_on(name, path, have, want)
                if told:
                    print(told)
            elif have != want:
                print("%s is not what tools/bridge_room.py writes." % name)
                wrong = 1
            continue
        if why is None and have is not None and have != want and '"made_print"' not in have:
            why = "it has no fingerprint, so it cannot be told whether somebody changed it"
        if why:
            with open(path + ".new", "w", encoding="utf-8") as f:
                f.write(want)
            print("%s was left as it is, because %s. What the generator makes now was written to %s.new: "
                  "copy what you want from it into %s." % (name, why, name, name))
            # (Changed by hand and not yet taken over: where what is made now is still the version
            # it started from, a copy of that is kept while it can be.)
            if not os.path.exists(path + ".base") and '"made_print": "%s"' % version_of(want) in have:
                with open(path + ".base", "w", encoding="utf-8") as f:
                    f.write(want)
            told = moved_on(name, path, have, want)
            if told:
                print(told)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(want)
    with open(os.path.join(game, "scripts", "bridge.lua"), encoding="utf-8") as f:
        script = f.read()
    wants = ["local AT_DESK = { %d, %d }" % tuple(at(*DESK))]
    wants += ['%s = { at = { %d, %d }, face = "%s" }' % ((name,) + tuple(at(*place)) + (way,)) for name, place, way in PORTER]
    wants += ['%s = { at = { %d, %d }, face = "%s"' % ((name,) + tuple(at(*place)) + (way,)) for name, place, way in ROUNDS]
    with open(os.path.join(game, "scripts", "automatons.lua"), encoding="utf-8") as f:
        if 'fitter:play("work_%s")' % FITTER[1] not in f.read():
            print('scripts/automatons.lua does not say: fitter:play("work_%s")' % FITTER[1])
            wrong = 1
    for want in wants:
        if want not in script:
            print("scripts/bridge.lua does not say: %s" % want)
            wrong = 1
    return wrong


if __name__ == "__main__":
    sys.exit(main())
