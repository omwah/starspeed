"""The engine room's backdrop: the tug's machines seen from above, built in Blender, all in code.

rooms.py calls engine_room() for `room_back`. The room is one mechanism rather than five cabinets: the
drive's coil ring aft (left) round its reactor hub, the cell bank beside it, the lance's bench along the
top towards the bow, the screens' six-sided frame amidships and the eyes' mount forward of it, joined by
pipe runs, bus conduits and cable looms. Under the cell bank is the case of the hull's gauge, which the game draws. Every socket is a bolted mounting for its kind of part, and its
well is where places.ROOM puts it (units of a 960 x 540 screen), so the parts the game draws sit in them.
"""
import math
import random

import blend as B
from blend import pal
import places

R = math.radians


def materials(M):
    """The room's own materials, added to the common ones."""
    M = dict(M)
    M.update({
        "deck": B.mat("deck", pal("steel", 6), 0.7, 0.25, bump=0.35, bscale=28, wear=pal("grey", 1), wscale=2.6,
                      wamount=0.62, grain=0.45),
        "deck_b": B.mat("deck_b", pal("steel", 7), 0.7, 0.25, bump=0.35, bscale=24, wear=pal("grey", 2), wscale=3.4,
                        wamount=0.64, grain=0.45),
        "deck_c": B.mat("deck_c", pal("steel", 5), 0.75, 0.2, bump=0.4, bscale=30, wear=pal("paint", 2), wscale=4.2,
                        wamount=0.66, grain=0.45),
        "pit": B.mat("pit", pal("steel", 2), 0.75, 0.2, bump=0.3, bscale=30, grain=0.4),
        "iron": B.mat("iron", pal("grey", 5), 0.55, 0.7, bump=0.4, bscale=55, wear=pal("grey", 2), wscale=4.0,
                      wamount=0.6, grain=0.4),
        "iron_light": B.mat("iron_light", pal("grey", 8), 0.5, 0.7, bump=0.3, bscale=60, grain=0.3),
        "copper": B.mat("copper", pal("paint", 9), 0.4, 0.8, wear=pal("sesh", 6), wscale=9.0, wamount=0.66, grain=0.25),
        "tank": B.mat("tank", pal("ice", 7), 0.5, 0.2, wear=pal("steel", 5), wscale=6.0, wamount=0.6, bump=0.15,
                      grain=0.3),
        "housing": B.mat("housing", pal("ice", 5), 0.5, 0.35, wear=pal("steel", 4), wscale=7.0, wamount=0.6,
                         bump=0.2, grain=0.3),
        "red": B.mat("red", pal("stop", 3), 0.5, 0.1, wear=pal("stop", 1), wscale=10.0, wamount=0.62),
        "face": B.mat("face", pal("grey", 14), 0.6, emit=0.25),
        "glass": B.mat("glass", pal("ice", 9), 0.15, 0.4, emit=0.5, ecol=pal("signal", 10)),
        "ember": B.glow("ember", pal("glow", 21), 6.0),
        "core": B.glow("core", pal("glow", 20), 3.0),
        "ember_dim": B.glow("ember_dim", pal("glow", 17), 3.0),
        "cyan": B.glow("cyan", pal("signal", 12), 5.0),
        "beam": B.glow("beam", pal("stop", 4), 4.0),
        "green": B.glow("green", pal("go", 5), 4.0),
    })
    return M


class Maker:
    """The solids the machines are made of, placed in the screen's units on a blend.Panel."""

    def __init__(self, panel, mats):
        self.P, self.M, self.s = panel, mats, panel.s
        self.fans = []  # each fan built: (x, y, r, its blades)

    def disc(self, x, y, r, z, depth, m, bevel=1.0, verts=48, hole=0.0, turn=0.0):
        """A round (or, with few `verts`, a many-sided) plate whose top is at z; `hole` bores it through."""
        a = self.P.at(x, y)
        zc = (z - depth / 2) * self.s
        o = B.cyl((a[0], a[1], zc), r * self.s, depth * self.s, m, rot=(0, 0, R(turn)), verts=verts,
                  bevel=bevel * self.s, smooth=verts > 12)
        if hole:
            B.cut(o, (a[0], a[1], zc), (0, 0, (depth + 10) * self.s), round_radius=hole * self.s)
        return o

    def rbox(self, x, y, length, width, z, depth, m, a, bevel=0.5):
        """A box about (x, y) whose length lies `a` degrees clockwise from straight up."""
        cx, cy, _ = self.P.at(x, y)
        return B.box((cx, cy, (z - depth / 2) * self.s), (length * self.s, width * self.s, depth * self.s), m,
                     bevel * self.s, rot=(0, 0, R(90 - a)))

    def torus(self, x, y, z, major, minor, m):
        return B.torus(self.P.at(x, y, z), major * self.s, minor * self.s, m)

    def dome(self, x, y, z, r, m, flat=0.6):
        return B.ball(self.P.at(x, y, z), r * self.s, m, scale=(1, 1, flat), segs=32)

    def collar(self, x, y, z, r, length, m, along):
        """A flange round a pipe that runs `along` degrees clockwise from straight up."""
        return B.cyl(self.P.at(x, y, z), r * self.s, length * self.s, m, rot=(0, math.pi / 2, R(90 - along)),
                     verts=20, bevel=0.4 * self.s)

    def pipe(self, pts, r, z, m, strip=None, flange=None, every=0.0):
        """A pipe through the points, with ball elbows; `strip` is a lit line along its top, `flange` the
        material of collars at its ends and, with `every`, along its runs."""
        P = self.P
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            P.bar(x0, y0, x1, y1, z, r, m)
            if strip is not None:
                P.bar(x0, y0, x1, y1, z + r * 0.8, r * 0.36, strip)
            if flange is not None:
                length = math.hypot(x1 - x0, y1 - y0)
                along = math.degrees(math.atan2(x1 - x0, -(y1 - y0)))
                at = [min(4.0, length / 2), max(length - 4.0, length / 2)]
                if every:
                    n = int(length // every)
                    at += [length * (i + 1) / (n + 1) for i in range(n)]
                for t in at:
                    f = t / length
                    self.collar(x0 + (x1 - x0) * f, y0 + (y1 - y0) * f, z, r * 1.45, 2.6, flange, along)
        for x, y in pts[1:-1]:
            B.ball(P.at(x, y, z), r * 1.25 * self.s, flange or m, segs=24)

    def studs(self, x, y, radius, count, z, m, r=1.8, first=0.0):
        """Bolt heads in a ring."""
        for k in range(count):
            a = R(first + 360.0 * k / count)
            self.P.stud(x + radius * math.sin(a), y - radius * math.cos(a), z, r, m)

    def fan(self, x, y, r, turn=0.0):
        """A vent fan in a round shroud, under a guard."""
        M = self.M
        self.disc(x, y, r + 7, 9, 9, M["iron"], hole=r, bevel=1.5)
        self.disc(x, y, r + 0.5, 1.5, 1, M["black"], bevel=0)
        blades = [B.box((0, 0, 0), (r * 0.8 * self.s, r * 0.5 * self.s, 0.9 * self.s), M["steel_light"], 0.3 * self.s)
                  for _ in range(places.ROOM_FAN_BLADES)]
        self.fans.append((x, y, r, blades))
        self.turn_fan(len(self.fans) - 1, turn)
        self.disc(x, y, r * 0.3, 8.5, 7, M["brass"], bevel=1.5)
        self.torus(x, y, 9, r * 0.66, 0.9, M["steel_light"])
        for a in (45, 135):
            dx, dy = r * math.sin(R(a)), r * math.cos(R(a))
            self.P.bar(x - dx, y + dy, x + dx, y - dy, 9, 0.9, M["steel_light"])
        self.studs(x, y, r + 3.6, 8, 9, M["steel_light"], 1.5, 22.5)

    def turn_fan(self, fan, turn):
        """Stands a fan's blades with the first `turn` degrees clockwise from straight up; nothing else of it
        moves."""
        x, y, r, blades = self.fans[fan]
        for k, blade in enumerate(blades):
            a = turn + k * 360.0 / len(blades)
            bx, by = x + r * 0.58 * math.sin(R(a)), y - r * 0.58 * math.cos(R(a))
            blade.location = self.P.at(bx, by, 4.5)
            blade.rotation_euler = (R(14), 0, R(90 - a))

    def gauge(self, x, y, r, needle, z=6.0):
        """A brass pressure gauge with a pale face and a red needle."""
        M = self.M
        self.disc(x, y, r, z + 5, 5 + z, M["brass"], bevel=1.0, verts=32)
        self.disc(x, y, r * 0.78, z + 5.4, 0.6, M["face"], bevel=0, verts=32)
        nx, ny = x + r * 0.32 * math.sin(R(needle)), y - r * 0.32 * math.cos(R(needle))
        self.rbox(nx, ny, r * 0.7, 1.1, z + 6.2, 0.6, M["red"], needle, 0)
        self.P.stud(x, y, z + 5.6, 1.2, M["black"], 1.0)

    def valve(self, x, y, z, r):
        """A red hand wheel on a pipe."""
        M = self.M
        self.torus(x, y, z, r, 1.5, M["red"])
        for a in (30, 150, 270):
            dx, dy = r * math.sin(R(a)), r * math.cos(R(a))
            self.P.bar(x, y, x + dx, y - dy, z, 1.0, M["red"])
        self.P.stud(x, y, z, 2.6, M["brass"], 2.0)

    def tank(self, x0, x1, y, r, m):
        """A coolant tank lying on its side in two saddles, with a sight glass along its top."""
        M = self.M
        self.P.bar(x0 + r * 0.5, y, x1 - r * 0.5, y, r + 1, r, m)
        for x in (x0 + r * 0.5, x1 - r * 0.5):
            B.ball(self.P.at(x, y, r + 1), r * self.s, m, scale=(0.5, 1, 1), segs=32)
        for x in (x0 + r * 0.5 + 6, x1 - r * 0.5 - 6):
            self.collar(x, y, r + 1, r + 1.2, 4, M["steel_dark"], 90)
            self.P.box(x - 4, y - r - 3, 8, 2 * r + 6, 4, 4, M["iron"], 1.0)
        mid = (x0 + x1) / 2
        self.P.bar(mid - 8, y, mid + 8, y, 2 * r + 0.6, 1.6, M["cyan"])
        self.collar(mid - 9.5, y, 2 * r + 0.4, 2.4, 3, M["brass"], 90)
        self.collar(mid + 9.5, y, 2 * r + 0.4, 2.4, 3, M["brass"], 90)

    def grille(self, x, y, w, h, z, slats, upright=False):
        """A bolted vent plate with dark slots."""
        M = self.M
        self.P.box(x, y, w, h, z, 4, M["steel_dark"], 1.5)
        for i in range(slats):
            if upright:
                step = (w - 12) / slats
                self.P.box(x + 6 + i * step + step * 0.2, y + 5, step * 0.6, h - 10, z + 0.15, 0.4, M["black"], 0)
            else:
                step = (h - 10) / slats
                self.P.box(x + 7, y + 5 + i * step + step * 0.2, w - 14, step * 0.6, z + 0.15, 0.4, M["black"], 0)
        for bx, by in ((x + 3, y + 3), (x + w - 3, y + 3), (x + 3, y + h - 3), (x + w - 3, y + h - 3)):
            self.P.stud(bx, by, z, 1.4, M["steel_light"])

    def seat(self, x, y, z, round_, radius=21.5):
        """The black floor of a socket's well, a little under its rim."""
        if round_:
            self.disc(x + 20, y + 20, radius, z, 0.5, self.M["black"], bevel=0)
        else:
            self.P.box(x - 1, y - 1, 42, 42, z, 0.5, self.M["black"], 0)


def drive(K, L):
    """The drive: a cast ring of eight coil cradles round the reactor hub, each fed by a conduit from it;
    the lights chase round the hub, the exhaust trunks go aft and the bus leaves forward."""
    P, M = K.P, K.M
    cx, cy = L["drive"]["at"]
    ring = L["drive"]["radius"]
    # the hazard ticks on the deck round the ring, broken where the trunks and the bus cross them
    for k in range(72):
        a = k * 5.0
        if k % 2 or abs(a - 90) < 24 or abs(a - 270) < 9:
            continue
        K.rbox(cx + 156.5 * math.sin(R(a)), cy - 156.5 * math.cos(R(a)), 10, 6, 2.3, 0.8, M["stripe"], a + 35, 0.2)
    # the cast ring and the pit inside it
    K.disc(cx, cy, 148, 10, 10, M["iron"], bevel=2.0, verts=96, hole=80)
    K.disc(cx, cy, 81, 3, 3, M["pit"], bevel=0, verts=64)
    K.torus(cx, cy, 10, 80.5, 2.2, M["brass"])
    K.studs(cx, cy, 143.5, 32, 10, M["iron_light"], 1.9, 5.6)
    for k in range(8):
        a = k * 45.0
        K.rbox(cx + 114 * math.sin(R(a)), cy - 114 * math.cos(R(a)), 60, 1.6, 10.3, 0.5, M["black"], a, 0)
    # the cradles
    for sx, sy in L["sockets"][0]:
        mx, my = sx + 20, sy + 20
        a = math.degrees(math.atan2(mx - cx, -(my - cy)))
        K.disc(mx, my, 29, 16, 6, M["iron_light"], bevel=1.5, hole=21.8)
        K.torus(mx, my, 16, 23, 1.5, M["brass"])
        K.seat(sx, sy, 10.6, True)
        K.studs(mx, my, 26, 6, 16, M["brass"], 1.5, a + 30)
        # the clamp's two ears, across the ring
        for side in (-1, 1):
            ex, ey = mx + side * 31 * math.cos(R(a)), my + side * 31 * math.sin(R(a))
            K.rbox(ex, ey, 9, 8, 14, 4, M["iron"], a, 1.0)
            P.stud(ex, ey, 14, 2.0, M["brass"])
        # its conduit from the hub, lit along its top
        x0, y0 = cx + 44 * math.sin(R(a)), cy - 44 * math.cos(R(a))
        x1, y1 = cx + (ring - 27) * math.sin(R(a)), cy - (ring - 27) * math.cos(R(a))
        K.pipe([(x0, y0), (x1, y1)], 4.5, 7.5, M["copper"], strip=M["ember"])
        K.collar(cx + 79 * math.sin(R(a)), cy - 79 * math.cos(R(a)), 7.5, 6.6, 3, M["brass"], a)
    # the hub: a bolted base, a brass ring and the core's dome under two hoops
    K.disc(cx, cy, 47, 12, 9, M["iron"], bevel=2.0, verts=64)
    K.torus(cx, cy, 12, 43, 2.6, M["brass"])
    K.studs(cx, cy, 37.5, 12, 12, M["iron_light"], 1.7, 15)
    K.disc(cx, cy, 31, 14, 3, M["steel_dark"], bevel=1.0)
    K.dome(cx, cy, 14, 25, M["core"], 0.55)
    K.torus(cx, cy, 16, 25.5, 1.8, M["brass"])
    for a in (0, 60, 120):
        dx, dy = 26 * math.sin(R(a)), 26 * math.cos(R(a))
        pts = [P.at(cx - dx, cy + dy, 15), P.at(cx - dx * 0.6, cy + dy * 0.6, 26), P.at(cx, cy, 31),
               P.at(cx + dx * 0.6, cy - dy * 0.6, 26), P.at(cx + dx, cy - dy, 15)]
        B.tube(pts, 1.5 * K.s, M["iron"])
    P.stud(cx, cy, 28, 4.0, M["brass"], 3.0)
    # the lights' seats
    for lx, ly in L["lights"]:
        K.disc(lx + 8, ly + 8, 10.5, 5.2, 2.2, M["brass"], bevel=0.6, verts=32, hole=8.3)
        K.disc(lx + 8, ly + 8, 8.4, 3.4, 0.4, M["black"], bevel=0, verts=32)
    # three exhaust trunks aft through the hull
    for y in (cy - 26, cy, cy + 26):
        K.pipe([(8, y), (cx - 146, y)], 9, 8, M["iron"], flange=M["iron_light"])
        P.bar(14, y, cx - 150, y, 15.4, 1.6, M["ember_dim"])
    # the twin bus forward to the cell bank
    for y in (cy - 12, cy + 12):
        K.pipe([(cx + 145, y), (366, y)], 7, 8, M["copper"], strip=M["ember"], flange=M["brass"])


def bank(K, L):
    """The cell bank: four cells stacked in a cast case between two brass bus bars."""
    P, M = K.P, K.M
    cells = L["sockets"][3]
    x, top = cells[0]
    bottom = cells[-1][1] + 40
    case = P.box(x - 16, top - 12, 72, bottom - top + 24, 13, 13, M["iron"], 2.5)
    for sx, sy in cells:
        P.well(case, sx - 1, sy - 1, 42, 42, 13, 7)
        K.seat(sx, sy, 6.4, False)
        for bx in (sx - 10, sx + 43):
            P.box(bx, sy + 10, 7, 20, 14.5, 3, M["brass"], 0.8)
        P.stud(sx + 20, sy + 44, 13, 1.8, M["green"], 1.2)
    for bx in (x - 14, x + 49):
        P.box(bx, top - 8, 5, bottom - top + 16, 16, 4, M["brass"], 1.2)
    for bx, by in ((x - 11.5, top - 9), (x + 51.5, top - 9), (x - 11.5, bottom + 9), (x + 51.5, bottom + 9)):
        P.stud(bx, by, 16, 2.2, M["iron_light"])
    # the two terminals on its head
    for tx in (x + 6, x + 34):
        K.disc(tx, top - 17, 6.5, 12, 12, M["brass"], bevel=1.0, verts=24)
        P.stud(tx, top - 17, 12, 2.4, M["iron_light"], 2.0)


def lance(K, L, stripes):
    """The lance: a bench of six carriages on two rails, breech aft and muzzle forward, the beam's tube
    running through them."""
    P, M = K.P, K.M
    racks = L["sockets"][1]
    x0, y = racks[0]
    x1 = racks[-1][0] + 40
    mid = y + 20
    P.box(x0 - 32, y - 12, x1 - x0 + 70, 64, 4, 4, M["steel_dark"], 1.5)
    for ry in (y - 6, y + 46):
        P.bar(x0 - 26, ry, x1 + 34, ry, 9, 2.6, M["steel_light"])
    for sx, sy in racks:
        plate = P.box(sx - 6, sy - 10, 52, 60, 12, 6, M["paint"], 1.8)
        P.well(plate, sx - 1, sy - 1, 42, 42, 12, 6)
        K.seat(sx, sy, 6.4, False)
        for bx in (sx - 4, sx + 34):
            for by in (sy - 10, sy + 42):
                P.box(bx, by, 10, 8, 14.5, 4, M["brass"], 1.0)
                P.stud(bx + 5, by + 4, 14.5, 1.5, M["iron_light"])
    # the beam's tube between the carriages, a sleeve on each length
    for (sx, _), (nx, _) in zip(racks, racks[1:]):
        P.bar(sx + 44, mid, nx - 4, mid, 8, 4.2, M["beam"])
        K.collar((sx + 46 + nx - 6) / 2, mid, 8, 6.0, 5, M["brass"], 90)
    # the breech block and the feed that comes up from the bank
    P.box(x0 - 32, y - 6, 24, 52, 17, 13, M["iron"], 3.0)
    K.disc(x0 - 20, mid, 9, 19, 2.5, M["brass"], bevel=0.8, verts=32)
    K.studs(x0 - 20, mid, 6, 6, 19, M["iron_light"], 1.1)
    for by in (y - 2, y + 42):
        P.stud(x0 - 20, by, 17, 2.0, M["iron_light"])
    P.bar(x0 - 9, mid, x0 - 4, mid, 8, 4.2, M["beam"])
    # the muzzle: the tube, two focusing rings and the port through the hull
    P.bar(x1 + 4, mid, x1 + 20, mid, 8, 4.2, M["beam"])
    P.box(x1 + 16, y + 2, 24, 36, 16, 12, M["iron"], 3.0)
    for fx in (x1 + 22, x1 + 34):
        K.collar(fx, mid, 12, 10, 4, M["brass"], 90)
    stripes(P, x0 - 4, y + 58, x1 - x0 + 8, 8, 1.6, M["stripe"], M["black"], 9)


def screens(K, L):
    """The screens: six emitter housings at the corners of a six-sided frame round the projector's dome."""
    P, M = K.P, K.M
    cx, cy = L["screens"]["at"]
    mids = [(sx + 20, sy + 20) for sx, sy in L["sockets"][2]]
    K.disc(cx, cy, 66, 3, 3, M["pit"], bevel=0.8, verts=6, turn=0)
    for (ax, ay), (bx, by) in zip(mids, mids[1:] + mids[:1]):
        P.bar(ax, ay, bx, by, 6, 4.0, M["steel"])
        P.bar(ax, ay, bx, by, 9.4, 1.3, M["cyan"])
    for k, (mx, my) in enumerate(mids):
        a = math.degrees(math.atan2(mx - cx, -(my - cy)))
        # the wave guide in from the housing to the projector
        K.pipe([(cx + 30 * math.sin(R(a)), cy - 30 * math.cos(R(a))), (cx + 52 * math.sin(R(a)), cy - 52 * math.cos(R(a)))],
               3.6, 6, M["steel_light"], strip=M["cyan"])
        K.disc(mx, my, 32, 15, 10, M["housing"], bevel=1.6, verts=6, hole=21.8, turn=0)
        K.torus(mx, my, 15, 23, 1.4, M["steel_light"])
        K.seat(mx - 20, my - 20, 5.6, True)
        K.studs(mx, my, 27.5, 6, 15, M["brass"], 1.5, 0)
    K.disc(cx, cy, 33, 11, 9, M["iron"], bevel=2.0, verts=6, turn=30)
    K.torus(cx, cy, 11, 25, 2.0, M["steel_light"])
    K.dome(cx, cy, 11, 22, M["glass"], 0.5)
    K.torus(cx, cy, 20, 12, 1.2, M["cyan"])
    P.stud(cx, cy, 21, 3.0, M["brass"], 2.0)


def eyes(K, L):
    """The eyes: four optics mounts on the arms of a gimbal, about a brass pivot."""
    P, M = K.P, K.M
    cx, cy = L["eyes"]["at"]
    K.rbox(cx, cy, 64, 64, 4, 4, M["steel_dark"], 45, 2.0)
    K.torus(cx, cy, 4.5, 50, 2.4, M["brass"])
    for sx, sy in L["sockets"][4]:
        mx, my = sx + 20, sy + 20
        a = math.degrees(math.atan2(mx - cx, -(my - cy)))
        P.bar(cx, cy, mx, my, 7, 4.5, M["steel"])
        K.disc(mx, my, 28, 14, 8, M["steel"], bevel=1.6, hole=21.8)
        K.torus(mx, my, 14, 26.5, 1.8, M["brass"])
        K.seat(sx, sy, 6.6, True)
        # the mount's adjusting screws, either side of its arm
        for side in (-40, 40, 140, 220):
            K.rbox(mx + 29 * math.sin(R(a + side)), my - 29 * math.cos(R(a + side)), 7, 5, 12, 5, M["brass"], a + side, 0.8)
    K.disc(cx, cy, 15, 13, 9, M["brass"], bevel=1.5, verts=32)
    K.dome(cx, cy, 13, 9, M["glass"], 0.6)
    K.studs(cx, cy, 12, 8, 13, M["iron_light"], 1.1)


def plumbing(K, L):
    """What joins the machines: the feed to the lance, the main along the top, the bus to the screens, the
    wave guide on to the eyes, the coolant tanks and their pump, and the looms down to the console."""
    P, M = K.P, K.M
    bank_x, bank_top = L["sockets"][3][0]
    bank_bottom = L["sockets"][3][-1][1] + 40
    right = bank_x + 56
    lance_y = L["sockets"][1][0][1] + 20
    lance_x = L["sockets"][1][0][0] - 32
    sx_, sy_ = L["screens"]["at"]
    ex, ey = L["eyes"]["at"]
    # bank to breech
    K.pipe([(bank_x + 20, bank_top - 12), (bank_x + 20, lance_y), (lance_x, lance_y)], 6, 8, M["copper"],
           strip=M["ember"], flange=M["brass"])
    K.valve(bank_x + 20, bank_top - 44, 15.5, 8)
    # the main along the top and down to the eyes, with its gauges and a valve
    main_y = 140
    K.pipe([(right, main_y), (ex, main_y), (ex, ey - 76)], 6.5, 9, M["steel"], flange=M["iron_light"], every=70)
    K.valve(sx_ + 28, main_y, 17, 8.5)
    for gx, turn in ((right + 30, -50), (right + 54, 20), (ex - 44, 70)):
        P.bar(gx, main_y, gx, main_y - 20, 7, 1.8, M["brass"])
        K.gauge(gx, main_y - 23, 9.5, turn)
    # a thinner line beside it, clipped to the deck, that drops to the screens' frame
    K.pipe([(right, main_y + 14), (sx_ - 96, main_y + 14), (sx_ - 96, sy_ - 30)], 3.2, 5, M["copper"], flange=M["brass"])
    # bank to screens, screens to eyes
    K.pipe([(right, sy_), (sx_ - 108, sy_)], 7, 8, M["copper"], strip=M["cyan"], flange=M["brass"])
    K.pipe([(sx_ + 110, sy_), (ex - 76, sy_)], 4.5, 8, M["brass"], strip=M["cyan"])
    # coolant: three tanks under the screens, risers to the lower housings, the pump under the bank
    tank_y = 398
    for i in range(3):
        K.tank(sx_ - 114 + i * 78, sx_ - 114 + i * 78 + 68, tank_y, 17, M["tank"])
    for mx, my in ((L["sockets"][2][2][0] + 20, L["sockets"][2][2][1] + 20),
                   (L["sockets"][2][3][0] + 20, L["sockets"][2][3][1] + 20)):
        K.pipe([(mx, my + 30), (mx, tank_y - 16)], 4, 6, M["steel_light"], flange=M["brass"])
    # under the bank, the gauge of the hull: a cast case round the bed the game draws the gauge in, bolted to the
    # deck, with the sensing line that comes down to it from the bank. The tanks' line ends at the small dial
    # beside it, which reads them (it met the pump that stood here)
    px = bank_x + 20
    hx, hy, hw, hh = places.ROOM_HULL
    out = places.ROOM_HULL_CASE
    P.box(hx - out - 3, hy - out - 3, hw + 2 * out + 6, hh + 2 * out + 6, 4, 4, M["steel_dark"], 1.5)
    case = P.box(hx - out, hy - out, hw + 2 * out, hh + 2 * out, 13, 11, M["iron"], 2.0)
    P.well(case, hx, hy, hw, hh, 13, 7)
    P.box(hx - 1, hy - 1, hw + 2, hh + 2, 6.4, 0.5, M["black"], 0)
    for bx in (hx - out / 2, hx + hw + out / 2):
        for by in (hy - out / 2, hy + hh + out / 2):
            P.stud(bx, by, 13, 1.6, M["brass"])
    for bx in (hx + hw * 0.25, hx + hw * 0.5, hx + hw * 0.75):
        P.stud(bx, hy - out / 2, 13, 1.2, M["iron_light"])
        P.stud(bx, hy + hh + out / 2, 13, 1.2, M["iron_light"])
    K.pipe([(px, bank_bottom + 12), (px, hy - out + 1)], 5, 8, M["steel_light"], flange=M["brass"])
    dial = hx + hw + out + 13
    K.pipe([(sx_ - 112, 398), (dial, 398), (dial, 381)], 4.5, 7, M["steel_light"], flange=M["brass"])
    K.gauge(dial, 372, 9, 130)
    # two upright accumulators and a pipe to the ring
    dx, dy = L["drive"]["at"]
    for ax, ay in ((dx + 88, 42), (dx + 132, 50)):
        K.disc(ax, ay, 23, 4, 4, M["iron"], bevel=1.0)
        K.dome(ax, ay, 4, 20, M["tank"], 0.7)
        K.torus(ax, ay, 9, 18.2, 1.6, M["steel_dark"])
        P.stud(ax, ay, 17, 3.2, M["brass"], 2.5)
        K.studs(ax, ay, 21, 6, 4, M["iron_light"], 1.2)
    K.pipe([(dx + 88, 64), (dx + 88, 110)], 4, 7, M["steel_light"], flange=M["brass"])
    K.pipe([(dx + 110, 46), (dx + 110, 80), (dx + 100, 100)], 3, 12, M["copper"])
    K.gauge(dx + 146, 90, 9, -30)
    # looms: from the eyes and from the ring down to the console under the room
    rnd = random.Random(5)
    for k in range(5):
        o = k * 4.5
        m = (M["rubber"], M["brass"], M["rubber"], M["red"], M["rubber"])[k]
        pts = [P.at(ex - 9 + o, ey + 74, 6), P.at(ex - 10 + o, ey + 96, 8), P.at(ex - 40 + o + rnd.uniform(-3, 3), ey + 118, 6),
               P.at(ex - 62 + o, ey + 140, 7), P.at(ex - 64 + o, ey + 172, 5)]
        B.tube(pts, 1.7 * K.s, m)
    for k in range(6):
        o = k * 4.2
        m = (M["rubber"], M["rubber"], M["brass"], M["rubber"], M["red"], M["rubber"])[k]
        a = R(152 + k * 1.6)
        pts = [P.at(dx + 146 * math.sin(a), dy - 146 * math.cos(a), 8), P.at(dx + 100 + o, dy + 150, 9),
               P.at(dx + 116 + o + rnd.uniform(-3, 3), dy + 172, 6), P.at(dx + 112 + o, dy + 190, 7),
               P.at(dx + 114 + o, dy + 208, 5)]
        B.tube(pts, 1.6 * K.s, m)
    for bx, by, bw in ((ex - 70, ey + 150, 30), (dx + 106, dy + 176, 34)):
        P.box(bx, by, bw, 7, 9.5, 5, M["iron"], 1.2)
        P.stud(bx + 3, by + 3.5, 9.5, 1.4, M["brass"])
        P.stud(bx + bw - 3, by + 3.5, 9.5, 1.4, M["brass"])


def hull(K, L, stripes):
    """The room itself: the deck's plates, the frames round it, a bulkhead with its doorway, fans, vents,
    the walkway's grating, the spares' rack and the console's bed."""
    P, M = K.P, K.M
    P.box(0, 0, 960, 540, 0, 10, M["black"], 0)
    # the deck: plates of three wears, a seam between them, a bolt in every corner
    rnd = random.Random(11)
    rows = (10, 150, 302, 430)
    for i in range(10):
        for y0, y1 in zip(rows, rows[1:]):
            x0 = i * 96
            P.box(x0 + 0.7, y0 + 0.7, 94.6, y1 - y0 - 1.4, 1.2, 4, M[rnd.choice(("deck", "deck", "deck_b", "deck_c"))], 0.6)
            for bx, by in ((x0 + 6, y0 + 6), (x0 + 90, y0 + 6), (x0 + 6, y1 - 6), (x0 + 90, y1 - 6)):
                P.stud(bx, by, 1.2, 1.3, M["steel_dark"], 0.6)
    # the frames
    for bx, by, bw, bh in ((0, 0, 960, 11), (0, 0, 12, 436), (948, 0, 12, 436), (0, 428, 960, 9)):
        P.box(bx, by, bw, bh, 15, 15, M["iron"], 2.0)
    pts = [(24 + i * 38, 5.5) for i in range(25)] + [(6, 30 + i * 38) for i in range(11)]
    pts += [(954, 30 + i * 38) for i in range(11)]
    for x, y in pts:
        P.stud(x, y, 15, 2.2, M["iron_light"])
    # the bulkhead between the drive and the rest, open where the bus goes through
    dx, dy = L["drive"]["at"]
    wall = dx + 166
    for y0, y1 in ((10, dy - 62), (dy + 62, 430)):
        P.box(wall - 4, y0, 8, y1 - y0, 19, 19, M["steel"], 2.0)
        for y in range(int(y0) + 14, int(y1) - 6, 24):
            P.stud(wall, y, 19, 1.9, M["brass"])
    for y in (dy - 66, dy + 58):
        P.box(wall - 9, y, 18, 8, 21, 21, M["iron"], 2.0)
    for y in (dy - 50, dy + 42):
        stripes(P, wall - 14, y, 28, 8, 1.6, M["stripe"], M["black"], 7)
    # fans in the after corners, a vent between them and the accumulators, a grating and a vent below
    for x, y, r, turn in places.ROOM_FANS:
        K.fan(x, y, r, turn)
    K.grille(112, 20, 110, 30, 5, 5)
    K.grille(dx + 46, 384, 52, 38, 5, 7, upright=True)
    P.box(108, 394, 106, 30, 4, 4, M["steel_dark"], 1.2)
    for i in range(17):
        P.box(112 + i * 6, 397, 2.6, 24, 4.2, 0.5, M["black"], 0)
    for i in range(1, 3):
        P.bar(110, 394 + i * 10, 212, 394 + i * 10, 4.6, 0.8, M["steel_light"])
    # a junction box under the eyes, forward
    ex, ey = L["eyes"]["at"]
    P.box(ex + 4, ey + 112, 66, 46, 10, 8, M["paint_dark"], 2.0)
    for bx, by in ((ex + 9, ey + 117), (ex + 65, ey + 117), (ex + 9, ey + 153), (ex + 65, ey + 153)):
        P.stud(bx, by, 10, 1.6, M["steel_light"])
    for i in range(3):
        P.stud(ex + 20 + i * 17, ey + 128, 10, 3.2, (M["green"], M["ember_dim"], M["green"])[i], 1.4)
        K.disc(ex + 20 + i * 17, ey + 144, 4.5, 14, 4, M["rubber"], bevel=1.0, verts=20)
    K.pipe([(ex + 50, ey + 28), (ex + 50, ey + 112)], 3.4, 6, M["copper"], flange=M["brass"])
    # the spares' rack down the forward wall
    x, y, w, h = L["spares"]
    P.box(x - 2, y - 2, w + 4, h + 4, 6, 6, M["black"], 0)
    for bx in (x - 8, x + w):
        P.box(bx, y - 10, 8, h + 20, 13, 13, M["steel"], 2.0)
    cells = L["spare_cells"]
    step = cells[1][1] - cells[0][1]
    for i in range(len(cells) + 1):
        by = y - 10 if i == 0 else cells[i - 1][1] + 32
        bh = 10 if i in (0, len(cells)) else step - 32
        P.box(x - 4, by, w + 8, bh, 12.5 if bh < 10 else 13, 12, M["steel"], 1.0)
    for cx_, cy_ in cells:
        for bx in (cx_ - 4, cx_ + 44):
            P.stud(bx, cy_ + 16, 13, 1.5, M["brass"])
    for bx in (x + 6, x + w - 6):
        P.box(bx - 5, y - 20, 10, 12, 10, 8, M["iron"], 1.5)
    stripes(P, x - 8, y - 34, w + 16, 8, 1.6, M["stripe"], M["black"], 8)
    # the console's bed, and what is fixed either side of it
    x, y, w, h = L["text_bed"]
    P.box(0, 437, 960, 103, 7, 7, M["steel_dark"], 0)
    bed = P.box(x - 8, y - 5, w + 16, h + 10, 11, 9, M["iron"], 2.5)
    P.well(bed, x, y, w, h, 11, 6)
    P.box(x - 1, y - 1, w + 2, h + 2, 5.4, 1, M["black"], 0)
    for i in range(12):
        for by in (y - 2.5, y + h + 2.5):
            P.stud(x + 8 + i * (w - 16) / 11, by, 11, 1.4, M["brass"])
    K.gauge(917, 462, 13, 40, 2)
    K.gauge(925, 490, 9, -70, 2)
    for kx, ky in ((908, 506), (928, 508)):
        K.disc(kx, ky, 6, 13, 6, M["rubber"], bevel=1.2, verts=20)


def engine_room(common, stripes, maker=None):
    """Builds the room and says how to render it (`maker`, a list, is given the Maker it was built with)."""
    L = places.ROOM
    P = B.Panel(960, 540)
    K = Maker(P, materials(common))
    if maker is not None:
        maker.append(K)
    hull(K, L, stripes)
    drive(K, L)
    bank(K, L)
    lance(K, L, stripes)
    screens(K, L)
    eyes(K, L)
    plumbing(K, L)
    P.camera(places.ROOM_ZOOM, places.ROOM_ORIGIN)
    P.lights(3.0, 0.75)
    cx, cy = L["drive"]["at"]
    B.lamp(P.at(cx, cy, 60), 22, pal("glow", 22), radius=0.3)
    sx, sy = L["screens"]["at"]
    B.lamp(P.at(sx, sy, 50), 8, pal("signal", 12), radius=0.3)
    return dict(width=1920, height=1080, samples=48)


def engine_room_fans(common, stripes, seed):
    """The pictures the room's fans turn through. The room is built once more, with its own `seed`, and rendered
    again and again with the blades a step further round and everything else as it was (the guard, the hub and
    the shroud stand still, and the light and the shadows are the room's own); only each fan's part of it is
    rendered (places.room_fan_rendered): `room_fans.<fan>.<frame>.png`."""
    import os

    def rendered(out, quick):
        B.reset(seed=seed)
        maker = []
        made = engine_room(common(), stripes, maker)
        for k, (count, _, _, _) in enumerate(places.ROOM_FAN_TURNS):
            for frame in range(count):
                maker[0].turn_fan(k, places.room_fan_angle(k, frame))
                B.render(os.path.join(out, "room_fans.%d.%d.png" % (k, frame)), made["width"], made["height"],
                         made["samples"], False, quick, places.room_fan_rendered(k))

    return {"rendered": rendered}
