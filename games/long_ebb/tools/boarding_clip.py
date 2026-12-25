"""Puts the renders of tools/boarding_rooms.py on the game's palette and has a pilot walk through them.

    python3 tools/boarding_clip.py <renders dir> <out dir> stills        # the rooms, empty and with who is in them
    python3 tools/boarding_clip.py <renders dir> <out dir> clip          # the whole way, there and back (boarding.mp4)

The pilot and the automatons are the game's own sprites (the pilot's sheet through a scheme of pilot.json, whose entries
are left as they are), drawn at the size the ark's bridge draws them. Needs numpy, scipy, Pillow and ffmpeg."""
import json
import math
import os
import subprocess
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, median_filter

import boarding_rooms as way
import bridge_room as room
import quantise as Q
from pictures import bloom

GAME = os.path.join(HERE, "..")
P = Q.pal()
FPS = 30
TICKS = 70                # the game's to a second
PACE = room.PILOT_SPEED / room.unit(room.NEAR)      # units of the floor to a second


def picture(src, name, first=None, room_of=None):
    """A render on the palette. The ark's is cooled as her bridge's is (pictures.bridge_room). With `first`, whatever
    has not moved since that render is taken from it, so that nothing crawls as a hatch opens."""
    rgb = Q.read_rgba(os.path.join(src, name + ".png"), (room.WIDTH, room.HEIGHT))[..., :3].copy()
    name = room_of or name                            # (the room it is of, where its file is named otherwise)
    if name.startswith("tug_bridge"):                 # (past the cut ends of its side walls a sliver of the views outside shows)
        for e in (-1, 1):
            x, y = e * (way.SIDE + 0.3), way.REAR - 0.15
            rgb[polygon([room.seen(x, y, -0.02), room.seen(x, y, 3.7), room.seen(3 * x, y, 3.7), room.seen(3 * x, y, -0.02)])] = 0
    if name.startswith("tug_lock"):                   # (and over the wall the top of the tube beyond it)
        y, z = way.LOCK["y"] + 0.43, way.ROOM["z"] + 0.07
        rgb[polygon([room.seen(way.ROOM["x0"] - 0.6, y, z), room.seen(0.2, y, z), room.seen(0.2, y, 9.0), room.seen(way.ROOM["x0"] - 0.6, y, 9.0)])] = 0
    if name.startswith("tug"):                        # (the cut tops of its walls: plain and dark, whatever colour the light on them has)
        if name.startswith("tug_bridge"):
            z, e, y0, y1 = way.CEILING + 0.06, way.SIDE + 0.15, way.REAR - 0.15, way.FRONT + 0.32
            tops = [((-e, y0), (-e, y1)), ((e, y0), (e, y1)), ((-e, way.FRONT + 0.15), (e, way.FRONT + 0.15))]
        else:
            z, e0, e1 = way.ROOM["z"] + 0.06, way.ROOM["x0"] - 0.15, way.ROOM["x1"] + 0.15
            tops = [((e0, -9.0), (e0, way.LOCK["y"] + 0.4)), ((e1, -9.0), (e1, way.HULL[-1][1] + 0.4))]
        for (xa, ya), (xb, yb) in tops:
            u, v = (0.19, 0.0) if xa == xb else (0.0, 0.19)
            top = polygon([room.seen(xa - u, ya - v, z), room.seen(xb - u, yb - v, z), room.seen(xb + u, yb + v, z), room.seen(xa + u, ya + v, z)])
            if name.startswith("tug_lock"):           # (not the rails of the hoist, which stand before it)
                top[:, int(room.seen(way.ROOM["x1"] - 0.3, way.LANDED[1] - 0.6, 2.0)[0]):int(room.seen(way.ROOM["x1"] + 0.1, way.LANDED[1], 7.0)[0])] &= xa < 0
            grey = np.minimum(rgb.mean(axis=-1, keepdims=True), 0.2)
            rgb = np.where(top[..., None], grey * np.array([0.8, 0.95, 1.2], dtype=np.float32), rgb)
    if first is not None:
        moved = gaussian_filter(np.abs(rgb - first).max(axis=-1), 1.5) > 0.014
        rgb = np.where(moved[..., None], rgb, first)
    ours = rgb
    # (Warm light on blue steel is a dull olive, and the palette's nearest is a strong green: such a grey is made plain.)
    most, least = rgb.max(axis=-1), rgb.min(axis=-1)
    plain = np.clip((0.42 - (most - least) / np.maximum(most, 0.02)) / 0.12, 0, 1) * (rgb[..., 1] >= rgb[..., 2]) * np.clip((rgb[..., 1] / np.maximum(rgb[..., 0], 0.02) - 0.9) / 0.06, 0, 1)
    rgb = rgb + (rgb.mean(axis=-1, keepdims=True) - rgb) * plain[..., None]
    top = rgb.max(axis=-1, keepdims=True)
    dull = np.clip(6.0 - 7.0 * top, 0, 1) * np.clip(1.6 - 3.2 * (top - rgb.min(axis=-1, keepdims=True)) / np.maximum(top, 0.02), 0, 1)
    # (The tug's faded rust paint is dull as well, but warm: it is not cooled.)
    r, g, b = (np.maximum(rgb[..., c:c + 1], 0.02) for c in range(3))
    if name.startswith("tug"):
        dull = dull * (1 - np.clip((r / b - 1.12) / 0.1, 0, 1) * np.clip((0.92 - g / r) / 0.04, 0, 1))
    rgb = rgb * (1 + dull * (np.array([0.74, 0.98, 1.26] if name.startswith("ark") else [0.86, 0.99, 1.14], dtype=np.float32) - 1))
    # (Of the lightest greens only what a green lamp needs.)
    first, count = P["ramps"]["sesh"]
    allowed = Q.entries(P, without=["grey", "warden", "sesh", "vellid"]) + list(range(first + 12, first + count))
    return Q.quantise(bloom(rgb, 0.8, 0.35), sorted(allowed), dither=0.03, p=P), ours


class Sprite:
    def __init__(self, name, scheme=None):
        with open(os.path.join(GAME, "sprites", name + ".json"), encoding="utf-8") as f:
            self.set = json.load(f)
        self.sheet = Q.read_indexed(os.path.join(GAME, "sprites", self.set["sheet"]))
        if scheme is not None:
            with open(os.path.join(GAME, "pilot.json"), encoding="utf-8") as f:
                suit = next(s for s in json.load(f)["suits"] if s["costume"] == name)
            table = np.arange(256, dtype=np.uint8)
            for key, (first, count) in suit["ramps"].items():
                table[first:first + count] = suit["schemes"][scheme]["colours"][key]
            self.sheet = table[self.sheet]
        self.tags = dict(self.set["tags"])
        for tag, t in list(self.tags.items()):
            if "mirror_as" in t:
                self.tags.setdefault(t["mirror_as"], dict(t, mirrored=True))

    def long(self, tag):
        t = self.tags[tag]
        return sum(f["ticks"] for f in self.set["frames"][t["from"]:t["to"] + 1])

    def frame(self, tag, ticks):
        t = self.tags[tag]
        run = self.set["frames"][t["from"]:t["to"] + 1]
        ticks = ticks % sum(f["ticks"] for f in run)
        for f in run:
            if ticks < f["ticks"]:
                break
            ticks -= f["ticks"]
        x, y, w, h = f["cut"]
        cut, (ox, oy) = self.sheet[y:y + h, x:x + w], f["origin"]
        return (cut[:, ::-1], w - ox, oy) if t.get("mirrored") else (cut, ox, oy)

    def draw(self, onto, tag, ticks, at, clip=None):
        """Draws a frame with its feet at a place of the floor, as large as the room has it there."""
        cut, ox, oy = self.frame(tag, ticks)
        k = room.unit(at[1]) / room.unit(room.NEAR)
        px, py = room.seen(*at)
        x0, y0 = int(round(px - ox * k)), int(round(py - oy * k))
        w, h = int(round(cut.shape[1] * k)), int(round(cut.shape[0] * k))
        cols = np.minimum((np.arange(w) / k).astype(int), cut.shape[1] - 1)
        rows = np.minimum((np.arange(h) / k).astype(int), cut.shape[0] - 1)
        part = cut[rows][:, cols]
        X0, Y0, X1, Y1 = max(0, x0), max(0, y0), min(onto.shape[1], x0 + w), min(onto.shape[0], y0 + h)
        if X0 >= X1 or Y0 >= Y1:
            return
        part = part[Y0 - y0:Y1 - y0, X0 - x0:X1 - x0]
        there = part > 0
        if clip is not None:
            there &= clip[Y0:Y1, X0:X1]
        onto[Y0:Y1, X0:X1][there] = part[there]


def polygon(pts):
    im = Image.new("1", (room.WIDTH, room.HEIGHT))
    ImageDraw.Draw(im).polygon(pts, fill=1)
    return np.array(im)


def doorway(which):
    """What of the picture is seen through a room's hatch, or the elevator's door: who is beyond it shows only there."""
    if which == "ark_lock":
        return polygon([room.seen(a, way.ARK_WALL - 0.2, max(b, -0.4)) for a, b in way.eight(way.GATE["half"], way.GATE["z"])])
    d, y = (way.LOCK, way.LOCK["y"]) if which == "tug_lock" else (way.CAR, room.BULKHEAD - 0.15)
    x, w, h = d["x"], d["w"], d["h"]
    return polygon([room.seen(*p) for p in ((x - w / 2, y, -0.4), (x + w / 2, y, -0.4), (x + w / 2, y, h), (x - w / 2, y, h))])


class Hoist:
    """The tug's hoist as it moves: cut from a picture with it and one without."""

    def __init__(self, src, name, there, gone, at):
        self.at, self.picture, self.gone = at, there, gone
        half = way.HOIST["w"] / 2
        (x, y), k = at, half + 0.12
        near = np.abs(Rooms.raw(src, name[0]) - Rooms.raw(src, name[1])).max(axis=-1) > 0.028
        body = [room.seen(x + a * half, y + b * half, 0.12) for a, b in ((-1, 1), (1, 1), (1, -1))]
        body += [room.seen(x + half, y - half, -0.05), room.seen(x - half, y - half, -0.05), room.seen(x - half, y - half, 0.12)]
        around = [room.seen(*p) for p in ((x - k, y - k, -0.05), (x + k, y - k, -0.05), (x + k, y + k, 2.1), (x - k, y + k, 2.1))]
        self.mask = (median_filter(near, size=3) & polygon(around)) | polygon(body)

    def draw(self, z, clip=None):
        """The room with the hoist `z` above where it stands."""
        out = self.gone.copy()
        (x0, y0), (x1, y1) = room.seen(*self.at), room.seen(*self.at, z)
        dx, dy = int(round(x1 - x0)), int(round(y1 - y0))
        rows, cols = np.nonzero(self.mask)
        r, c = rows + dy, cols + dx
        ok = (r >= 0) & (r < room.HEIGHT) & (c >= 0) & (c < room.WIDTH)
        rows, cols, r, c = rows[ok], cols[ok], r[ok], c[ok]
        if clip is not None:
            ok = clip[r, c]
            rows, cols, r, c = rows[ok], cols[ok], r[ok], c[ok]
        out[r, c] = self.picture[rows, cols]
        return out


class Rooms:
    def __init__(self, src, steps=True, only=None):
        """`only`: the rooms there are renders of, where not all are wanted."""
        self.through, self.at, self.hoist = {}, {}, {}
        base = {}
        if only is None or "tug_bridge" in only:
            self.bridge(src)
        for name in ("tug_lock", "ark_lock", "ark_elevator"):
            if only is not None and name not in only:
                continue
            if name == "ark_elevator":                    # (it starts as the ark's room is with her hatch open)
                shut, first = self.at["ark_lock"][-1], base["ark_lock"]
            else:
                shut, first = picture(src, name + ".0")
            # What is seen through the hatch at each step: where the picture is already as it is with the hatch open.
            door, wide = doorway(name), self.raw(src, "%s.%d" % (name, way.STEPS))
            ks = range(1, way.STEPS + 1) if steps else (way.STEPS,)
            self.through[name] = [np.zeros_like(door)]
            for k in ks:
                same = np.abs(self.raw(src, "%s.%d" % (name, k)) - wide).max(axis=-1) < 0.07
                self.through[name].append(door & median_filter(same, size=9))
            made = [picture(src, "%s.%d" % (name, k), first) for k in ks]
            self.at[name], base[name] = [shut] + [m[0] for m in made], made[-1][1]
            if name == "tug_lock":
                gone = picture(src, "tug_lock_up", first)[0]
                self.hoist[name] = Hoist(src, ("tug_lock.0", "tug_lock_up"), shut, gone, way.LANDED)
        self.wall = {"tug_lock": way.LOCK["y"], "ark_lock": way.ARK_WALL, "ark_elevator": room.BULKHEAD + 0.1}
        # The crates in the ark's room hide who passes behind them.
        self.clear = np.ones((room.HEIGHT, room.WIDTH), dtype=bool)
        for cx, cy, cz, w, d, h, turn in way.CRATES:
            a = math.radians(turn)
            at = [(cx + u * w / 2 * math.cos(a) - v * d / 2 * math.sin(a), cy + u * w / 2 * math.sin(a) + v * d / 2 * math.cos(a))
                  for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            for i in range(4):
                (x0, y0), (x1, y1) = at[i], at[(i + 1) % 4]
                self.clear &= ~polygon([room.seen(x0, y0, cz), room.seen(x1, y1, cz), room.seen(x1, y1, cz + h), room.seen(x0, y0, cz + h)])
            self.clear &= ~polygon([room.seen(x, y, cz + h) for x, y in at])
        self.pilot = Sprite("bridge_pilot_1", 0)
        self.fitter, self.porter = Sprite("automaton_fitter"), Sprite("automaton_porter")
        self.loaded, self.part = Sprite("automaton_porter_loaded"), Sprite("automaton_part")

    def bridge(self, src):
        there, first = picture(src, "tug_bridge")
        self.at["tug_bridge"] = [there]
        gone = picture(src, "tug_bridge_down", first)[0]
        # Who goes down by the bridge's hoist passes behind the sill of its back wall.
        x, half, y = way.HOIST["x"], way.HOIST["w"] / 2 + 0.3, way.REAR - 0.12
        self.sill = ~polygon([room.seen(*p) for p in ((x - half - 0.4, y, -0.02), (x + half, y, -0.02), (x + half, y, 0.16), (x + half, y + 0.24, 0.16),
                                                      (x - half - 0.4, y + 0.24, 0.16), (x - half - 0.4, y, 0.16))])
        self.hoist["tug_bridge"] = Hoist(src, ("tug_bridge", "tug_bridge_down"), there, gone, (way.HOIST["x"], way.HOIST["y"]))

    @staticmethod
    def raw(src, name):
        return Q.read_rgba(os.path.join(src, name + ".png"), (room.WIDTH, room.HEIGHT))[..., :3]

    def crew(self, t):
        """The ark's two automatons at `t` seconds: the fitter at its panel, the porter taking a part to it and later
        taking it away again."""
        ends = way.PORTER
        there = math.dist(*ends) / (room.AUTOMATON_SPEED / room.unit(room.NEAR))
        raised, put, rest = self.porter.long("lift_e") / TICKS, self.porter.long("set_e") / TICKS, 1.5
        leg = raised + there + put + rest
        out = [(self.fitter, "work_nw", t, way.FITTER[0])]
        back, t = int(t // leg) % 2, t % leg
        a, b = ends[::-1] if back else ends
        if t < raised:
            return out + [(self.porter, "lift_e", t, a)]
        if t < raised + there:
            f = (t - raised) / there
            return out + [(self.loaded, "walk_w" if back else "walk_e", t, tuple(p + (q - p) * f for p, q in zip(a, b)))]
        t -= raised + there
        if t < put:
            return out + ([(self.part, "stand_e", 0, b)] if t > 40 / TICKS else []) + [(self.porter, "set_e", t, b)]
        return out + [(self.part, "stand_e", 0, b), (self.porter, "stand_e", t, b)]

    def show(self, name, k, pilot=None, t=0.0, hoist=0.0):
        """A frame: a room, how far its hatch is open, the pilot's (tag, seconds, place), how high the hoist is above the deck."""
        clip = self.sill if name == "tug_bridge" else None
        idx = self.hoist[name].draw(hoist, clip) if hoist else self.at[name][k].copy()
        them = self.crew(t) if name.startswith("ark") else []
        if pilot:
            them.append((self.pilot,) + pilot)
        for who, tag, s, at in sorted(them, key=lambda a: -a[3][1]):
            beyond = who is self.pilot and name in self.wall and at[1] > self.wall[name] - 0.2
            shown = self.through[name][k] if beyond else clip if hoist else None
            if name.startswith("ark") and at[1] > way.CRATES[0][1]:
                shown = self.clear if shown is None else shown & self.clear
            who.draw(idx, tag, s * TICKS, at, shown)
        return idx


def facing(dx, dy):
    return ("e" if dx > 0 else "w") if abs(dx) > abs(dy) * 1.2 else ("n" if dy > 0 else "s")


def script():
    """The way there and back, second by second: (room, the hatch's step, the pilot, how dark, the hoist's height)."""
    out = []
    dt = 1.0 / FPS

    def add(name, k, pilot, seconds, dark=lambda f: 0.0, hoist=lambda f: 0.0):
        n = max(1, int(round(seconds * FPS)))
        for i in range(n):
            out.append((name, k(i / n) if callable(k) else k, pilot(i * dt) if callable(pilot) else pilot, dark(i / n), hoist(i / n)))

    def walk(name, k, points):
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            long = math.hypot(x1 - x0, y1 - y0)
            tag, secs = "walk_" + facing(x1 - x0, y1 - y0), long / PACE
            before = len(out)
            add(name, k, lambda s: (tag, s + before * dt, (x0 + (x1 - x0) * s / secs, y0 + (y1 - y0) * s / secs)), secs)

    def stand(name, k, way_, at, seconds, dark=lambda f: 0.0):
        add(name, k, lambda s: ("stand_" + way_, s, at), seconds, dark)

    def ride(name, way_, at, z0, z1, seconds):
        """On the hoist from one height to another; it starts and stops gently at the deck."""
        def high(f):
            f = 1 - (1 - f) ** 1.6 if z1 == 0 else f ** 1.6
            return z0 + (z1 - z0) * f
        add(name, 0, lambda s: ("stand_" + way_, s, (*at, 0.1 + high(s / seconds))), seconds, hoist=high)

    def cut(name):                                    # (a short dark between two rooms, as the game has between its own)
        add(name, 0, None, 0.12, lambda f: 1.0)
    top = way.STEPS

    def opening(f):
        return int(round(top * f))

    def closing(f):
        return top - int(round(top * f))
    a, b, c = (way.WALKS[n] for n in ("tug_bridge", "tug_lock", "ark_lock"))
    low, high = -6.2, 7.6                             # (as far as the hoist is seen from each room)
    stand("tug_bridge", 0, "s", a[0], 1.2, lambda f: max(0.0, 1 - 3 * f))
    walk("tug_bridge", 0, a)
    stand("tug_bridge", 0, "s", a[-1], 0.4)
    ride("tug_bridge", "s", a[-1], 0, low, 2.6)
    cut("tug_bridge")
    ride("tug_lock", "s", b[0], high, 0, 2.8)
    stand("tug_lock", 0, "s", b[0], 0.3)
    walk("tug_lock", 0, b[:4])
    stand("tug_lock", 0, "n", b[3], 0.4)
    stand("tug_lock", opening, "n", b[3], 1.6)
    stand("tug_lock", top, "n", b[3], 0.5)
    walk("tug_lock", top, b[3:])
    stand("tug_lock", top, "n", b[4], 0.3)
    cut("tug_lock")
    stand("ark_lock", 0, "s", c[0], 1.0)
    stand("ark_lock", opening, "s", c[0], 1.4)
    walk("ark_lock", top, c[:4])
    stand("ark_lock", top, "n", c[3], 0.3)
    stand("ark_elevator", opening, "n", c[3], 0.8)
    walk("ark_elevator", top, c[3:])
    stand("ark_elevator", top, "s", c[4], 0.4)
    stand("ark_elevator", closing, "s", c[4], 0.8)
    add("ark_lock", top, None, 0.9, lambda f: max(0.0, 2 * f - 1))
    add("ark_lock", top, None, 0.6, lambda f: 1.0)
    # and back
    c, b, a = c[::-1], b[::-1], a[::-1]
    add("ark_lock", top, None, 0.6, lambda f: max(0.0, 1 - 2 * f))
    stand("ark_elevator", opening, "s", c[0], 0.8)
    walk("ark_elevator", top, c[:2])
    stand("ark_elevator", closing, "s", c[1], 0.6)
    walk("ark_lock", top, c[1:])
    stand("ark_lock", closing, "n", c[-1], 1.4)
    cut("ark_lock")
    stand("tug_lock", 0, "s", b[0], 0.4)
    stand("tug_lock", opening, "s", b[0], 1.6)
    walk("tug_lock", top, b[:2])
    stand("tug_lock", closing, "n", b[1], 1.6)
    walk("tug_lock", 0, b[1:])
    stand("tug_lock", 0, "s", b[-1], 0.4)
    ride("tug_lock", "s", b[-1], 0, high, 2.8)
    cut("tug_lock")
    ride("tug_bridge", "s", a[0], low, 0, 2.6)
    walk("tug_bridge", 0, a)
    stand("tug_bridge", 0, "s", a[-1], 1.4, lambda f: max(0.0, 3 * f - 2))
    return out


def main():
    src, out, what = sys.argv[1:4]
    os.makedirs(out, exist_ok=True)
    rooms = Rooms(src, steps=what == "clip")
    if what == "stills":
        def keep(name, idx):
            Q.write_indexed(os.path.join(out, name + ".png"), idx, P, clear=False)
        w = way.WALKS
        for name in ("tug_bridge", "tug_lock", "ark_lock"):
            keep("empty_%s" % name, rooms.at[name][0])
            if len(rooms.at[name]) > 1:
                keep("empty_%s_open" % name, rooms.at[name][-1])
        keep("1_tug_bridge", rooms.show("tug_bridge", 0, ("stand_s", 0, w["tug_bridge"][0])))
        keep("2_tug_bridge_lift_going_down", rooms.show("tug_bridge", 0, ("stand_s", 0, (*w["tug_bridge"][-1], -1.5)), hoist=-1.6))
        keep("3_tug_airlock_room_lift_arrives", rooms.show("tug_lock", 0, ("stand_s", 0, (*way.LANDED, 1.9)), hoist=1.8))
        keep("4_tug_airlock_room_open", rooms.show("tug_lock", -1, ("stand_n", 0, w["tug_lock"][3])))
        keep("5_ark_airlock_closed", rooms.show("ark_lock", 0, None, 2.2))
        keep("6_ark_airlock_open", rooms.show("ark_lock", -1, ("stand_s", 0, (0.0, 7.0)), 2.2))
        keep("7_ark_elevator", rooms.show("ark_elevator", -1, ("walk_n", 0.3, (way.CAR["x"], 2.6)), 2.6))
        return
    path = os.path.join(out, "boarding.mp4")
    ff = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "1920x1080", "-r", str(FPS),
                           "-i", "-", "-vf", "scale=1280:720:flags=area", "-c:v", "libx264", "-crf", "19", "-pix_fmt", "yuv420p",
                           "-movflags", "+faststart", path], stdin=subprocess.PIPE)
    shots = script()
    for i, (name, k, pilot, dark, hoist) in enumerate(shots):
        rgb = Q.to_rgb(rooms.show(name, k, pilot, i / FPS, hoist), P)
        if dark:
            rgb = (rgb * (1.0 - dark)).astype(np.uint8)
        ff.stdin.write(rgb.tobytes())
    ff.stdin.close()
    if ff.wait():
        raise SystemExit("ffmpeg failed")
    print("%s: %.1f seconds" % (path, len(shots) / FPS))


if __name__ == "__main__":
    main()
