"""The cockpit, the launched craft's panel and the window pages' frame, built in Blender, all in code.

rooms.py calls cockpit(), hornet_panel() and frame() for the pictures of those names. Unlike the other
panels these are not reliefs seen square on: each is a room seen from the seat through a camera with a
vanishing point (the middle of the view), so that pillars, coaming, pods and wells recede towards it.
A place of places.py (x, y, width, height on the 960 x 540 screen) is kept exact all the same: a well is
sunk along the lines of sight through its rectangle, so its floor is seen exactly in that rectangle
whatever the depth it lies at, and its walls show only outside it.

Lengths are Blender's units; a depth is the distance from the eye along the line of sight.
"""
import math
import random

import bmesh
import bpy
import mathutils

import blend as B
from blend import pal
import places

R = math.radians


class View:
    """The eye and its screen: `S` gives the point seen at a pixel at a depth."""

    def __init__(self, vx, vy, f=600.0, w=960, h=540):
        self.vx, self.vy, self.f, self.w, self.h = vx, vy, f, w, h

    def S(self, px, py, y):
        """The point seen at pixel (px, py) at depth y."""
        return ((px - self.vx) / self.f * y, y, (self.vy - py) / self.f * y)

    def px(self, n, y):
        """The length of n pixels at depth y."""
        return n * y / self.f

    def rect(self, r, y, grow=0.0):
        """The four corners (top left, top right, bottom right, bottom left) of a screen rectangle at
        depth y, grown by `grow` pixels (one number, or left, top, right, bottom)."""
        g = grow if isinstance(grow, tuple) else (grow, grow, grow, grow)
        x0, y0, x1, y1 = r[0] - g[0], r[1] - g[1], r[0] + r[2] + g[2], r[1] + r[3] + g[3]
        return [self.S(x0, y0, y), self.S(x1, y0, y), self.S(x1, y1, y), self.S(x0, y1, y)]

    def circle(self, cx, cy, r, y, n=40):
        """A circle of radius r pixels about a pixel, at depth y."""
        return [self.S(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n), y)
                for k in range(n)]

    def camera(self):
        """The camera at the eye, looking along the depth, its vanishing point at (vx, vy)."""
        cam = B.camera((0, 0, 0), rot=(R(90), 0, 0))
        cam.data.sensor_fit = "HORIZONTAL"
        cam.data.sensor_width = 36.0
        cam.data.lens = self.f / self.w * 36.0
        cam.data.shift_x = (self.w / 2 - self.vx) / self.w
        cam.data.shift_y = (self.vy - self.h / 2) / self.w
        return cam


def back(p, y):
    """The point straight behind p at depth y."""
    return (p[0], y, p[2])


def mesh(points, faces, m, bevel=0.0, smooth=False, name="mesh"):
    """A closed mesh with its faces turned outwards."""
    o = B.poly(points, faces, m, bevel=bevel, name=name, smooth=smooth)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(o.data)
    bm.free()
    return o


def hexa(near, far, m, bevel=0.0, name="hexa"):
    """A solid between two four-cornered faces."""
    faces = [(0, 1, 2, 3), (7, 6, 5, 4)] + [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)]
    return mesh(list(near) + list(far), faces, m, bevel, name=name)


def ring(outer_f, inner_f, inner_b, outer_b, m, bevel=0.0, smooth=False, name="ring"):
    """A frame: the loop outer_f to inner_f is its face, inner_f to inner_b the walls of its opening,
    outer_f to outer_b its outside. The four loops have as many points each."""
    n = len(outer_f)
    pts = list(outer_f) + list(inner_f) + list(inner_b) + list(outer_b)
    faces = []
    for i in range(n):
        j = (i + 1) % n
        for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
            faces.append((a * n + i, a * n + j, b * n + j, b * n + i))
    return mesh(pts, faces, m, bevel, smooth, name)


class Maker:
    """The solids a cockpit is made of, placed by pixel and depth."""

    def __init__(self, view, mats):
        self.V, self.M = view, mats

    def proud(self, depth, px0, px1, out=0.0):
        """The depth of a face that stands `out` nearer the eye than a curved dash (`depth` across the cabin)
        is at its nearest between two columns."""
        V = self.V
        best = None
        for px in (px0, (px0 + px1) / 2, px1):
            y = depth(0.0)
            for _ in range(6):
                y = depth((px - V.vx) / V.f * y)
            best = y if best is None else min(best, y)
        return best - out

    def block(self, r, yf, yb, m, bevel=1.0, name="block"):
        """A block whose face is the screen rectangle r at depth yf and which goes straight back to yb."""
        V = self.V
        near = V.rect(r, yf)
        return hexa(near, [back(p, yb) for p in near], m, V.px(bevel, yf), name)

    def opening(self, P, yf, yb):
        """How far the mouth of a well (at depth yf) lies outside its floor P (at yb), left, top, right and
        bottom in pixels: a wall that faces the eye is straight and seen, the others lie along the sight."""
        V = self.V
        k = yb / yf - 1.0
        return (max(0.7, (V.vx - P[0]) * k), max(0.7, (V.vy - P[1]) * k),
                max(0.7, (P[0] + P[2] - V.vx) * k), max(0.7, (P[1] + P[3] - V.vy) * k))

    def pod(self, P, yf, deep, base, m, lip=(8, 8, 8, 8), floor=None, bevel=1.2, name="pod"):
        """A raised housing with a well: the well's floor is seen exactly in the screen rectangle P, at
        depth yf + deep; the housing's face is at yf, `lip` pixels wide round the well's mouth, and its
        sides go straight back to `base`. Returns the face's screen rectangle."""
        V = self.V
        yb = yf + deep
        g = self.opening(P, yf, yb)
        mouth = (P[0] - g[0], P[1] - g[1], P[2] + g[0] + g[2], P[3] + g[1] + g[3])
        face = (mouth[0] - lip[0], mouth[1] - lip[1], mouth[2] + lip[0] + lip[2], mouth[3] + lip[1] + lip[3])
        of = V.rect(face, yf)
        ring(of, V.rect(mouth, yf), V.rect(P, yb, 0.5), [back(p, base) for p in of], m, V.px(bevel, yf), name=name)
        hexa(V.rect(P, yb, 3.0), V.rect(P, yb + 0.05, 3.0), floor or self.M["black"], name=name + "_floor")
        return face

    def dial(self, cx, cy, r, yf, base, needle, m=None, lip=4.0, deep=0.12):
        """A round gauge sunk in a bezel: a pale face, ticks and a red needle."""
        V, M = self.V, self.M
        of = V.circle(cx, cy, r + lip, yf)
        inf = V.circle(cx, cy, r, yf)
        ring(of, inf, [back(p, yf + deep) for p in inf], [back(p, base) for p in of], m or M["brass"],
             V.px(0.8, yf), smooth=False, name="dial")
        c = V.S(cx, cy, yf)
        rr = V.px(r, yf)
        B.cyl((c[0], yf + deep + 0.02, c[2]), rr * 1.02, 0.04, M["face"], rot=(R(90), 0, 0), verts=40)
        for k in range(9):
            a = R(-120 + 30 * k)
            B.box((c[0] + rr * 0.78 * math.sin(a), yf + deep - 0.004, c[2] + rr * 0.78 * math.cos(a)),
                  (rr * 0.07, 0.01, rr * 0.22), M["black"], rot=(0, -a, 0))
        a = R(needle)
        B.box((c[0] + rr * 0.3 * math.sin(a), yf + deep - 0.012, c[2] + rr * 0.3 * math.cos(a)),
              (rr * 0.09, 0.012, rr * 0.8), M["red"], rot=(0, -a, 0))
        B.cyl((c[0], yf + deep - 0.03, c[2]), rr * 0.14, 0.05, M["black"], rot=(R(90), 0, 0), verts=16)

    def knob(self, cx, cy, r, y, m=None, tall=0.14, mark=30.0):
        """A knob standing out of a face at depth y, with a pale mark."""
        V, M = self.V, self.M
        c = V.S(cx, cy, y)
        rr = V.px(r, y)
        B.cyl((c[0], y - 0.01, c[2]), rr * 1.25, 0.03, M["steel_dark"], rot=(R(90), 0, 0), verts=28)
        B.cyl((c[0], y - tall / 2, c[2]), rr, tall, m or M["rubber"], rot=(R(90), 0, 0), verts=28, bevel=rr * 0.14)
        a = R(mark)
        B.box((c[0] + rr * 0.5 * math.sin(a), y - tall - 0.004, c[2] + rr * 0.5 * math.cos(a)),
              (rr * 0.16, 0.012, rr * 0.8), M["steel_light"], rot=(0, -a, 0))

    def lamp(self, cx, cy, r, y, m, seat=None):
        """A warning light: a lit lens in a collar."""
        V, M = self.V, self.M
        c = V.S(cx, cy, y)
        rr = V.px(r, y)
        B.cyl((c[0], y - 0.02, c[2]), rr * 1.45, 0.05, seat or M["steel_dark"], rot=(R(90), 0, 0), verts=24,
              bevel=rr * 0.12)
        B.ball((c[0], y - 0.04, c[2]), rr, m, scale=(1, 0.6, 1), segs=24)

    def toggle(self, cx, cy, y, up=True):
        """A toggle switch on its plate."""
        V, M = self.V, self.M
        c = V.S(cx, cy, y)
        s = V.px(1, y)
        B.cyl((c[0], y - 0.01, c[2]), 3.2 * s, 0.03, M["steel_light"], rot=(R(90), 0, 0), verts=6, smooth=False)
        t = R(118 if up else 62)
        B.cyl((c[0], y - 0.09, c[2] + (0.05 if up else -0.05)), 1.3 * s, 0.2, M["steel_light"], rot=(t, 0, 0),
              verts=12, r2=1.9 * s)

    def screw(self, cx, cy, y, r=1.6, m=None):
        """A screw head on a face at depth y."""
        V = self.V
        c = V.S(cx, cy, y)
        rr = V.px(r, y)
        B.cyl((c[0], y - 0.012, c[2]), rr, 0.03, m or self.M["brass"], rot=(R(90), 0, 0), verts=12, bevel=rr * 0.2)

    def grille(self, r, yf, base, slats, m=None):
        """A vent plate with dark slots across it."""
        V, M = self.V, self.M
        self.block(r, yf, base, m or M["steel_dark"], 1.2)
        step = (r[3] - 8) / slats
        for i in range(slats):
            near = V.rect((r[0] + 6, r[1] + 4 + i * step + step * 0.22, r[2] - 12, step * 0.56), yf - 0.004)
            hexa(near, [back(p, yf + 0.02) for p in near], M["black"])
        for sx, sy in ((r[0] + 3, r[1] + 3), (r[0] + r[2] - 3, r[1] + 3), (r[0] + 3, r[1] + r[3] - 3),
                       (r[0] + r[2] - 3, r[1] + r[3] - 3)):
            self.screw(sx, sy, yf, 1.2, M["steel_light"])

    def stripes(self, r, yf, step=9.0):
        """A hazard band on a face: slanted yellow bars on a dark plate."""
        V, M = self.V, self.M
        self.block(r, yf, yf + 0.06, M["black"], 0.3)
        n = int(r[2] // step)
        for i in range(n):
            if i % 2:
                continue
            x0 = r[0] + i * step
            near = [V.S(x0 + 3, r[1] + 0.6, yf - 0.006), V.S(x0 + step + 1, r[1] + 0.6, yf - 0.006),
                    V.S(x0 + step - 2, r[1] + r[3] - 0.6, yf - 0.006), V.S(x0, r[1] + r[3] - 0.6, yf - 0.006)]
            hexa(near, [back(p, yf + 0.01) for p in near], M["stripe"])

    def loom(self, pts, radius, mats, spread, seed):
        """A loom of cables through points (pixel, pixel, depth), each a little off the others."""
        V = self.V
        rnd = random.Random(seed)
        for k, m in enumerate(mats):
            off = (k - (len(mats) - 1) / 2) * spread
            way = [V.S(px + off + rnd.uniform(-1.5, 1.5), py + rnd.uniform(-1.5, 1.5) + abs(off) * 0.3, y)
                   for px, py, y in pts]
            B.tube(way, V.px(radius, pts[0][2]), m)


def materials(M):
    """The cockpit's own materials, added to the common ones."""
    M = dict(M)
    M.update({
        "pad": B.mat("pad", pal("grey", 3), 0.85, bump=0.5, bscale=120, grain=0.3),
        "coaming": B.mat("coaming", pal("steel", 3), 0.7, 0.1, bump=0.35, bscale=70, wear=pal("steel", 6), wscale=3.0,
                         wamount=0.66, grain=0.4),
        "iron": B.mat("iron", pal("grey", 5), 0.5, 0.7, bump=0.35, bscale=55, wear=pal("grey", 2), wscale=4.0,
                      wamount=0.6, grain=0.4),
        "glass": B.mat("glass_edge", (6, 9, 16), 0.06, 0.0),
        "face": B.mat("face", pal("grey", 13), 0.6, emit=0.35),
        "red": B.mat("red", pal("stop", 3), 0.45, 0.1, wear=pal("stop", 1), wscale=10.0, wamount=0.62),
        "screen": B.glow("screen", pal("signal", 9), 2.2),
        "screen_dim": B.glow("screen_dim", pal("signal", 7), 1.0),
        "lamp_red": B.glow("lamp_red", pal("stop", 6), 3.0),
        "lamp_amber": B.glow("lamp_amber", pal("glow", 22), 3.0),
        "lamp_green": B.glow("lamp_green", pal("go", 6), 2.6),
        "lamp_off": B.mat("lamp_off", pal("stop", 1), 0.2, 0.0),
        "button": B.mat("button", pal("stop", 4), 0.3, emit=0.6),
    })
    return M


def star_light(strength=5.0, col=None, way=(0.42, -1.0, -0.5)):
    """The light of the star outside, coming in through the glass towards the seat."""
    o = B.sun((0, 0, 0), strength, col or pal("glow", 27), angle=0.06)
    o.rotation_euler = mathutils.Vector(way).normalized().to_track_quat("-Z", "Y").to_euler()
    return o


def point(V, px, py, y, power, col, radius=0.15):
    """A small lamp at the point seen at a pixel at a depth: an instrument's glow."""
    return B.lamp(V.S(px, py, y), power, col, radius=radius)


# ---------------------------------------------------------------------------------------------
# The tug's cockpit


def canopy(K, win, far):
    """The canopy round the glass: the hull's wall, the glass's dark edge, the two pillars with their ribs,
    stringers and rivets, the brow overhead and the sill."""
    V, M = K.V, K.M
    wall = V.rect(win, far)
    ring(V.rect((-3000, -3000, 6960, 6540), far), wall, V.rect(win, far + 0.4),
         V.rect((-3000, -3000, 6960, 6540), far + 0.4), M["black"], name="hull")
    edge = 6.0
    ring(V.rect(win, far - 0.05, edge), V.rect(win, far - 0.05), V.rect(win, far + 0.05), V.rect(win, far + 0.05, edge),
         M["glass"], name="glass_edge")
    xi = V.S(win[0] - edge, 0, far)[0]          # the left pillar's inner face
    zt = V.S(0, win[1] - edge, far)[2]          # the brow's under side
    zb = V.S(0, win[1] + win[3] + edge, far)[2]
    near = 3.0
    for side in (-1, 1):
        x = side * -xi
        B.box((x + side * 1.5, (near + far) / 2, 0), (3.0, far - near, 12.0), M["paint"], 0.03, name="pillar")
        # the rubber seal against the glass, a row of rivets beside it, ribs and stringers
        B.box((x - side * 0.03, far - 0.1, 0), (0.06, 0.2, zt - zb), M["rubber"], 0.015)
        for k in range(15):
            z = zb + 0.35 + k * (zt - zb - 0.7) / 14
            B.cyl((x - side * 0.01, far - 0.42, z), 0.045, 0.05, M["steel_light"], rot=(0, R(90), 0), verts=12,
                  bevel=0.008)
        for y in (far - 0.72, far - 1.12):
            B.box((x - side * 0.05, y, 0), (0.1, 0.1, 12.0), M["steel"], 0.02)
            B.box((x - side * 0.11, y, 0), (0.035, 0.22, 12.0), M["steel"], 0.01)
        for z in (-1.95, 0.0, 1.95):
            B.box((x - side * 0.05, (near + far) / 2 - 0.12, z), (0.1, far - near - 0.24, 0.16), M["paint_dark"],
                  0.02)
        # a conduit along the pillar, clipped to it, and a yellow mark by the glass
        B.cyl((x - side * 0.16, (near + far) / 2 - 0.3, -0.62), 0.07, far - near - 0.9, M["brass"], rot=(R(90), 0, 0),
              verts=16)
        for y in (far - 0.55, far - 0.92, far - 1.3):
            B.box((x - side * 0.15, y, -0.62), (0.22, 0.06, 0.2), M["steel_light"], 0.015)
        near_box = [(x - side * 0.012, far - 0.98, 1.9), (x - side * 0.012, far - 0.8, 1.9),
                    (x - side * 0.012, far - 0.8, 1.45), (x - side * 0.012, far - 0.98, 1.45)]
        hexa(near_box, [(p[0] + side * 0.03, p[1], p[2]) for p in near_box], M["stripe"])
    # the brow: a heavy beam over the glass, its seal, rivets and stringers
    B.box((0, (near + far) / 2, zt + 1.5), (24.0, far - near, 3.0), M["paint_dark"], 0.03, name="brow")
    B.box((0, far - 0.1, zt - 0.03), (2 * -xi, 0.2, 0.06), M["rubber"], 0.015)
    for k in range(33):
        B.cyl((xi + 0.3 + k * (-2 * xi - 0.6) / 32, far - 0.3, zt - 0.01), 0.04, 0.05, M["steel_light"], verts=12,
              bevel=0.008)
    for k in range(-5, 6):
        B.box((k * 1.42, (near + far) / 2, zt - 0.03), (0.09, far - near, 0.06), M["steel_dark"], 0.012)
    # the sill under the glass
    B.box((0, far - 0.16, zb + 0.02), (2 * -xi + 0.4, 0.32, 0.1), M["steel"], 0.02)
    for k in range(27):
        B.cyl((xi + 0.4 + k * (-2 * xi - 0.8) / 26, far - 0.2, zb + 0.08), 0.04, 0.04, M["steel_light"], verts=12,
              bevel=0.008)
    return xi, zt, zb


def dash_depth(x):
    """How far the dash's face is from the eye, across the cabin: it curves towards the seat at its ends."""
    return max(3.2, 5.6 - 0.3 * max(0.0, abs(x) - 2.2) ** 2)


def dash_top(px):
    """The row of the dash's top edge at a column: high in the middle (the binnacle), lower at its ends."""
    t = min(1.0, max(0.0, (abs(px - 480) - 312) / 80.0))
    return 349.0 + 33.0 * t * t * (3 - 2 * t)


def dash(K, far, zb, depth, top, face, coaming, seams=True, roll=True, lean=0.25):
    """A dash: a face that curves towards the seat (`depth` across the cabin), its top edge at the row
    `top` gives for a column, a padded roll along it and the coaming that falls away from it to the foot of
    the glass; its foot is `lean` nearer the seat than its edge. Returns the edge's points."""
    V, M = K.V, K.M
    cols = []
    n = 96
    for i in range(n + 1):
        x = -8.6 + 17.2 * i / n
        y = depth(x)
        px = V.vx + V.f * x / y
        z = (V.vy - top(px)) / V.f * y
        cols.append((x, y, z))
    # the face: from the top edge down out of sight
    pts, faces = [], []
    for x, y, z in cols:
        pts += [(x, y, z), (x, y - lean, -6.0), (x, y + 0.5, -6.0), (x, y + 0.12, z - 0.04)]
    for i in range(n):
        a, b = 4 * i, 4 * i + 4
        faces += [(a, a + 1, b + 1, b), (a + 3, a, b, b + 3)]
    mesh(pts, faces, face, name="dash_face")
    # the coaming: from the edge, falling to the sill
    pts, faces = [], []
    for x, y, z in cols:
        pts += [(x, y + 0.02, z - 0.02), (x, far, zb + 0.04)]
    for i in range(n):
        a, b = 2 * i, 2 * i + 2
        faces.append((a, b, b + 1, a + 1))
    mesh(pts, faces, coaming, name="coaming")
    # its seams, which run with the sight, and the padded roll
    for i in range(4, n - 3, 4):
        x, y, z = cols[i]
        if seams:
            B.tube([(x, y + 0.1, z - 0.012 - 0.1 * (z - zb) / (far - y)), (x, far - 0.34, zb + 0.05)], 0.012,
                   M["black"])
    if roll:
        B.tube([(x, y - 0.005, z - 0.015) for x, y, z in cols], 0.04, M["pad"], name="roll")
    return cols


def coaming_fittings(K, cols, far, zb):
    """What lies on the coaming at either side of the binnacle: demister slots, a hand hold, and the looms
    that come down the pillars and go in behind the dash."""
    V, M = K.V, K.M

    def on(x, y):
        """The coaming's height at a place: straight between the dash's edge and the sill."""
        x0, y0, z0 = min(cols, key=lambda c: abs(c[0] - x))
        t = (y - y0) / (far - y0)
        return z0 + (zb + 0.04 - z0) * t

    for side in (-1, 1):
        # demister slots, which run with the sight, in a bolted frame
        for k in range(5):
            x = side * (3.62 + k * 0.27)
            y0, y1 = 6.1 + 0.12 * k, 7.5 + 0.12 * k
            a, b = (x - 0.06, y0, on(x, y0) + 0.012), (x + 0.06, y0, on(x, y0) + 0.012)
            c, d = (x + 0.06, y1, on(x, y1) + 0.012), (x - 0.06, y1, on(x, y1) + 0.012)
            hexa([a, b, c, d], [(p[0], p[1], p[2] - 0.03) for p in (a, b, c, d)], M["black"])
        corners = [(side * 3.42, 5.85), (side * 4.92, 6.35), (side * 4.92, 8.2), (side * 3.42, 7.75)]
        B.tube([(x, y, on(x, y) + 0.02) for x, y in corners], 0.028, M["steel"], cyclic=True)
        for x, y in corners:
            B.cyl((x, y, on(x, y) + 0.03), 0.05, 0.05, M["brass"], verts=12, bevel=0.01)
        # a hand hold beside the binnacle
        rail = [(side * 3.3, 5.75, on(side * 3.3, 5.75) + 0.02), (side * 3.3, 5.9, on(side * 3.3, 5.9) + 0.2),
                (side * 3.3, 7.0, on(side * 3.3, 7.0) + 0.22), (side * 3.3, 7.2, on(side * 3.3, 7.2) + 0.02)]
        B.tube(rail, 0.04, M["brass"])
        # the loom: down the pillar's foot, across the coaming, in under the roll
        mats = (M["rubber"], M["red"], M["rubber"], M["brass"], M["rubber"])
        for k, m in enumerate(mats):
            o = (k - 2) * 0.07
            x0 = side * 7.55
            way = [(x0, far - 0.5 + o * 0.4, zb + 1.3), (x0 - side * 0.05, far - 0.55 + o * 0.4, zb + 0.5),
                   (x0 - side * 0.25, far - 0.75 + o, on(x0, far - 0.8) + 0.07),
                   (side * 6.3, 8.9 + o, on(side * 6.3, 8.9) + 0.05 + 0.02 * (k % 2)),
                   (side * 5.5, 7.2 + o, on(side * 5.5, 7.2) + 0.05),
                   (side * 5.2 + o, 6.0, on(side * 5.2, 6.0) + 0.05),
                   (side * 5.1 + o, 4.9, on(side * 5.1, 4.9) + 0.02),
                   (side * 5.1 + o, 4.4, on(side * 5.1, 4.4) - 0.4)]
            B.tube(way, 0.03, m)
        for x, y in ((side * 6.1, 8.5), (side * 5.33, 6.6)):
            B.box((x, y, on(x, y) + 0.05), (0.2, 0.45, 0.11), M["steel_light"], 0.02, rot=(0, 0, R(side * -25)))


def instruments(K):
    """The pods, wells, dials, switches and lights of the dash, each where places.COCKPIT puts it."""
    V, M = K.V, K.M
    L = places.COCKPIT
    mid = dash_depth(0.0)
    # the binnacle's hood over the lines' bar: a visor that stands towards the seat
    K.pod(L["message"], mid - 0.18, 0.1, mid - 0.04, M["steel_dark"], lip=(9, 2.2, 9, 4), floor=M["screen_dim"],
          name="message")
    # the middle plate, and on it the hull's bar, the two screens and the crosses' tray
    K.block((286, 378.5, 388, 170), mid - 0.05, mid + 0.3, M["steel_dark"], 1.5, name="middle_plate")
    for sx, sy in ((291, 383), (669, 383), (291, 500), (669, 500), (410, 383), (550, 383)):
        K.screw(sx, sy, mid - 0.05, 1.8)
    K.pod(L["hull_bar"], mid - 0.12, 0.06, mid, M["steel"], lip=(5, 2.6, 5, 2.6), name="hull_bar")
    for key in ("display", "radar"):
        P = L[key]
        face = K.pod(P, mid - 0.34, 0.17, mid, M["steel"], lip=(9, 8, 9, 8), floor=M["screen"], bevel=2.0, name=key)
        for sx, sy in ((face[0] + 4, face[1] + 4), (face[0] + face[2] - 4, face[1] + 4),
                       (face[0] + 4, face[1] + face[3] - 4), (face[0] + face[2] - 4, face[1] + face[3] - 4)):
            K.screw(sx, sy, mid - 0.34, 1.7)
        # a visor over each screen
        visor = V.rect((face[0] - 1, face[1] - 2.5, face[2] + 2, 3.0), mid - 0.56)
        hexa(visor, [back(p, mid - 0.3) for p in visor], M["pad"], V.px(0.8, mid))
    K.pod(L["crosses"], mid - 0.2, 0.09, mid, M["steel"], lip=(8, 5, 8, 5), name="crosses")
    # between the screens: a keypad, three lights over it, a row of toggles under
    K.block((416, 398, 128, 86), mid - 0.14, mid, M["iron"], 1.5)
    for row in range(3):
        for col in range(5):
            K.block((424 + col * 23, 420 + row * 14.5, 19, 10.5), mid - 0.2, mid - 0.1,
                    M["steel_light"] if (row, col) in ((0, 4), (2, 0)) else M["rubber"], 1.0)
    for k, m in enumerate((M["lamp_amber"], M["lamp_off"], M["lamp_green"], M["lamp_green"], M["lamp_off"])):
        K.lamp(430 + k * 25, 408, 3.4, mid - 0.14, m)
    for k in range(6):
        K.toggle(426 + k * 21.6, 472, mid - 0.14, k not in (1, 4))
    # the left of the dash: three dials, a hazard band, a vent
    for k, (needle, m) in enumerate(((-70, M["brass"]), (25, M["steel"]), (95, M["brass"]))):
        px = 132 + k * 54
        y = K.proud(dash_depth, px - 22, px + 22)
        K.dial(px, 420, 18.5, y - 0.16, y + 0.03, needle, m, deep=0.08)
    for k in range(4):
        K.stripes((108 + k * 41, 384, 41, 9), K.proud(dash_depth, 108 + k * 41, 149 + k * 41, 0.03), 10.25)
    K.grille((112, 452, 46, 60), K.proud(dash_depth, 112, 158, 0.08), mid + 0.2, 7)
    for k, m in enumerate((M["lamp_red"], M["lamp_off"], M["lamp_amber"])):
        K.lamp(116 + k * 16, 529, 3.6, K.proud(dash_depth, 110 + k * 16, 122 + k * 16, 0.05), m)
    # the right: a vent, a row of warning lights with their toggles, two knobs
    K.grille((690, 392, 96, 34), K.proud(dash_depth, 690, 786, 0.1), mid + 0.2, 4)
    for k, m in enumerate((M["lamp_red"], M["lamp_amber"], M["lamp_off"], M["lamp_green"])):
        y = K.proud(dash_depth, 798 + k * 17, 810 + k * 17)
        K.lamp(804 + k * 17, 400, 3.8, y - 0.06, m)
        K.toggle(804 + k * 17, 420, y - 0.04, k % 2 == 0)
    for k in range(4):
        K.stripes((690 + k * 43, 440, 43, 8), K.proud(dash_depth, 690 + k * 43, 733 + k * 43, 0.03), 10.75)
    for px, py, r, turn in ((702, 468, 12, 40), (838, 470, 14, -60)):
        K.knob(px, py, r, K.proud(dash_depth, px - r, px + r, 0.03), mark=turn)
    # the panels' joints, where the dash begins to curve, and a row of screws under the roll
    for side in (-1, 1):
        x = side * 2.42
        B.tube([(x, dash_depth(x) - 0.003, -1.72), (x, dash_depth(x) - 0.003, -6.0)], 0.01, M["black"])
        for k in range(7):
            px = 480 + side * (250 + k * 33)
            K.screw(px, dash_top(px) + 9.5, K.proud(dash_depth, px - 2, px + 2), 1.5, M["steel_light"])
    # the two columns at the ends: the throttle's and the tank's wells, the lance's light and the pieces
    yl = K.proud(dash_depth, 16, 100, 0.25)
    K.pod(L["slider"], yl, 0.07, yl + 0.3, M["steel"], lip=(1.5, 9, 3, 9), name="slider")
    K.pod(L["fuel"], yl, 0.07, yl + 0.3, M["steel"], lip=(3, 9, 7, 9), name="fuel")
    for sx, sy in ((92.5, 374), (92.5, 506), (23, 374), (23, 506)):
        K.screw(sx, sy, yl, 1.6)
    yr = K.proud(dash_depth, 872, 960, 0.25)
    K.pod(L["meter"], yr, 0.07, yr + 0.3, M["brass"], lip=(7, 9, 1, 6), name="meter")
    K.pod(L["pieces"], yr, 0.07, yr + 0.3, M["steel_dark"], lip=(1, 9, 3, 9), name="pieces")
    K.grille((876, 452, 44, 60), yr + 0.03, yr + 0.3, 7, M["steel"])


def throttle(K):
    """The throttle's quadrant in the foreground at the left: a slotted box and two levers with grips."""
    V, M = K.V, K.M
    yf, yb = 3.0, 3.52
    K.block((96, 506, 142, 80), yf, yb, M["steel_dark"], 2.0, name="quadrant")
    top = V.S(0, 506, yf)[2]
    mat_ = V.rect((101, 506, 132, 1), yf + 0.04)
    hexa([(p[0], p[1], top + 0.012) for p in mat_[:2]] + [(p[0], yb - 0.04, top + 0.012) for p in mat_[1::-1]],
         [(p[0], p[1], top - 0.02) for p in mat_[:2]] + [(p[0], yb - 0.04, top - 0.02) for p in mat_[1::-1]],
         M["pad"], 0.004)
    for k, (px, lean, m) in enumerate(((132, 0.34, M["paint"]), (188, 0.12, M["steel_light"]))):
        x = V.S(px, 0, yf)[0]
        B.box((x, (yf + yb) / 2, top + 0.012), (0.06, yb - yf - 0.14, 0.012), M["black"])
        for kk in range(5):
            B.box((x + 0.07, yf + 0.1 + kk * 0.08, top + 0.016), (0.035, 0.012, 0.008), M["steel_light"])
        foot = (x, (yf + yb) / 2 + 0.05, top - 0.05)
        head = (x, foot[1] - lean, top + 0.52)
        B.tube([foot, ((foot[0] + head[0]) / 2, (foot[1] + head[1]) / 2 - 0.02, (foot[2] + head[2]) / 2), head], 0.026,
               M["steel_light"])
        B.cyl(head, 0.075, 0.3, m, rot=(0, R(90), 0), verts=24, bevel=0.02)
        for dx in (-0.1, 0.0, 0.1):
            B.torus((head[0] + dx, head[1], head[2]), 0.076, 0.008, M["black"], rot=(0, R(90), 0))
    for sx, sy in ((101, 512), (233, 512)):
        K.screw(sx, sy, yf, 2.2, M["steel_light"])


def grip(K, neck, top, size=1.0):
    """A hand grip from its foot to its head: a boot, a brass collar, a ribbed column, a head with a button
    and a hat, and a guard before it."""
    M = K.M
    d = top - neck
    rot = d.to_track_quat("Z", "Y").to_euler()
    u = size
    B.cyl((neck[0], neck[1], neck[2] + 0.05 * u), 0.19 * u, 0.12 * u, M["rubber"], verts=24, r2=0.1 * u)
    B.torus(tuple(neck + d * 0.2), 0.105 * u, 0.022 * u, M["brass"], rot=rot)
    B.cyl(tuple(neck + d * 0.56), 0.085 * u, d.length * 0.8, M["pad"], rot=rot, verts=24, bevel=0.02 * u)
    for t in (0.36, 0.52, 0.68):
        B.torus(tuple(neck + d * t), 0.088 * u, 0.012 * u, M["black"], rot=rot)
    B.ball(tuple(top), 0.115 * u, M["pad"], scale=(1.0, 1.15, 0.8), rot=rot, segs=32)
    B.cyl((top[0] - 0.02 * u, top[1] - 0.05 * u, top[2] + 0.088 * u), 0.03 * u, 0.03 * u, M["button"], rot=rot,
          verts=16, bevel=0.006 * u)
    B.box((top[0] + 0.06 * u, top[1] + 0.02 * u, top[2] + 0.075 * u), (0.045 * u, 0.045 * u, 0.05 * u),
          M["steel_light"], 0.01 * u, rot=rot)
    out = mathutils.Vector((0, 0.08 * u, 0))
    B.tube([tuple(neck + d * 0.24 + out), tuple(neck + d * 0.4 + out * 2.5), tuple(neck + d * 0.7 + out * 2.5),
            tuple(neck + d * 0.9 + out)], 0.016 * u, M["steel_light"])


def stick(K):
    """The stick in the foreground at the right: a console box with the grip on it."""
    V, M = K.V, K.M
    yf, yb = 3.0, 3.52
    K.block((716, 510, 150, 80), yf, yb, M["steel_dark"], 2.0, name="stick_box")
    z0 = V.S(0, 510, yf)[2]
    mat_ = V.rect((721, 510, 140, 1), yf + 0.04)
    hexa([(p[0], p[1], z0 + 0.012) for p in mat_[:2]] + [(p[0], yb - 0.04, z0 + 0.012) for p in mat_[1::-1]],
         [(p[0], p[1], z0 - 0.02) for p in mat_[:2]] + [(p[0], yb - 0.04, z0 - 0.02) for p in mat_[1::-1]],
         M["pad"], 0.004)
    x0 = V.S(782, 0, yf)[0]
    for k, m in enumerate((M["lamp_amber"], M["lamp_off"], M["lamp_green"])):
        B.cyl((x0 + 0.26 + k * 0.1, yf + 0.14, z0 + 0.022), 0.028, 0.03, m, verts=16, bevel=0.006)
    for sx, sy in ((721, 516), (861, 516)):
        K.screw(sx, sy, yf, 2.2, M["steel_light"])
    grip(K, mathutils.Vector((x0, (yf + yb) / 2 + 0.02, z0)),
         mathutils.Vector((x0 - 0.03, (yf + yb) / 2 - 0.1, z0 + 0.5)))


def cockpit(common):
    """The tug's cockpit from the seat: says how to render it."""
    if places.NEXT_IS_LIVE:
        return cockpit_next(common)
    L = places.COCKPIT
    win = L["window"]
    V = View(win[0] + win[2] / 2, win[1] + win[3] / 2)
    K = Maker(V, materials(common))
    far = 11.0
    xi, zt, zb = canopy(K, win, far)
    cols = dash(K, far, zb, dash_depth, dash_top, K.M["paint"], K.M["coaming"])
    coaming_fittings(K, cols, far, zb)
    instruments(K)
    throttle(K)
    stick(K)
    # looms in the foreground: from the quadrant and from the stick's foot, off under the dash
    K.loom([(244, 548, 3.3), (262, 520, 3.9), (282, 512, 4.6), (290, 548, 5.0)], 2.4,
           (K.M["rubber"], K.M["brass"], K.M["rubber"], K.M["red"]), 4.5, 3)
    K.loom([(690, 556, 3.3), (676, 530, 3.9), (700, 500, 4.9), (716, 548, 5.2)], 2.4,
           (K.M["rubber"], K.M["rubber"], K.M["brass"]), 4.5, 4)
    V.camera()
    # the cabin's lamp over the seat, the star through the glass, the instruments' glow from below
    B.world((60, 72, 100), 0.3)
    B.lamp((0.0, 1.4, 3.0), 300, (255, 236, 212), kind="AREA", size=2.5, rot=(R(40), 0, 0))
    for side in (-1, 1):
        B.lamp((side * 5.2, 9.8, 0.5), 160, (255, 232, 206), radius=0.5)
    star_light(1.6, pal("glow", 28), way=(0.5, -1.0, -0.36))
    mid = dash_depth(0.0)
    for px in (350, 610):
        point(V, px, 448, mid - 0.9, 14.0, pal("signal", 11), 0.25)
    point(V, 480, 356, mid - 0.7, 1.6, pal("signal", 10), 0.2)
    point(V, 480, 548, mid - 1.3, 9.0, pal("signal", 11), 0.3)
    point(V, 200, 560, 3.4, 5.0, pal("glow", 20), 0.25)
    point(V, 760, 560, 3.8, 5.0, pal("glow", 20), 0.25)
    point(V, 902, 410, 3.6, 1.2, pal("stop", 6), 0.1)
    return dict(width=1920, height=1080, samples=64, clear=True)


# ---------------------------------------------------------------------------------------------
# The tug's redesigned cockpit: a shaped canopy round the view and one console under it. Everything is
# laid out on the screen (pixels of 960 x 540) and given a depth, so a housing's outline, its chamfer and
# its wells are where places.py and the numbers below put them, and the depths only light and shade them.


def inset(poly, d):
    """A polygon (pixels) moved in by d, its corners mitred."""
    n = len(poly)

    def moved(sign):
        lines = []
        for i in range(n):
            (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
            length = math.hypot(x1 - x0, y1 - y0) or 1.0
            nx, ny = -(y1 - y0) / length * sign, (x1 - x0) / length * sign
            lines.append((x0 + nx * d, y0 + ny * d, x1 - x0, y1 - y0))
        out = []
        for i in range(n):
            ax, ay, adx, ady = lines[i - 1]
            bx, by, bdx, bdy = lines[i]
            den = adx * bdy - ady * bdx
            if abs(den) < 1e-9:
                out.append((bx, by))
            else:
                t = ((bx - ax) * bdy - (by - ay) * bdx) / den
                out.append((ax + adx * t, ay + ady * t))
        return out

    def area(p):
        return abs(sum(p[i][0] * p[(i + 1) % n][1] - p[(i + 1) % n][0] * p[i][1] for i in range(n)))

    a, b = moved(1.0), moved(-1.0)
    return a if area(a) < area(b) else b


def chamfered(x, y, w, h, c):
    """A rectangle with its corners cut by c pixels (one number, or top left, top right, bottom right,
    bottom left)."""
    tl, tr, br, bl = c if isinstance(c, tuple) else (c, c, c, c)
    pts = [(x + tl, y), (x + w - tr, y), (x + w, y + tr), (x + w, y + h - br), (x + w - br, y + h), (x + bl, y + h),
           (x, y + h - bl), (x, y + tl)]
    out = []
    for p in pts:
        if not out or math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) > 1e-6:
            out.append(p)
    if math.hypot(out[0][0] - out[-1][0], out[0][1] - out[-1][1]) < 1e-6:
        out.pop()
    return out


def disc_of(cx, cy, r, n=40):
    """A circle of radius r pixels about a pixel, as a polygon."""
    return [(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n)) for k in range(n)]


def other_side(poly):
    """A polygon of the left half of the screen, as it lies in the right half."""
    return [(960.0 - x, y) for x, y in reversed(poly)]


def worn(name, col, wear, radius, rough=0.55, metal=0.0, edge=0.05, chips=0.8, scale=9.0, bump=0.2, bscale=40.0,
         grain=0.3):
    """A painted or blued surface worn to `wear` at its edges (as far in as `radius`) and in a few chips
    elsewhere: where the surface turns the paint is gone, more in some places than in others."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(b.outputs[0], out.inputs[0])
    co = nt.nodes.new("ShaderNodeTexCoord")

    def maths(op, a, c=None, d=None):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for at, v in ((0, a), (1, c), (2, d)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[at].default_value = v
            else:
                nt.links.new(v, n.inputs[at])
        return n.outputs[0]

    def noise(size, detail):
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = size
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = 0.7
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
        return n.outputs[0]

    def step(value, at, width=0.02):
        r = nt.nodes.new("ShaderNodeValToRGB")
        r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = at, (0, 0, 0, 1)
        r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = min(1.0, at + width), (1, 1, 1, 1)
        nt.links.new(value, r.inputs[0])
        return r.outputs[0]

    geo = nt.nodes.new("ShaderNodeNewGeometry")
    bev = nt.nodes.new("ShaderNodeBevel")
    bev.samples = 6
    bev.inputs["Radius"].default_value = radius
    dot = nt.nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    nt.links.new(geo.outputs["True Normal"], dot.inputs[0])
    nt.links.new(bev.outputs["Normal"], dot.inputs[1])
    turned = maths("SUBTRACT", 1.0, maths("ABSOLUTE", dot.outputs["Value"]))
    at_edges = step(maths("MULTIPLY", turned, maths("MULTIPLY_ADD", noise(scale, 5.0), 1.7, 0.15)), edge)
    in_chips = step(noise(scale * 0.4, 6.0), chips, 0.03)
    mask = maths("MAXIMUM", at_edges, in_chips)
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    nt.links.new(mask, mix.inputs[0])
    mix.inputs[6].default_value = B.lin(col)
    mix.inputs[7].default_value = B.lin(wear)
    colour = mix.outputs[2]
    if grain:
        mx = nt.nodes.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.blend_type = "MULTIPLY"
        mx.inputs[0].default_value = grain
        nt.links.new(colour, mx.inputs[6])
        nt.links.new(noise(bscale * 0.5, 4.0), mx.inputs[7])
        colour = mx.outputs[2]
    nt.links.new(colour, b.inputs["Base Color"])
    nt.links.new(maths("MULTIPLY_ADD", mask, 0.75 - metal, metal), b.inputs["Metallic"])
    nt.links.new(maths("MULTIPLY_ADD", mask, -0.18, rough), b.inputs["Roughness"])
    if bump:
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump
        nt.links.new(noise(bscale, 5.0), bp.inputs["Height"])
        nt.links.new(bp.outputs[0], b.inputs["Normal"])
    return m


def console_materials(M):
    """The redesigned cockpit's materials, added to the cockpit's."""
    M = materials(M)
    M.update({
        # burnt orange paint and dark gunmetal, both worn to bare steel where they turn
        "orange": worn("orange", pal("paint", 8), pal("steel", 9), 0.024, 0.55, edge=0.03, chips=0.82, scale=11.0),
        "orange_far": worn("orange_far", pal("paint", 8), pal("steel", 9), 0.05, 0.55, edge=0.04, chips=0.8,
                           scale=6.0),
        "gun": worn("gun", pal("grey", 7), pal("steel", 12), 0.02, 0.5, 0.1, edge=0.05, chips=0.9, scale=12.0,
                    bump=0.12, grain=0.25),
        "gun_far": worn("gun_far", pal("grey", 7), pal("steel", 12), 0.045, 0.5, 0.1, edge=0.05, chips=0.88,
                        scale=6.0, bump=0.12, grain=0.25),
        "gun_dark": B.mat("gun_dark", pal("grey", 4), 0.65, 0.1, bump=0.15, bscale=50, grain=0.3),
        "bare": B.mat("bare", pal("steel", 10), 0.35, 0.8, grain=0.2),
        "copper": B.mat("copper", pal("paint", 10), 0.32, 0.9, grain=0.2),
        "uphol": B.mat("uphol", pal("grey", 4), 0.6, bump=0.6, bscale=140, grain=0.3),
        "stitch": B.mat("stitch", pal("grey", 10), 0.8),
        "cyan": B.glow("cyan", pal("signal", 11), 1.5),
        "lamp_warm": B.glow("lamp_warm", pal("glow", 27), 5.0),
        "well": B.mat("well", (4, 4, 6), 0.9),
        "hazard": B.mat("hazard", pal("mark", 0), 0.6, emit=0.45, wear=pal("grey", 2), wscale=14.0, wamount=0.66),
        "key": B.mat("key", pal("grey", 5), 0.7, bump=0.2, bscale=90),
    })
    return M


class Builder(Maker):
    """The solids of the redesigned cockpit: housings with chamfers and wells, seats, fasteners."""

    def mouth(self, P, yf, k):
        """The mouth of a well whose floor is seen exactly in P: the floor lies k of the face's depth behind
        it, so the walls away from the view's middle show, each a few pixels wide."""
        g = self.opening(P, yf, yf * (1.0 + k))
        return (P[0] - g[0], P[1] - g[1], P[2] + g[0] + g[2], P[3] + g[1] + g[3])

    def raised(self, outline, yb, rise, chamfer, m, wells=(), seats=(), k=0.008, bevel=0.5, floor=None,
               name="housing"):
        """A housing: its outline (pixels) lies at depth yb, its face `chamfer` pixels inside that and `rise`
        nearer. `wells` are screen rectangles sunk in the face (each seen exactly, its floor plain); `seats`
        are round ones (x, y, radius). Returns the face's depth."""
        V, M = self.V, self.M
        yf = yb - rise
        top = inset(outline, chamfer) if chamfer else list(outline)
        n = len(outline)
        pts = [V.S(px, py, yb) for px, py in outline] if chamfer else []
        faces = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)] if chamfer else []
        first = len(pts)
        loops = [top]
        for P in wells:
            mo = self.mouth(P, yf, k)
            loops.append([(mo[0], mo[1]), (mo[0] + mo[2], mo[1]), (mo[0] + mo[2], mo[1] + mo[3]),
                          (mo[0], mo[1] + mo[3])])
        for cx, cy, r in seats:
            loops.append(disc_of(cx, cy, r))
        for loop in loops:
            pts += [V.S(px, py, yf) for px, py in loop]
        tris = mathutils.geometry.tessellate_polygon(
            [[mathutils.Vector((px, py, 0.0)) for px, py in loop] for loop in loops])
        faces += [tuple(first + i for i in t) for t in tris]
        # the wells' walls, and their floors
        at = first + len(top)
        yw = yf * (1.0 + k)
        for P in wells:
            deep = len(pts)
            pts += V.rect(P, yw, 0.5)
            faces += [(at + i, at + (i + 1) % 4, deep + (i + 1) % 4, deep + i) for i in range(4)]
            at += 4
            hexa(V.rect(P, yw, 3.0), V.rect(P, yw + 0.05, 3.0), floor or M["well"], name=name + "_floor")
        for cx, cy, r in seats:
            under = disc_of(cx, cy, r + 3.0)
            mesh([V.S(px, py, yf + 0.05) for px, py in under], [tuple(range(len(under)))], floor or M["well"],
                 name=name + "_seat")
        mesh(pts, faces, m, V.px(bevel, yf), name=name)
        return yf

    def border(self, P, yf, k, m, width=1.5, gap=0.2):
        """A thin lit line round a well's mouth, on the face."""
        V = self.V
        mo = self.mouth(P, yf, k)
        inner, outer = V.rect(mo, yf - 0.004, gap), V.rect(mo, yf - 0.004, gap + width)
        mesh(outer + inner, [(i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i) for i in range(4)], m, name="border")

    def fastener(self, cx, cy, y, r=1.5, chip=None):
        """A recessed fastener on a face at depth y: a dark seat with a head in it, and (on paint) the bare
        metal the paint has left round it."""
        V, M = self.V, self.M
        c = V.S(cx, cy, y)
        rr = V.px(r, y)
        if chip is not None:
            B.cyl((c[0] + rr * 0.3, y - 0.002, c[2] - rr * 0.2), rr * 2.3, 0.004, chip, rot=(R(90), 0, 0), verts=7,
                  smooth=False)
        B.cyl((c[0], y - 0.004, c[2]), rr * 1.55, 0.008, M["black"], rot=(R(90), 0, 0), verts=14)
        B.cyl((c[0], y - 0.008, c[2]), rr, 0.016, M["steel_light"], rot=(R(90), 0, 0), verts=12, bevel=rr * 0.2)

    def hazard(self, r, yf, step=9.0):
        """A hazard band on a face: slanted yellow bars on a dark plate."""
        V, M = self.V, self.M
        self.block(r, yf, yf + 0.06, M["black"], 0.3)
        for i in range(0, int(r[2] // step), 2):
            x0 = r[0] + i * step
            near = [V.S(x0 + 3, r[1] + 0.6, yf - 0.006), V.S(x0 + step + 1, r[1] + 0.6, yf - 0.006),
                    V.S(x0 + step - 2, r[1] + r[3] - 0.6, yf - 0.006), V.S(x0, r[1] + r[3] - 0.6, yf - 0.006)]
            hexa(near, [back(p, yf + 0.01) for p in near], M["hazard"])

    def switch(self, cx, cy, y, up=True):
        """A small toggle switch on its nut."""
        V, M = self.V, self.M
        c = V.S(cx, cy, y)
        s = V.px(1, y)
        B.cyl((c[0], y - 0.008, c[2]), 2.6 * s, 0.02, M["steel_light"], rot=(R(90), 0, 0), verts=6, smooth=False)
        B.cyl((c[0], y - 0.05, c[2] + (0.02 if up else -0.02)), 0.9 * s, 0.1, M["steel_light"],
              rot=(R(112 if up else 68), 0, 0), verts=10, r2=1.5 * s)

    def slots(self, r, y, count, m=None, upright=False):
        """Dark slots in a face: a vent."""
        V, M = self.V, self.M
        for i in range(count):
            if upright:
                step = r[2] / count
                part = (r[0] + i * step + step * 0.22, r[1], step * 0.56, r[3])
            else:
                step = r[3] / count
                part = (r[0], r[1] + i * step + step * 0.22, r[2], step * 0.56)
            hexa(V.rect(part, y - 0.004), V.rect(part, y + 0.03), m or M["black"], name="slot")


def console_depth(x):
    """How far the redesigned dash's face is from the eye, across the cabin: level under the view, so that
    its housings lie in one plane, and nearer the seat at its two ends."""
    return max(4.2, 5.6 - 0.9 * max(0.0, abs(x) - 3.75) ** 2)


def console_top(px):
    """The row of the redesigned dash's top edge: level under the view, a little lower at its ends, where
    the dash comes towards the seat."""
    t = min(1.0, max(0.0, (abs(px - 480) - 330) / 100.0))
    return 348.4 + 10.0 * t * t * (3 - 2 * t)


def pillar_edge(y):
    """The column of the left pillar's inner edge at a row: wide under the brow, waisted, wide again at
    its foot."""
    if y <= 190.0:
        return 44.0 - 8.0 * (y - 50.0) / 140.0
    if y <= 300.0:
        t = (y - 190.0) / 110.0
        return 36.0 + 10.0 * t * t * (3 - 2 * t)
    return 46.0


def console_canopy(K, win, far):
    """The canopy round the glass: the hull's wall and the glass's dark seal, a reveal that slopes from the
    glass out towards the seat, and over it the frame: two pillars that are waisted and turn into the brow
    through a rounded corner, the brow with the cabin lamp and vents, conduits, fasteners and hazard marks.
    Nothing of it is nearer the view's middle than the seal, so nothing of it stands in the view."""
    V, M = K.V, K.M
    big = (-3000, -3000, 6960, 6540)
    ring(V.rect(big, far), V.rect(win, far), V.rect(win, far + 0.4), V.rect(big, far + 0.4), M["black"], name="hull")
    seal = 3.0
    ring(V.rect(win, far - 0.05, seal), V.rect(win, far - 0.05), V.rect(win, far + 0.05),
         V.rect(win, far + 0.05, seal), M["glass"], name="glass_edge")
    # the reveal: from the seal, sloping out and towards the seat
    near, grow = 9.5, (38.0, 16.0, 38.0, 12.0)
    inner, outer = V.rect(win, far - 0.06, seal), V.rect(win, near, grow)
    mesh(inner + outer, [(i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i) for i in range(4)], M["orange_far"], name="reveal")

    def reveal_depth(out):
        """The reveal's depth `out` pixels from the glass, at a pillar."""
        return (far - 0.06) - (far - 0.06 - near) * (out - seal) / (grow[0] - seal)

    # the frame's outline, from the middle of the brow down the left pillar, and the same on the right
    left = [(480.0, 5.5), (100.0, 5.5), (84.0, 5.8), (72.0, 6.6), (64.5, 8.2), (58.0, 11.0), (53.5, 15.5),
            (49.5, 22.0), (46.5, 32.0), (44.6, 42.0)]
    left += [(pillar_edge(y), float(y)) for y in range(50, 301, 10)] + [(46.0, 400.0), (-10.0, 400.0), (-10.0, -10.0)]
    outline = left + [(960.0 - x, y) for x, y in reversed(left[1:])]
    yf = K.raised(outline, 9.42, 0.22, 2.2, M["gun_far"], name="frame")
    # the cabin lamp in the middle of the brow, caged, and vents either side of it
    K.raised([(426, -6), (534, -6), (529, 8.6), (431, 8.6)], yf, 0.12, 1.2, M["steel"], name="lamp_housing")
    K.block((438, 1.6, 84, 5.0), yf - 0.14, yf - 0.08, M["lamp_warm"], 0.4, name="cabin_lamp")
    for k in range(7):
        K.block((443.5 + k * 12, 0.8, 1.6, 6.6), yf - 0.18, yf - 0.12, M["steel_dark"], 0.0)
    for side in (-1, 1):
        for k in range(8):
            K.block((480 + side * (150 + k * 9) - 3, 1.2, 6, 2.6), yf - 0.003, yf + 0.03, M["black"], 0.0)
        for px in (70, 230, 330):
            K.fastener(480 + side * px, 2.8, yf, 1.2)
    for side in (-1, 1):
        def at(px, side=side):
            return 480.0 + side * (480.0 - px)

        def poly(pts, side=side):
            return pts if side > 0 else other_side(pts)
        # conduits up the pillar and away over the corner, clipped to it
        for px, r, m in ((9.0, 2.3, M["copper"]), (15.5, 1.5, M["rubber"])):
            way = [(px, 400), (px, 250), (px, 96), (px + 2, 64), (px + 10, 38), (px + 26, 18), (px + 52, -8)]
            B.tube([V.S(at(x), y, yf - 0.06) for x, y in way], V.px(r, yf), m)
        for py in (118, 214, 308):
            K.block((at(12.5) - 8.5, py - 3, 17, 6), yf - 0.13, yf, M["steel"], 0.8)
            for dx in (-6, 6):
                K.screw(at(12.5) + dx, py, yf - 0.13, 1.0, M["steel_light"])
        # a vent in the pillar's face, a service plate, and fasteners down its edge
        K.raised(poly(chamfered(21, 132, 13, 34, 2)), yf, 0.03, 0.8, M["gun_dark"], name="vent_plate")
        K.slots((at(27.5) - 4.5, 135, 9, 28), yf - 0.03, 7)
        K.raised(poly(chamfered(21, 62, 15, 26, 3)), yf, 0.04, 1.0, M["orange_far"], name="service_plate")
        for sx, sy in ((23.5, 65), (33.5, 65), (23.5, 85), (33.5, 85)):
            K.fastener(at(sx), sy, yf - 0.04, 0.9, M["bare"])
        for py in (56, 104, 176, 232, 288):
            K.fastener(at(pillar_edge(py) - 6.5), py, yf, 1.4)
        for px, py in ((60, 2.8), (30, 12), (22, 34)):
            K.fastener(at(px), py, yf, 1.3)
        # hazard marks on the reveal, at the pillar's waist
        x0, x1 = 40.0, 59.5
        plate = [(x0, 206), (x1, 206), (x1, 272), (x0, 272)]
        mesh([V.S(at(x), y, reveal_depth(64 - x) - 0.02) for x, y in plate], [(0, 1, 2, 3)], M["black"], name="mark")
        for i in range(5):
            y0 = 209 + i * 12.5
            bar = [(x0 + 1, y0 + 7), (x1 - 1, y0), (x1 - 1, y0 + 5.5), (x0 + 1, y0 + 12.5)]
            mesh([V.S(at(x), y, reveal_depth(64 - x) - 0.03) for x, y in bar], [(0, 1, 2, 3)], M["hazard"], name="mark")
        # fasteners along the reveal by the glass
        for py in range(40, 340, 60):
            K.fastener(at(57.5), py, reveal_depth(6.5) - 0.01, 0.9, M["bare"])
        # the pillar's foot, where it turns into the dash
        foot = [(-6, 298), (20, 311), (47, 333), (59.5, 345), (110, 349.5), (110, 384), (-6, 384)]
        yfoot = K.raised(poly(foot), 6.4, 0.3, 2.6, M["gun"], name="foot")
        K.raised(poly([(4, 318), (22, 326), (44, 345), (44, 362), (4, 362)]), yfoot, 0.05, 1.2, M["orange"],
                 name="foot_plate")
        for sx, sy in ((9, 326), (38, 348), (9, 356), (38, 356)):
            K.fastener(at(sx), sy, yfoot - 0.05, 1.2, M["bare"])
        K.fastener(at(98), 357, yfoot, 1.5)
        K.fastener(at(64), 353, yfoot, 1.5)
    return V.S(0, win[1] + win[3] + seal, far)[2]


def console_pad(K, cols):
    """The padded coaming along the dash's top edge: a fat roll of dark upholstery in segments, stitched
    along its upper side."""
    V, M = K.V, K.M
    r = 0.045
    B.tube([(x, y - 0.005, z) for x, y, z in cols], r, M["uphol"], name="pad")
    for i, (x, y, z) in enumerate(cols):
        if i % 5 == 0 and abs(V.f * x / y) <= 372:
            B.torus((x, y - 0.005, z), r * 1.01, 0.0055, M["black"], rot=(0, R(90), 0))
    x, a = -3.6, R(40)
    while x < 3.6:
        y = console_depth(x)
        z = (V.vy - console_top(V.vx + V.f * x / y)) / V.f * y
        B.box((x, y - 0.005 - r * math.cos(a) - 0.002, z + r * math.sin(a)), (0.03, 0.006, 0.009), M["stitch"],
              rot=(R(-50), 0, 0))
        x += 0.056


def console_instruments(K, L, vent, craft):
    """The console's housings, each with the wells places.py gives it: the strip for the lines over the hull's
    bar, the two screens either side of the middle cluster, the dials' panel, the bars' panel and the two
    reinforced housings at the ends."""
    V, M = K.V, K.M
    mid = console_depth(0.0)
    base = mid - 0.02

    # the dials' panel (left) and the bars' panel (right): painted, their inner edges under the screens' housings
    yl = K.proud(console_depth, 96, 196)
    seats = [(L["compass"][0] + 32, L["compass"][1] + 32, 33.0)]
    for key in ("gauge_speed", "gauge_integrity"):
        seats.append((L[key][0] + 18, L[key][1] + 18, 19.0))
    yd = K.raised(chamfered(96.5, 380, 100, 150, (9, 0, 0, 9)), yl, 0.08, 1.5, M["orange"],
                  wells=[L["compass_plate"]], seats=seats, k=0.001, name="dials")
    for sx, sy in ((102, 392), (186, 392), (102, 442), (186, 442), (144, 478), (102, 524), (186, 524), (144, 524)):
        K.fastener(sx, sy, yd, 1.3, M["bare"])
    yr = K.proud(console_depth, 764, 864)

    def group(rows):
        """The well a column of bars lies in."""
        return (rows[0][0] - 2, rows[0][1] - 2, rows[0][2] + 4, rows[-1][1] + rows[-1][3] - rows[0][1] + 4)

    yb = K.raised(chamfered(763.5, 380, 100, 150, (0, 9, 9, 0)), yr, 0.08, 1.5, M["orange"],
                  wells=[group(vent), group(craft)], k=0.004, name="bars")
    for k, m in enumerate((M["lamp_red"], M["lamp_amber"], M["lamp_off"], M["lamp_green"])):
        K.lamp(791 + k * 17, 387.5, 2.7, yb - 0.01, m)
    for k in range(3):
        K.switch(794 + k * 22, 492, yb - 0.01, k != 1)
    K.raised(chamfered(777, 503, 78, 21, 2), yb, 0.03, 0.8, M["gun_dark"], name="vent_plate")
    K.slots((781, 506, 70, 15), yb - 0.03, 4)
    for sx, sy in ((858, 392), (858, 446), (858, 524), (772, 446), (772, 524)):
        K.fastener(sx, sy, yb, 1.3, M["bare"])

    # the strip for the lines, and under it the hull's bar: one stepped housing
    strip = [(142, 351), (818, 351), (826, 358.5), (826, 378.5), (675, 378.5), (668, 391.5), (292, 391.5),
             (285, 378.5), (134, 378.5), (134, 358.5)]
    ys = K.raised(strip, base, 0.1, 1.5, M["gun"], wells=[L["message"], L["hull_bar"]], k=0.009, name="strip")
    K.border(L["message"], ys, 0.009, M["cyan"], 0.8, 0.1)
    for sx in (139, 821):
        K.fastener(sx, 368, ys, 1.2)

    # the two screens: cast housings with cut corners, a lit line round the well, a shield over it
    for key, cut in (("display", (7, 6, 10, 11)), ("radar", (6, 7, 11, 10))):
        P = L[key]
        x0 = 190.0 if key == "display" else 551.0
        yf = K.raised(chamfered(x0, 392.5, 219, 137, cut), base, 0.16, 2.0, M["gun"], wells=[P], k=0.008, bevel=0.7,
                      name=key)
        K.border(P, yf, 0.008, M["cyan"], 1.1, 0.15)
        K.block((x0 + 6, 392.6, 207, 2.2), yf - 0.07, yf, M["pad"], 0.5, name="shield")
        for sx in (x0 + 14, x0 + 205):
            K.fastener(sx, 526, yf, 1.2)

    # the middle cluster: lamps, the keys the ship's lights are painted on, toggles, the craft's well; it
    # narrows to its foot
    cluster = [(412, 392.5), (548, 392.5), (551, 396.5), (551, 488), (546, 520), (530, 535.5), (430, 535.5),
               (414, 520), (409, 488), (409, 396.5)]
    yc = K.raised(cluster, base, 0.12, 2.0, M["gun"], wells=[L["crosses"]], k=0.01, name="cluster")
    for k, m in enumerate((M["lamp_amber"], M["lamp_red"], M["lamp_green"], M["lamp_green"], M["lamp_off"])):
        K.lamp(432 + k * 24, 405.5, 3.0, yc - 0.01, m)
    lights = places.PANEL_LIGHTS
    for x in sorted({x for x, _, _, _ in lights})[::2]:
        for y in sorted({y for _, y, _, _ in lights}):
            K.block((x - 0.2, y - 0.2, 19.4, 9.4), yc - 0.045, yc, M["key"], 0.7, name="key")
    for k in range(6):
        K.switch(428 + k * 20.8, 476, yc - 0.01, k not in (1, 4))
    for sx, sy in ((415, 398), (545, 398), (417, 518), (543, 518)):
        K.fastener(sx, sy, yc, 1.2)
    K.raised(chamfered(446, 521, 68, 10, 2), yc, 0.03, 0.8, M["gun_dark"], name="foot_plate")
    K.slots((450, 523, 60, 6), yc - 0.03, 10, upright=True)

    # the two reinforced housings at the ends: the throttle's and the tank's wells, the lance's meter and power
    for keys, x0, w in ((("slider", "fuel"), 12.0, 84.0), (("meter", "power_bar"), 878.0, 71.0)):
        ye = K.proud(console_depth, x0, x0 + w, 0.22)
        yf = K.raised(chamfered(x0, 368, w, 146, 8), ye, 0.14, 2.5, M["gun"], wells=[L[k] for k in keys], k=0.006,
                      bevel=0.7, name="end")
        for sy in (374.5, 507.5):
            for t in (0.14, 0.5, 0.86):
                K.fastener(x0 + w * t, sy, yf, 1.4)
        # a strap across its head and its foot, and a hazard band under it
        for sy in (364.5, 511.5):
            K.raised(chamfered(x0 - 3, sy, w + 6, 4.5, 1.5), ye - 0.02, 0.2, 0.8, M["steel"], name="strap")
        K.hazard((x0 + 4, 519.5, w - 8, 7.5), ye - 0.02, 9.0)

    # the skirt along the foot of the dash
    skirt = [(-6, 531.5), (398, 531.5), (406, 537.5), (554, 537.5), (562, 531.5), (966, 531.5), (966, 560), (-6, 560)]
    ysk = K.raised(skirt, base + 0.01, 0.05, 1.2, M["steel_dark"], name="skirt")
    for px in list(range(30, 390, 60)) + list(range(570, 960, 60)):
        K.fastener(px, 536.5, ysk, 1.1)


def console_room(common, L, vent, craft):
    """The tug's redesigned cockpit from the seat, made for a set of places (places.COCKPIT_NEXT, its vent
    bars and its craft bars): says how to render it."""
    win = L["window"]
    V = View(win[0] + win[2] / 2, win[1] + win[3] / 2)
    K = Builder(V, console_materials(common))
    far = 11.0
    zb = console_canopy(K, win, far)
    cols = dash(K, far, zb, console_depth, console_top, K.M["gun_dark"], K.M["uphol"], seams=False, roll=False,
                lean=-0.2)
    console_pad(K, cols)
    console_instruments(K, L, vent, craft)
    V.camera()
    # the cabin's lamp in the brow, warm on the tops of things; the star through the glass; the instruments'
    # glow from below, faint, so that the foot of the dash is the darker
    B.world((60, 72, 100), 0.26)
    B.lamp((0.0, 2.2, 3.1), 1300, (255, 226, 190), kind="AREA", size=2.2, rot=(R(38), 0, 0))
    B.lamp((0.0, 0.6, -0.3), 650, (255, 236, 214), radius=1.0)
    B.lamp(V.S(480, 20, 8.6), 70, (255, 214, 160), radius=0.3)
    for side in (-1, 1):
        B.lamp((side * 5.2, 9.2, 1.4), 170, (255, 226, 196), radius=0.5)
    star_light(0.8, pal("glow", 28), way=(0.5, -1.0, -0.36))
    mid = console_depth(0.0)
    for px in (300, 660):
        point(V, px, 456, mid - 0.8, 7.0, pal("signal", 11), 0.25)
    point(V, 480, 362, mid - 0.6, 1.4, pal("signal", 10), 0.2)
    return dict(width=1920, height=1080, samples=64, clear=True)


def cockpit_next(common):
    """The redesigned cockpit, made for the redesigned places."""
    return console_room(common, places.COCKPIT_NEXT, places.VENT_BARS_NEXT, places.CRAFT_BARS_NEXT)


# ---------------------------------------------------------------------------------------------
# The launched craft's panel


def hornet_depth(x):
    """How far the small craft's dash is from the eye, across its cabin."""
    return max(2.8, 5.0 - 0.5 * max(0.0, abs(x) - 2.95) ** 2)


def hornet_top(px):
    """The row of its top edge: a hump over the radar, falling away to the sides."""
    t = min(1.0, max(0.0, (abs(px - 480) - 120) / 300.0))
    return 364.0 + 30.0 * t * t * (3 - 2 * t)


def hornet_panel(common):
    """A small craft's panel from its seat: a ribbed coaming under the glass, a humped dash with the radar
    hooded in its middle, the gauges' and the name's pods, and two grips in the foreground."""
    L = places.HORNET
    V = View(480, L["view_h"] / 2)
    K = Maker(V, materials(common))
    M = K.M
    far = 9.0
    # the sill: nothing of it is seen above the view's last row
    zb = V.S(0, L["view_h"] + 0.4, far + 0.1)[2]
    B.box((0, far, zb - 0.5), (40.0, 0.2, 1.0), M["steel"], 0.0)
    cols = dash(K, far - 0.1, zb - 0.02, hornet_depth, hornet_top, M["steel_dark"], M["coaming"], seams=False)
    # the coaming's ribs, which run with the sight, and a rail of rivets at the sill
    for i in range(2, 95, 2):
        x, y, z = cols[i]
        a, b = (x, y + 0.12, z - 0.02 - 0.12 * (z - zb) / (far - y)), (x, far - 0.2, zb)
        B.tube([a, b], 0.035, M["pad"] if i % 4 else M["steel"])
    for k in range(41):
        B.cyl((-8.0 + k * 0.4, far - 0.24, zb + 0.03), 0.04, 0.05, M["steel_light"], verts=12, bevel=0.008)
    mid = hornet_depth(0.0)
    # the radar in the hump, hooded, a hazard band over and under it
    face = K.pod(L["radar"], mid - 0.36, 0.17, mid, M["paint"], lip=(10, 9, 10, 9), floor=M["screen"], bevel=2.0,
                 name="radar")
    for sx, sy in ((face[0] + 4, face[1] + 4), (face[0] + face[2] - 4, face[1] + 4),
                   (face[0] + 4, face[1] + face[3] - 4), (face[0] + face[2] - 4, face[1] + face[3] - 4)):
        K.screw(sx, sy, mid - 0.36, 1.8)
    visor = V.rect((face[0] - 2, face[1] - 3, face[2] + 4, 3.5), mid - 0.62)
    hexa(visor, [back(p, mid - 0.3) for p in visor], M["pad"], V.px(0.8, mid))
    K.stripes((330, 381, 300, 9), mid - 0.03, 10)
    K.stripes((330, 522, 300, 9), mid - 0.03, 10)
    # the gauges' pod and the name's strip
    yg = K.proud(hornet_depth, 706, 834, 0.24)
    face = K.pod(L["gauges"], yg, 0.14, mid + 0.2, M["paint"], lip=(9, 9, 9, 9), bevel=2.0,
                 name="gauges")
    for sx, sy in ((face[0] + 4, face[1] + 4), (face[0] + face[2] - 4, face[1] + 4),
                   (face[0] + 4, face[1] + face[3] - 4), (face[0] + face[2] - 4, face[1] + face[3] - 4)):
        K.screw(sx, sy, yg, 1.8)
    K.pod(L["system_name"], K.proud(hornet_depth, 118, 342, 0.12), 0.06, mid + 0.2, M["steel"], lip=(7, 5, 7, 5),
          floor=M["screen_dim"], name="system_name")
    # three dials over the name, toggles under it, three knobs and their lights beside the radar, vents
    for k, needle in enumerate((-60, 30, 100)):
        px = 162 + k * 62
        y = K.proud(hornet_depth, px - 21, px + 21)
        K.dial(px, 410, 16.0, y - 0.14, y + 0.03, needle, M["brass"] if k != 1 else M["steel"], deep=0.08)
    for k, m in enumerate((M["lamp_green"], M["lamp_green"], M["lamp_amber"])):
        px = 580 + k * 35
        K.knob(px, 440, 10.5, K.proud(hornet_depth, px - 11, px + 11, 0.02), M["steel_light"],
               mark=(20, -50, 80)[k])
        K.lamp(px, 482, 4.2, K.proud(hornet_depth, px - 6, px + 6, 0.03), m)
    for k in range(5):
        K.toggle(150 + k * 40, 496, K.proud(hornet_depth, 146 + k * 40, 154 + k * 40, 0.02), k % 2 == 0)
    K.grille((346, 420, 62, 80), mid - 0.08, mid + 0.2, 8)
    for side in (-1, 1):
        px = 480 + side * 406
        K.grille((px - 30, 430, 60, 44), K.proud(hornet_depth, px - 30, px + 30, 0.08), mid + 0.4, 5, M["steel"])
        # the panels' joints and a row of screws under the roll
        x = side * 2.95
        B.tube([(x, hornet_depth(x) - 0.003, -1.75), (x, hornet_depth(x) - 0.003, -6.0)], 0.01, M["black"])
        for k in range(8):
            ppx = 480 + side * (200 + k * 36)
            K.screw(ppx, hornet_top(ppx) + 9.5, K.proud(hornet_depth, ppx - 2, ppx + 2), 1.5, M["steel_light"])
        # a grip in the foreground, on its own box
        yf, yb = 2.7, 3.2
        K.block((480 + side * 424 - 56, 530, 112, 60), yf, yb, M["steel_dark"], 2.0)
        z0 = V.S(0, 530, yf)[2]
        x0 = V.S(480 + side * 424, 0, yf)[0]
        grip(K, mathutils.Vector((x0, (yf + yb) / 2 + 0.02, z0)),
             mathutils.Vector((x0 - side * 0.05, (yf + yb) / 2 - 0.1, z0 + 0.56)))
        K.loom([(480 + side * 330, 556, 3.1), (480 + side * 318, 528, 3.6), (480 + side * 300, 510, 4.3),
                (480 + side * 296, 548, 4.7)], 2.4, (M["rubber"], M["brass"], M["rubber"]), 4.5, 5 + side)
    V.camera()
    B.world((60, 72, 100), 0.3)
    B.lamp((0.0, 1.2, 2.8), 260, (236, 240, 255), kind="AREA", size=2.5, rot=(R(40), 0, 0))
    star_light(1.1, pal("glow", 28), way=(-0.45, -1.0, -0.4))
    point(V, 480, 462, mid - 0.9, 12.0, pal("signal", 11), 0.25)
    point(V, 770, 460, mid - 0.9, 5.0, pal("go", 5), 0.25)
    point(V, 230, 480, mid - 0.8, 3.0, pal("signal", 10), 0.2)
    point(V, 480, 556, 3.4, 8.0, pal("glow", 20), 0.3)
    return dict(width=1920, height=1080, samples=64, clear=True)


# ---------------------------------------------------------------------------------------------
# The window pages' frame


def frame(common):
    """A screen set deep in a bulkhead: its floor is the pages' window; the embrasure's four walls recede to
    it, ribbed and riveted, and the hull's plates, pipes and clamps lie round its mouth."""
    P = places.FRAME["window"]
    V = View(P[0] + P[2] / 2, P[1] + P[3] / 2)
    K = Maker(V, materials(common))
    M = K.M
    plate = B.mat("plate", pal("steel", 5), 0.65, 0.2, bump=0.3, bscale=22, grain=0.45)
    wall_y, lip_y, floor_y = 5.0, 4.8, 5.55
    # the bulkhead and its plates' joints
    big = (-600, -600, 2160, 1740)
    hole = (P[0] - 50, P[1] - 34, P[2] + 100, P[3] + 68)
    ring(V.rect(big, wall_y), V.rect(hole, wall_y), [back(q, wall_y + 0.3) for q in V.rect(hole, wall_y)],
         V.rect(big, wall_y + 0.3), plate, name="bulkhead")
    for i in range(1, 6):
        K.block((i * 160 - 1, -20, 2, P[1] - 20), wall_y - 0.004, wall_y + 0.05, M["black"], 0)
        K.block((i * 160 - 1, P[1] + P[3] + 40, 2, 200), wall_y - 0.004, wall_y + 0.05, M["black"], 0)
    for x0, x1 in ((-20, P[0] - 40), (P[0] + P[2] + 40, 1000)):
        K.block((x0, 269, x1 - x0, 2), wall_y - 0.004, wall_y + 0.05, M["black"], 0)
    # the embrasure: a painted rim that stands off the bulkhead, with the well through it
    face = K.pod(P, lip_y, floor_y - lip_y, wall_y + 0.1, M["paint"], lip=(20, 20, 20, 20), floor=M["screen_dim"],
                 bevel=3.0, name="embrasure")
    g = K.opening(P, lip_y, floor_y)
    mouth = (P[0] - g[0], P[1] - g[1], P[2] + g[0] + g[2], P[3] + g[1] + g[3])
    n_x, n_y = 13, 8
    for i in range(n_x):
        for sy in (face[1] + 9, face[1] + face[3] - 9):
            K.screw(face[0] + 10 + i * (face[2] - 20) / (n_x - 1), sy, lip_y, 2.4, M["steel_light"])
    for i in range(1, n_y):
        for sx in (face[0] + 9, face[0] + face[2] - 9):
            K.screw(sx, face[1] + 10 + i * (face[3] - 20) / n_y, lip_y, 2.4, M["steel_light"])
    # inside it: ribs that run with the sight
    near, deep = V.rect(mouth, lip_y + 0.02), V.rect(P, floor_y - 0.02)
    for a, b, count in ((0, 1, 9), (3, 2, 9), (0, 3, 6), (1, 2, 6)):
        for k in range(1, count):
            t = k / count
            p = [near[a][i] + (near[b][i] - near[a][i]) * t for i in range(3)]
            q = [deep[a][i] + (deep[b][i] - deep[a][i]) * t for i in range(3)]
            B.tube([p, q], 0.022, M["paint_dark"])
    # round the mouth: two pipe runs with clamps, hazard bands at the sides, a vent and two dials
    for py in (30, 510):
        y = wall_y - 0.14
        a, b = V.S(-40, py, y), V.S(1000, py, y)
        B.cyl(((a[0] + b[0]) / 2, y, a[2]), V.px(6, y), b[0] - a[0], M["steel_dark"], rot=(0, R(90), 0), verts=20)
        for cx in (90, 330, 630, 870):
            K.block((cx - 8, py - 10, 16, 20), wall_y - 0.3, wall_y, M["brass"], 2.0)
            K.screw(cx, py - 6.5, wall_y - 0.3, 1.3, M["steel_light"])
            K.screw(cx, py + 6.5, wall_y - 0.3, 1.3, M["steel_light"])
    for sx in (60, 900):
        K.stripes((sx - 36, 252, 72, 11), wall_y - 0.02)
        K.stripes((sx - 36, 290, 72, 11), wall_y - 0.02)
        K.grille((sx - 30, 330, 60, 70), wall_y - 0.08, wall_y, 8)
        K.dial(sx, 190, 20.0, wall_y - 0.16, wall_y, 40 if sx < 480 else -70, M["brass"], deep=0.1)
        K.lamp(sx - 16, 150, 3.6, wall_y - 0.03, M["lamp_green"])
        K.lamp(sx + 16, 150, 3.6, wall_y - 0.03, M["lamp_off"] if sx < 480 else M["lamp_amber"])
    V.camera()
    B.world((70, 80, 104), 0.35)
    B.lamp((-2.4, 0.8, 3.0), 600, (255, 240, 220), kind="AREA", size=3.0, rot=(R(50), 0, R(-28)))
    point(V, 480, 270, floor_y - 0.25, 5.0, pal("signal", 10), 0.4)
    return dict(width=1920, height=1080, samples=64)
