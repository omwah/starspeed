"""The ark's bridge as a room to walk about, built in code: its picture, the Warden in it, and a plain stand-in
for the pilot.

rooms.py renders its scenes (SCENES, below): `bridge_room` the picture, `bridge_warden.<k>` the Warden's frame k of
WARDEN_FRAMES, and `bridge_pilot.<k>` the pilot's frame k of PILOT_FRAMES. pictures.py packs them (`bridge_room`), and

    python3 tools/bridge_room.py .          # writes rooms/bridge.json, sprites/bridge_warden.json, sprites/bridge_pilot_<n>.json
    python3 tools/bridge_room.py --check .  # exits 1 if they are not what this would write

makes the room's set file and the sprites' files from the same measures, with no Blender: everything of the room
that is walked on, pointed at or stood behind is given here once, in the room's own measure (a unit is about 0.75 of
a metre: x to the right, y away from the eye, z up; the Warden's desk stands at the middle), and `seen` says where
the camera puts it. Move a thing here and its picture, its area, its place to stand and what it hides move together.

The room is made for people: the pilot is 2.45 units tall, and so is the Warden. Until the Warden has a figure with
legs, the one of warden.py stands in for it, brought down to that height (STEWARD) behind a desk that hides where it
ends; only the frames whose jaw is shut are rendered, as only those are played. The desk is in the room's picture and is
cut out of the Warden's frames (what of it stands before the figure is clear there), so another figure takes the
Warden's place with a new sprite and nothing else. The pilot is a stand-in too: a closed suit with no marks on it. The
player will choose one of three pilots, each a costume of its own (PILOTS): a sprite with the stand-in's tags, its feet
at each frame's origin. All three show the stand-in's sheet until they have their own.
"""
import json
import math
import os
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
SILL = 1.35
WINDOW_TOP = 5.6
MULLIONS = (2.9, 6.3)
NEAR = -4.55          # the nearest and the farthest the pilot walks: the scale's two ends
FAR = 8.1

TALL = 2.45           # a person's height, the pilot's and the Warden's
# The figure of warden.py brought down to that height: its cap's top (3.44 there) at a person's, its desk's back edge
# (0.98 there) at a standing desk's height.
DESK_TOP = 1.3
STEWARD = (TALL + 0.05 - DESK_TOP) / (3.44 - 0.98)
STEWARD_UP = DESK_TOP - 0.98 * STEWARD
DESK_SIZE = (2.5, 0.8)
DESK_Y = -0.36        # the desk's middle, before the Warden, who stands at the room's

DESK = (-1.8, -0.55)  # where the pilot stands to talk to the Warden

BY_HATCH = (HATCH["x"], 3.3)  # where the pilot comes in

# The floor, and what stands on it: an outline and its holes (feet are kept a little off things).
FLOOR = [(-5.35, NEAR), (5.35, NEAR), (6.3, -1.5), (8.0, 3.45), (6.0, 3.45), (6.0, 4.1), (3.1, 4.1), (3.1, FAR), (-3.1, FAR),
         (-3.1, 4.1), (-6.0, 4.1), (-6.0, 3.45), (-8.35, 3.45), (-6.5, -1.5)]
DESK_HOLE = [(-1.5, -1.0), (1.5, -1.0), (1.5, 0.3), (0.9, 0.85), (-0.9, 0.85), (-1.5, 0.3)]
TABLE_HOLE = [(TABLE["x"] + 1.12 * math.cos(R(a)), TABLE["y"] + 1.05 * math.sin(R(a))) for a in range(0, 360, 45)]
CASE_HOLE = [(CASE["x"] + sx * (CASE["w"] / 2 + 0.2), CASE["y"] + sy * (CASE["d"] / 2 + 0.2))
             for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]

# ---------------------------------------------------------------------------------------------
# The Warden's frames: those of warden.py with the jaw shut, in its loop's order and time

WARDEN_POSES = [k for k, p in enumerate(warden_figure.POSES) if not p.get("jaw") and k in warden_figure.LOOP]
WARDEN_BOX = (790, 380, 340, 330)               # the part of the picture a frame takes
WARDEN_ACROSS = 4
WARDEN_STEP = 77                               # ticks of a step of the loop, as sprites/warden.json has it

# ---------------------------------------------------------------------------------------------
# The stand-in's frames: (the way it faces, what it does, how far through it is)

# The pilots the player chooses among, by the number of the choice (from 1): their costumes, and the sheet of each.
PILOTS = {"bridge_pilot_1": "bridge_pilot.png", "bridge_pilot_2": "bridge_pilot.png", "bridge_pilot_3": "bridge_pilot.png"}
PILOT_BOX = (300, 450)
PILOT_FEET = (150, 385)
PILOT_ACROSS = 13
PILOT_FRAMES = []
PILOT_TAGS = {}
STEPS = 8


def _pilot_frames():
    for way in ("s", "n", "e"):
        for what, count, ticks in (("stand", 2, (150, 90)), ("walk", STEPS, (8,) * STEPS), ("talk", 3, (16, 22, 16))):
            first = len(PILOT_FRAMES)
            for k in range(count):
                PILOT_FRAMES.append((way, what, k, ticks[k]))
            tag = {"from": first, "to": first + count - 1}
            if way == "e":
                tag["mirror_as"] = what + "_w"
            PILOT_TAGS["%s_%s" % (what, way)] = tag


_pilot_frames()


# ---------------------------------------------------------------------------------------------
# The files

DESK_LINE = at(0, DESK_Y - DESK_SIZE[1] / 2)[1]  # who stands nearer than this is before the desk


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
        spot("window", "The forward window", box_of(window), (-2.45, 7.6), "n", layer=-1),
        spot("hatch", "The hatch to the airlock", box_of(solid_box(HATCH["x"], BULKHEAD, 0, HATCH["w"], 0, HATCH["h"])),
             (HATCH["x"], 3.4), "n", exit="leave"),
        spot("seats_left", "Empty seats", seats(left), (-3.0, 4.0), "w"),
        spot("seats_right", "Empty seats", seats(right), (3.0, 4.0), "e"),
        spot("chart", "The chart desk", box_of(solid_box(TABLE["x"], TABLE["y"], 0.2, 2 * TABLE["r"], 2 * TABLE["r"], 1.05)),
             (3.22, -2.55), "e"),
        spot("seed", "A case of garden seed", box_of(solid_box(CASE["x"], CASE["y"], 0, CASE["w"], CASE["d"], 1.1)),
             (-3.72, -2.65), "w"),
        {"id": "warden", "name": "The Warden", "sprite": "bridge_warden", "at": list(WARDEN_BOX[:2]),
         "baseline": DESK_LINE + 1, "walk_to": at(*DESK), "facing": "e"},
    ]
    # What stands before the pilot: the chart desk, the case, and the seats and consoles behind which nobody walks.
    table = [at(TABLE["x"] + 1.24 * TABLE["r"] * math.cos(R(a)), TABLE["y"] + 1.24 * TABLE["r"] * math.sin(R(a)), TABLE["z"] + 0.16)
             for a in range(0, 181, 30)]
    foot = [at(TABLE["x"] - 1.24 * TABLE["r"], TABLE["y"], 0.62), at(TABLE["x"] - 0.75, TABLE["y"] - 0.9, 0.0),
            at(TABLE["x"] + 0.75, TABLE["y"] - 0.9, 0.0), at(TABLE["x"] + 1.24 * TABLE["r"], TABLE["y"], 0.62)]
    case = hull(solid_box(CASE["x"], CASE["y"], 0, CASE["w"] + 0.18, CASE["d"] + 0.16, 0.14)
                + solid_box(CASE["x"], CASE["y"], 0.14, CASE["w"] + 0.02, CASE["d"] + 0.08, CASE["h"])
                + solid_box(CASE["x"], CASE["y"], CASE["h"] + 0.1, 0.44, 0.06, 0.25))
    desk = hull(solid_box(0, DESK_Y, 0, DESK_SIZE[0], DESK_SIZE[1], DESK_TOP - 0.18)
                + solid_box(0, DESK_Y + 0.2, DESK_TOP - 0.2, 1.5, 0.1, 0.2))
    walk_behinds = [{"poly": desk, "baseline": DESK_LINE},
                    {"poly": table + foot, "baseline": at(0, TABLE["y"] - 0.9)[1]},
                    {"poly": case, "baseline": at(0, CASE["y"] - 0.4)[1]}]
    far, near = seen(0, FAR)[1], seen(0, NEAR)[1]
    return {
        "format": 3, "space": [WIDTH, HEIGHT], "backdrop": "bridge_room", "seed": 5, "objects": objects,
        "entries": [{"id": "hatch", "at": at(*BY_HATCH), "facing": "s"}],
        "walkable": [{"outline": [at(*p) for p in FLOOR],
                      "holes": [[at(*p) for p in h] for h in (DESK_HOLE, TABLE_HOLE, CASE_HOLE)]}],
        "walk_behinds": walk_behinds,
        "scale": {"far": [int(round(far)), int(round(100 * unit(FAR) / unit(NEAR)))], "near": [int(round(near)), 100]},
        "actors": [{"id": "pilot", "costume": next(iter(PILOTS)), "at": at(*BY_HATCH), "facing": "s", "speed": 330,
                    "player": True}],
    }


def warden_file():
    frames, last = [], None
    for k in warden_figure.LOOP:
        if k not in WARDEN_POSES:
            k = 1 if k == 1 else (0 if last is None else last)     # a speaking frame: held as it was
        if frames and k == last:
            frames[-1]["ticks"] += WARDEN_STEP
        else:
            c = WARDEN_POSES.index(k)
            frames.append({"cut": [c % WARDEN_ACROSS * WARDEN_BOX[2], c // WARDEN_ACROSS * WARDEN_BOX[3], WARDEN_BOX[2], WARDEN_BOX[3]],
                           "ticks": WARDEN_STEP})
        last = k
    whole = {"from": 0, "to": len(frames) - 1}
    return {"format": 1, "sheet": "bridge_warden.png", "frames": frames, "tags": {"idle": whole, "talk": dict(whole)},
            "points": {"head": {"at": [WARDEN_BOX[2] // 2, at(0, 0, TALL + 0.12)[1] - WARDEN_BOX[1]]}}, "hit": "pixels"}


def pilot_file(sheet):
    w, h = PILOT_BOX
    frames = [{"cut": [k % PILOT_ACROSS * w, k // PILOT_ACROSS * h, w, h], "origin": list(PILOT_FEET), "ticks": f[3]}
              for k, f in enumerate(PILOT_FRAMES)]
    return {"format": 1, "sheet": sheet, "frames": frames, "tags": PILOT_TAGS,
            "points": {"head": {"at": [PILOT_FEET[0], 26]}}, "hit": "pixels"}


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


FILES = {"rooms/bridge.json": set_file, "sprites/bridge_warden.json": warden_file}
for _name, _sheet in PILOTS.items():
    FILES["sprites/%s.json" % _name] = lambda sheet=_sheet: pilot_file(sheet)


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


def shell():
    """The bridge without the Warden."""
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
    # where the Warden stands
    B.cyl((0, -0.1, 0.03), 1.62, 0.06, M["trim"], verts=64)
    B.torus((0, -0.1, 0.06), 1.52, 0.025, M["dark"])
    # overhead, never seen: it keeps the sky's light off the floor
    roof = B.box((0, 0, 7.3), (30, 34, 0.2), M["wall"])
    roof.visible_camera = False
    # outside: Harbour's sun low in the dust
    def beyond(x, z, far):
        """A place `far` from the eye, seen through (x, z) of the window."""
        k = far / (BACK - EYE[1])
        return (EYE[0] + (x - EYE[0]) * k, EYE[1] + far, EYE[2] + (z - EYE[2]) * k)
    for far, r, name, col, power in ((100, 2.5, "harbour", pal("glow", 27), 1.5), (101, 2.62, "harbour_limb", pal("glow", 23), 1.1),
                                     (102, 2.9, "harbour_haze", pal("glow", 17), 0.6), (103, 3.3, "harbour_haze2", pal("dust", 9), 0.62),
                                     (104, 3.9, "harbour_dust", pal("dust", 9), 0.45)):
        B.ball(beyond(-4.3, 3.9, far), r, B.glow(name, col, power))
    B.world(pal("dust", 2), 1.0, dust=pal("dust", 6), dust2=pal("dust", 10), scale=2.2, stars=3.0, seed=9.0)
    light()
    B.camera(EYE, rot=(R(90 - DOWN), 0, 0), lens=LENS)
    return bpy


def light():
    """The bridge's own light: even over the floor, so that a figure fits it wherever it stands."""
    import blend as B
    from blend import pal
    B.lamp((0, -4.5, 6.9), 1250, pal("glow", 28), kind="AREA", size=9.0, rot=(R(12), 0, 0))
    B.lamp((0, 4.6, 6.9), 620, pal("warden", 14), kind="AREA", size=9.0)
    B.lamp((-9, -9, 7), 520, pal("warden", 13), kind="AREA", size=5.0, rot=(R(50), 0, R(-45)))
    B.sun((R(80), 0, R(168)), 0.7, pal("glow", 24))


def steward(k, M):
    """The Warden at its desk in pose k of warden.py, brought down to a person's height, the desk's own frame under it:
    its figure's things and its desk's."""
    import bpy
    import blend as B
    before = set(bpy.data.objects)
    raise_heads()
    warden_figure.build(k)
    down = bpy.data.objects.new("steward", None)
    bpy.context.scene.collection.objects.link(down)
    figure, desk = [], []
    for o in set(bpy.data.objects) - before - {down}:
        if o.type == "LIGHT":
            o.data.energy *= STEWARD ** 2                # (nearer by as much as it is smaller)
        elif o.type != "EMPTY":
            (figure if o.parent else desk).append(o)
        if o.parent is None:
            o.parent = down
    down.location, down.scale = (0, 0, STEWARD_UP), (STEWARD,) * 3
    w, d = DESK_SIZE
    started = set(bpy.data.objects)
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
    desk += [o for o in set(bpy.data.objects) - started if o.type != "EMPTY"]
    return figure, desk


def bridge_room():
    """The room's picture, with the Warden's desk, and the Warden's shadow but not the Warden."""
    shell()
    figure, _ = steward(0, _materials())
    for o in figure:
        o.visible_camera = False
    return dict(width=WIDTH, height=HEIGHT, samples=96)


def _alone(before, border, samples):
    import bpy
    for o in before:
        if o.type in ("MESH", "CURVE"):
            o.visible_camera = False
    assert bpy.context.scene.camera
    return dict(width=WIDTH, height=HEIGHT, samples=samples, clear=True, border=border)


def raise_heads():
    """Lifts the Warden's head in every pose: this camera looks down on it, and its peak would hide its eyes."""
    for pose in warden_figure.POSES:
        # (a head's pitch turns its face up as it grows, whatever warden.py says of it: 0.3 looks up)
        pose["pitch"] = 0.2 + 0.4 * pose.get("pitch", 0.0)


def bridge_warden(k):
    """The Warden in pose k of WARDEN_POSES, alone, lit by the bridge, what its desk hides of it clear."""
    import bpy
    shell()
    before = set(bpy.data.objects)
    _, desk = steward(WARDEN_POSES[k], _materials())
    for o in desk:
        o.is_holdout = True
    return _alone(before, WARDEN_BOX, 96)


def pilot_joints(what, k):
    """The stand-in's angles, in degrees: each leg's thigh and knee, each arm's swing and elbow, the head and trunk."""
    p = dict(thigh=[0.0, 0.0], knee=[2.0, 2.0], swing=[4.0, -4.0], elbow=[14.0, 14.0], nod=0.0, lean=2.0, breath=0.0)
    if what == "stand":
        p["breath"] = 0.012 * k
        p["nod"] = 2.0 * k
    elif what == "talk":
        p["nod"] = (2.0, 9.0, 4.0)[k]
        p["swing"] = [(12.0, 30.0, 22.0)[k], -4.0]
        p["elbow"] = [(40.0, 78.0, 62.0)[k], 14.0]
    else:
        for leg in (0, 1):
            a = 2 * math.pi * k / STEPS + leg * math.pi
            p["thigh"][leg] = 25.0 * math.sin(a) + 3.0
            p["knee"][leg] = 7.0 + 50.0 * max(0.0, math.cos(a - 0.25)) ** 1.6
            p["swing"][leg] = -22.0 * math.sin(a)
            p["elbow"][leg] = 26.0
        p["lean"] = 5.0
    return p


def stand_in(way, what, k):
    """The plain suit, its feet at the origin of its own space, facing -y before it is turned."""
    import bpy
    import blend as B
    from blend import pal
    from mathutils import Matrix, Vector
    before = set(bpy.data.objects)
    suit = B.mat("suit", pal("grey", 9), 0.9, bump=0.35, bscale=60, wear=pal("grey", 8), wscale=5, wamount=0.62, grain=0.3)
    joint = B.mat("suit_joint", pal("steel", 6), 0.8, bump=0.3, bscale=80, grain=0.3)
    hard = B.mat("suit_hard", pal("steel", 9), 0.45, 0.3, grain=0.2)
    boot = B.mat("suit_boot", pal("steel", 4), 0.7, bump=0.2, bscale=50)
    visor = B.mat("suit_visor", pal("grey", 1), 0.12, 0.2)
    p = pilot_joints(what, k)
    thigh, shin, ankle = 0.56, 0.52, 0.13

    def bar(a, b, r1, r2, m):
        a, b = Vector(a), Vector(b)
        d = b - a
        o = B.cyl((a + b) / 2, r1, d.length, m, verts=24, r2=r2)
        o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
        B.ball(a, r1, m, segs=20)
        B.ball(b, r2, m, segs=20)

    def down(deg):
        """The way a limb hangs that is swung `deg` forward."""
        return Vector((0.0, -math.sin(R(deg)), -math.cos(R(deg))))
    legs = []
    for leg in (0, 1):
        k1 = down(p["thigh"][leg]) * thigh
        k2 = k1 + down(p["thigh"][leg] - p["knee"][leg]) * shin
        legs.append((k1, k2))
    hip = max(-k2.z for _, k2 in legs) + ankle            # the lower foot is on the floor
    for leg, side in ((0, -1), (1, 1)):
        root = Vector((side * 0.15, 0.0, hip))
        k1, k2 = legs[leg]
        bar(root, root + k1, 0.155, 0.12, suit)
        bar(root + k1, root + k2, 0.115, 0.095, suit)
        B.ball(root + k1 + Vector((0, -0.05, 0)), 0.1, joint, scale=(1, 0.8, 1.1), segs=20)
        pitch = p["thigh"][leg] - p["knee"][leg]
        toe = max(-24.0, min(18.0, pitch))
        o = B.box(root + k2 + Matrix.Rotation(R(toe), 3, "X") @ Vector((0, -0.08, -0.05)), (0.2, 0.42, 0.17), boot, 0.05, rot=(R(toe), 0, 0))
        del o
        B.cyl(root + k2 + Vector((0, 0, 0.06)), 0.115, 0.1, joint, verts=20)
    bend = Matrix.Rotation(R(p["lean"]), 3, "X")
    waist = Vector((0, 0, hip))

    def trunk(x, y, z):
        return waist + bend @ Vector((x, y, z))
    rot = (R(p["lean"]), 0, 0)
    swell = 1.0 + p["breath"]
    B.ball(trunk(0, 0.0, 0.04), 1.0, suit, scale=(0.29, 0.21, 0.2), rot=rot)
    B.cyl(trunk(0, 0, 0.18), 0.25, 0.1, joint, rot=rot, verts=32, bevel=0.02).scale = (1.05, 0.8, 1)
    B.ball(trunk(0, 0.0, 0.47), 1.0, suit, scale=(0.34 * swell, 0.24 * swell, 0.33), rot=rot)
    B.box(trunk(0, 0.27, 0.46), (0.44, 0.2, 0.56), hard, 0.06, rot=rot)                 # the pack
    B.box(trunk(0, -0.235, 0.43), (0.24, 0.07, 0.17), hard, 0.025, rot=rot)              # the box on the chest
    B.cyl(trunk(0, 0, 0.76), 0.2, 0.08, hard, rot=rot, verts=36, bevel=0.015)            # the collar's ring
    turn = Matrix.Rotation(R(p["lean"] + p["nod"]), 3, "X")
    neck = trunk(0, 0, 0.78)
    skull = neck + turn @ Vector((0, 0, 0.2))
    B.ball(skull, 0.255, suit, scale=(1, 1.04, 1.04), segs=48)
    glass = B.ball(skull + turn @ Vector((0, -0.065, 0.01)), 0.225, visor, scale=(0.98, 0.98, 0.82), segs=48)
    glass.rotation_euler = turn.to_euler()
    for s in (-1, 1):
        B.cyl(skull + turn @ Vector((s * 0.25, 0.02, 0.0)), 0.075, 0.06, hard, rot=(0, R(90), 0), verts=20, bevel=0.01)
    for arm, side in ((0, -1), (1, 1)):
        sh = trunk(side * 0.36, 0, 0.63)
        out = Matrix.Rotation(R(side * -9), 3, "Y")
        up = out @ down(p["swing"][arm]) * 0.42
        fore = out @ down(p["swing"][arm] + p["elbow"][arm]) * 0.38
        B.ball(sh, 0.135, joint, segs=24)
        bar(sh, sh + up, 0.115, 0.095, suit)
        bar(sh + up, sh + up + fore, 0.095, 0.08, suit)
        B.cyl(sh + up + fore * 0.98, 0.095, 0.07, joint, verts=20).rotation_euler = fore.to_track_quat("Z", "Y").to_euler()
        B.ball(sh + up + fore * 1.2, 0.095, boot, scale=(0.75, 1, 1.05), segs=20)
    root = bpy.data.objects.new("stand_in", None)
    bpy.context.scene.collection.objects.link(root)
    for o in set(bpy.data.objects) - before:
        if o.parent is None and o is not root:
            o.parent = root
    root.rotation_euler = (0, 0, {"s": 0.0, "e": R(90), "n": R(180)}[way])
    return root


def bridge_pilot(k):
    """The stand-in's frame k, alone, at the front of the floor in the bridge's light."""
    import bpy
    import blend as B
    from blend import pal
    B.world(pal("warden", 8), 0.35)
    floor = B.box((0, 0, -0.05), (30, 34, 0.1), B.mat("floor", pal("steel", 5), 0.6, 0.3))
    light()
    B.lamp((-3.0, NEAR - 5.0, 5.0), 110, pal("glow", 29), kind="AREA", size=3.0, rot=(R(55), 0, R(-30)))
    B.camera(EYE, rot=(R(90 - DOWN), 0, 0), lens=LENS)
    before = set(bpy.data.objects)
    way, what, step, _ = PILOT_FRAMES[k]
    stand_in(way, what, step).location = (0, NEAR, 0)
    del floor
    fx, fy = at(0, NEAR)
    return _alone(before, (fx - PILOT_FEET[0], fy - PILOT_FEET[1], PILOT_BOX[0], PILOT_BOX[1]), 48)


SCENES = {"bridge_room": bridge_room}
for _k in range(len(WARDEN_POSES)):
    SCENES["bridge_warden.%d" % _k] = lambda k=_k: bridge_warden(k)
for _k in range(len(PILOT_FRAMES)):
    SCENES["bridge_pilot.%d" % _k] = lambda k=_k: bridge_pilot(k)


def main():
    game = sys.argv[-1]
    wrong = 0
    for name, make in FILES.items():
        path, want = os.path.join(game, name), text(make()) + "\n"
        if "--check" in sys.argv[1:-1]:
            have = open(path, encoding="utf-8").read() if os.path.exists(path) else None
            if have != want:
                print("%s is not what tools/bridge_room.py writes" % name)
                wrong = 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(want)
    with open(os.path.join(game, "scripts", "bridge.lua"), encoding="utf-8") as f:
        script = f.read()
    if "local AT_DESK = { %d, %d }" % tuple(at(*DESK)) not in script:
        print("scripts/bridge.lua's AT_DESK is not %s, where the pilot stands at the desk" % at(*DESK))
        wrong = 1
    for name in PILOTS:
        if '"%s"' % name not in script:
            print("scripts/bridge.lua does not name the pilot %s" % name)
            wrong = 1
    return wrong


if __name__ == "__main__":
    sys.exit(main())
