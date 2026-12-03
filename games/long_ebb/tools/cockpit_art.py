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


def dash(K, far, zb, depth, top, face, coaming, seams=True):
    """A dash: a face that curves towards the seat (`depth` across the cabin), its top edge at the row
    `top` gives for a column, a padded roll along it and the coaming that falls away from it to the foot of
    the glass. Returns the edge's points."""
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
        pts += [(x, y, z), (x, y - 0.25, -6.0), (x, y + 0.5, -6.0), (x, y + 0.12, z - 0.04)]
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
