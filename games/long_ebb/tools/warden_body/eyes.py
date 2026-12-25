"""The Warden's eyes: large, open and round, nearly all iris and pupil, painted under a clear glaze with soft catch-lights in
them, and gentle lids of the mask's own enamel that fall straight or a little to the temple, never to the nose. Three kinds:

amber    an amber iris about a big soft pupil, two catch-lights
dark     nearly all pupil: deep brown, warm at its lower edge, three catch-lights
tall     taller, on an ivory ground, an amber iris that fills most of it"""
import math

import bpy
import numpy as np

import blend as B
import warden as old
from blend import pal

U0, V0, DU, DV = old.EYE                       # the middle of an eye on the mask, and the hole's half sizes
OUTER = 1.20                                   # how far the socket's glaze reaches over the hole's edge
# half width, half height, squareness; the iris's half width and height in the eye; the pupil in the iris
KINDS = dict(amber=(.066, .068, 2.15, .93, .95, .64), dark=(.0545, .0555, 2.1, .97, .97, .80), tall=(.063, .077, 2.25, .80, .84, .54))
OWL = dict(owl_dark=(2.0, .98, .98, .86), owl_warm=(2.0, .97, .97, .74), owl_amber=(2.0, .96, .96, .68))
INK = (22, 13, 12)


def painted(name):
    """Paint under clear glaze, a little lit from within, so that it reads in the shade of the peak."""
    m = bpy.data.materials.new(name)
    nt = B._nodes(m)
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "paint"
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    b.inputs["Roughness"].default_value = .35
    b.inputs["Specular IOR Level"].default_value = .25
    b.inputs["Coat Weight"].default_value, b.inputs["Coat Roughness"].default_value = .25, .18
    b.inputs["Emission Strength"].default_value = .62
    half = nt.nodes.new("ShaderNodeVectorMath")
    half.operation = "SCALE"
    half.inputs["Scale"].default_value = .55
    nt.links.new(at.outputs["Color"], half.inputs[0])
    nt.links.new(half.outputs[0], b.inputs["Base Color"])
    nt.links.new(at.outputs["Color"], b.inputs["Emission Color"])
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], out.inputs[0])
    return m


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def lin(c):
    return np.array(B.lin(c)[:3])


class Eyes:
    def __init__(self, head, glaze, kind, owl=None):
        self.head, self.kind, self.made = head, kind, []
        if owl:
            self.rx = self.ry = owl.K["eye"]
            self.e, *self.iris = OWL[kind]
        else:
            self.rx, self.ry, self.e, *self.iris = KINDS[kind]
        self.kind = kind = kind.replace("owl_", "") if owl else kind
        self.lid = B.mat("eye_lid", pal("vellid", 14), .32, bump=.03, bscale=60, wear=pal("paint", 13), wscale=9, wamount=.66)
        if owl and owl.COLOUR:
            C = owl.COLOURS[owl.COLOUR]
            self.lid = B.mat("eye_lid", C["bar"], .34, .5 * C["metal"], bump=.03, bscale=60)
        self.lash = B.mat("eye_lash", (66, 40, 26), .5)
        self.paint, self.panes, self.frame = painted("eye_paint"), [], {}
        before = set(bpy.data.objects)
        for side in (-1, 1):
            c = np.array(old.face_point(side * U0, V0, .012))
            d = np.array((side * .27, -1.0, -.02))                # it looks ahead and a little out, as the mask is round
            if owl:                                               # flat on the bottom of its dish
                c = np.array((side * owl.CX, owl.plane(owl.CX, owl.CZ) + .004, owl.CZ))
                d = np.array((side * owl.AIM, -1.0, .02))
            d /= np.linalg.norm(d)
            ex = np.cross(d, (0, 0, 1.0))
            ex *= np.sign(ex[0] * side) / np.linalg.norm(ex)      # to the temple
            ey = np.cross(ex, d)
            ey *= np.sign(ey[2])
            self.frame[side] = (c, ex, ey, d)
            if owl:
                brass = bpy.data.materials["wbrass"]
                ring = np.linspace(0, 2 * math.pi, 97)[:-1]
                B.tube([tuple(self.on(side, 1.075 * math.cos(a), 1.075 * math.sin(a), .008)) for a in ring], .0085, brass, cyclic=True)
                B.tube([tuple(self.on(side, 1.0 * math.cos(a), 1.0 * math.sin(a), .010)) for a in ring], .0030, self.lash, cyclic=True)
            else:
                self._socket(side, glaze)
            self._pane(side)
        for o in set(bpy.data.objects) - before:
            o.parent = head
        self.set(.18, 0.0)

    def on(self, side, x, y, up):
        """A place of the eye: x to the temple, y up, in its half sizes; `up` out of it."""
        c, ex, ey, d = self.frame[side]
        return c + ex * self.rx * x + ey * self.ry * y + d * up

    def dome(self, x, y):
        r2 = np.minimum(1.0, (np.abs(x) ** self.e + np.abs(y) ** self.e) ** (2 / self.e))
        return .017 * np.sqrt(1 - r2 * .96)

    def edge(self, a):
        k = (abs(math.cos(a)) ** self.e + abs(math.sin(a)) ** self.e) ** (-1 / self.e)
        return math.cos(a) * k, math.sin(a) * k

    def _socket(self, side, glaze):
        """The mask's own glaze, drawn in smoothly from the face to the eye."""
        n, rows, P = 121, 26, []
        A = np.linspace(0, 2 * math.pi, n)
        for i in range(rows):
            t = i / (rows - 1)
            k = max(0.0, (t - .36) / .64)                         # flat on the mask past the hole's edge, then in
            k = k * k * (3 - 2 * k)
            for a in A:
                x, y = OUTER * math.cos(a), OUTER * math.sin(a)
                q = np.array(old.face_point(side * (U0 + DU * x * (1 - .45 * t)), V0 + DV * y * (1 - .45 * t), .0175 * math.sin(math.pi / 2 * min(1, t * 5)) - .003))
                ex, ey = self.edge(a)
                P.append(tuple(q * (1 - k) + self.on(side, ex * 1.05, ey * 1.05, .004) * k))
        F = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(rows - 1) for j in range(n - 1)]
        B.poly(P, F if side > 0 else [f[::-1] for f in F], glaze, solid=.008, name="socket", smooth=True)
        rim = [tuple(self.on(side, *(1.035 * v for v in self.edge(a)), .005)) for a in A[:-1]]
        B.tube(rim, .0032, self.lash, cyclic=True)

    def _pane(self, side):
        n = 201
        G = np.linspace(-1, 1, n)
        X, Y = np.meshgrid(G, G)
        r, big = np.hypot(X, Y), np.maximum(np.abs(X), np.abs(Y))    # (a square's points drawn in to the round)
        s = np.where(r > 0, big / np.maximum(r, 1e-9), 0)
        ang = np.arctan2(Y, X)
        k = (np.abs(np.cos(ang)) ** self.e + np.abs(np.sin(ang)) ** self.e) ** (-1 / self.e)
        X, Y = X * s * k, Y * s * k
        c, ex, ey, d = self.frame[side]
        P = c + ex * (self.rx * X.ravel())[:, None] + ey * (self.ry * Y.ravel())[:, None] + d * self.dome(X, Y).ravel()[:, None]
        F = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(n - 1) for j in range(n - 1)]
        o = B.poly(P, F if side > 0 else [f[::-1] for f in F], self.paint, name="eye", smooth=True)
        o.data.attributes.new("paint", "FLOAT_COLOR", "POINT")
        self.panes.append((side, o, X.ravel(), Y.ravel()))

    def set(self, lids, brow, gx=0.0, gy=0.0):
        """lids: .18 at rest, 1 shut, as the poses have it; brow: gladness, the lower lid rises; gx (to the picture's right)
        and gy (up): where it glances, about -1 to 1."""
        shut = max(0.0, min(1.0, (lids - .18) / .82))
        ix, iy, pupil = self.iris
        for side, o, X, Y in self.panes:
            x, y = X - side * gx * .13 + .05, Y - gy * .10            # (a hair to the nose, as eyes that look at someone)
            r = np.hypot(x / ix, y / iy)                              # 1 at the iris's edge
            down = step(.7, -.9, y / iy)
            if self.kind in ("dark", "warm"):
                c = lin((44, 24, 17)) * (1 - down)[:, None] + lin((178, 104, 44)) * down[:, None]
                c = c * (1 - .55 * step(.86, 1.0, r))[:, None]
                p = step(1.0, .52, np.hypot(x / (ix * pupil), (y - .13) / (iy * pupil)))
            else:
                c = lin((126, 66, 24)) * (1 - down)[:, None] + lin((246, 184, 84)) * down[:, None]
                ray = .5 + .5 * np.sin(np.arctan2(y, x) * 26)
                c = c * (1 - .10 * ray * step(.55, .8, r))[:, None]
                c = c + (lin((84, 42, 20)) - c) * (.85 * step(.80, .98, r))[:, None]          # a darker rim
                p = step(1.10, .86, np.hypot(x / (ix * pupil), (y - .02) / (iy * pupil)))
            c = c + (lin(INK) - c) * p[:, None]
            if self.kind == "tall":                                   # an ivory ground, shaded by the lid
                g = lin((240, 228, 204)) * (1 - .55 * step(.35, .95, Y))[:, None]
                out = step(.985, 1.025, r)
                c = c + (g - c) * out[:, None]
            c = c * (1 - .45 * step(.45, 1.0, Y))[:, None]            # the upper lid's soft shade
            # the catch-lights, on the same side in both eyes, as one lamp makes them
            X_ = X * side - gx * .05
            for lx, ly, w, h, power in ((-.30, .36, .23, .25, 1.35), (.27, -.34, .12, .11, .70)) + (((.02, -.60, .30, .10, .28),) if self.kind == "dark" else ()):
                q = power * step(1.12, .72, np.hypot((X_ - lx) / w, (Y - ly) / h))
                c = c + (np.array((1.0, .95, .86)) * max(1.0, power) - c) * np.minimum(1, q)[:, None]
            a = np.ones((len(c), 4), np.float32)
            a[:, :3] = c
            o.data.attributes["paint"].data.foreach_set("color", a.ravel())
            o.data.update()
        self._lids(shut, brow)

    def _lids(self, shut, brow):
        for o in self.made:
            bpy.data.objects.remove(o)
        before = set(bpy.data.objects)
        N = 61
        xs = np.sin(np.linspace(-1, 1, N) * math.pi / 2)
        far = (1 - np.abs(xs) ** self.e).clip(0) ** (1 / self.e)
        bow = 1 - xs * xs
        # at rest the upper edge is a round arch, lower at the temple; shut, the two meet in a soft curve that sags
        rest = .55 + .34 * bow - .08 * xs - .08 * brow
        meet = -.18 - .06 * xs
        low = -1.02 + .02 * bow + brow * (.20 + 1.05 * bow)
        up = rest - .34 * bow + (meet - rest + .34 * bow) * shut + (.34 - .60 * shut ** 2.5) * bow     # (round until it is nearly shut)
        low = low + (meet - .26 * bow - .02 - low) * shut ** 1.5
        for side in (-1, 1):
            for upper, line, lift in ((True, up, .0050), (False, low, .0036)):
                rim = far if upper else -far
                e = np.minimum(line, far) if upper else np.maximum(line, -far)
                P = []
                for t in np.linspace(0, 1, 18):
                    y = rim + (e - rim) * t
                    for x, yy, z in zip(xs, y, self.dome(xs * .97, y * .97)):
                        P.append(tuple(self.on(side, x * 1.01, yy * 1.01, float(z) + lift)))
                F = [(i * N + j, i * N + j + 1, (i + 1) * N + j + 1, (i + 1) * N + j) for i in range(17) for j in range(N - 1)]
                B.poly(P, F, self.lid, solid=.0030, name="lid", smooth=True)
                if upper or shut > .5 or brow > .05:
                    B.tube(P[-N + 2:-2], .0040 if upper else .0022, self.lash)
        self.made = list(set(bpy.data.objects) - before)
        for o in self.made:
            o.parent = self.head
