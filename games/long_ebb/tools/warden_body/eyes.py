"""The Warden's eyes: dark glass with one soft light in it, set in the mask's hollows. No white, no iris, no fixed ring of
light: the shape of the light, a blink and a small glance carry what it feels. Three kinds:

lens     a round dome of smoked glass in a thin brass rim, no lids; the light in it closes to a line when it blinks
shutter  the same glass behind two plain brass shutters, the upper resting a third of the way down
light    a wider, flush pane of dark glass with a low oval light in it, that bends into a crescent when it is glad"""
import math

import bpy
import numpy as np

import blend as B
import warden as old
from blend import pal

U0, V0, DU, DV = .395, .125, .185, .125         # the middle of an eye on the mask, and the hole's half sizes
OUTER = 1.42                                   # how far the socket's glaze reaches over the hole's edge
KINDS = dict(lens=(.047, .047, 2.0), shutter=(.050, .047, 2.0), light=(.060, .050, 2.7))  # half width, half height, squareness


def smoked(name):
    """Black glass, lit from within where the mesh's `glow` says."""
    m = bpy.data.materials.new(name)
    nt = B._nodes(m)
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "glow"
    r = nt.nodes.new("ShaderNodeValToRGB")
    e = r.color_ramp.elements
    e[0].color, e[1].color = B.lin((0, 0, 0)), B.lin(pal("glow", 28))
    for p, c in ((.12, (34, 20, 9)), (.40, (150, 98, 40)), (.72, pal("glow", 24))):       # (amber to the edge, never red)
        e.new(p).color = B.lin(c)
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    b.inputs["Base Color"].default_value = B.lin((12, 10, 12))
    b.inputs["Roughness"].default_value = .12
    b.inputs["Coat Weight"].default_value, b.inputs["Coat Roughness"].default_value = .5, .04
    b.inputs["Emission Strength"].default_value = 1.15
    nt.links.new(at.outputs["Fac"], r.inputs[0])
    nt.links.new(r.outputs[0], b.inputs["Emission Color"])
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], out.inputs[0])
    return m


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Eyes:
    def __init__(self, head, glaze, kind):
        self.head, self.kind, self.made = head, kind, []
        self.rx, self.ry, self.e = KINDS[kind]
        self.brass = B.mat("eye_brass", pal("paint", 11), .36, 1.0, bump=.05, bscale=90, wear=pal("paint", 6), wscale=18, wamount=.62)
        self.glass, self.lamps, self.panes = smoked("eye_glass"), [], []
        before = set(bpy.data.objects)
        for side in (-1, 1):
            c = np.array(old.face_point(side * U0, V0, .018))
            d = np.array((side * .24, -1.0, -.04))                # it looks ahead and a little out, as the mask is round
            d /= np.linalg.norm(d)
            ex = np.cross(d, (0, 0, 1.0))
            ex *= np.sign(ex[0] * side) / np.linalg.norm(ex)      # to the temple
            ey = np.cross(ex, d)
            ey *= np.sign(ey[2])
            self._frame = getattr(self, "_frame", {})
            self._frame[side] = (c, ex, ey, d)
            self._socket(side, glaze)
            self._pane(side)
            o = B.lamp(tuple(c + d * .10 - ey * .02), .16, pal("glow", 20), radius=.05)   # the little that falls on the cheek
            self.lamps.append(o)
        for o in set(bpy.data.objects) - before:
            o.parent = head
        self.set(.18, 0.0)

    def on(self, side, x, y, up):
        """A place of the pane: x to the temple, y up, in its half sizes; `up` out of it."""
        c, ex, ey, d = self._frame[side]
        return c + ex * self.rx * x + ey * self.ry * y + d * up

    def dome(self, x, y):
        r2 = np.minimum(1.0, (np.abs(x) ** self.e + np.abs(y) ** self.e) ** (2 / self.e))
        return (.022 if self.kind != "light" else .011) * np.sqrt(1 - r2 * .96)

    def edge(self, a):
        k = (abs(math.cos(a)) ** self.e + abs(math.sin(a)) ** self.e) ** (-1 / self.e)
        return math.cos(a) * k, math.sin(a) * k

    def _socket(self, side, glaze):
        """The mask's own glaze, drawn in smoothly from the hollow to the glass."""
        n, rows, P = 97, 18, []
        A = np.linspace(0, 2 * math.pi, n)
        for i in range(rows):
            t = i / (rows - 1)
            k = max(0.0, (t - .60) / .40)                         # flat on the mask past the hole's edge, then in
            k = k * k * (3 - 2 * k)
            for a in A:
                x, y = OUTER * math.cos(a), OUTER * math.sin(a)
                q = np.array(old.face_point(side * (U0 + DU * x * (1 - .5 * t)), V0 + DV * y * (1 - .5 * t), .0175 * math.sin(math.pi / 2 * min(1, t * 5)) - .003))
                ex, ey = self.edge(a)
                P.append(tuple(q * (1 - k) + self.on(side, ex * 1.07, ey * 1.07, .006) * k))
        F = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(rows - 1) for j in range(n - 1)]
        B.poly(P, F if side > 0 else [f[::-1] for f in F], glaze, solid=.008, name="socket", smooth=True)
        rim = [tuple(self.on(side, *(1.05 * v for v in self.edge(a)), .007)) for a in A[:-1]]
        B.tube(rim, .0052 if self.kind != "light" else .0034, self.brass, cyclic=True)

    def _pane(self, side):
        n = 73
        G = np.linspace(-1, 1, n)
        X, Y = np.meshgrid(G, G)
        # (a square's points drawn in to the round)
        r, big = np.hypot(X, Y), np.maximum(np.abs(X), np.abs(Y))
        s = np.where(r > 0, big / np.maximum(r, 1e-9), 0)
        ang = np.arctan2(Y, X)
        k = (np.abs(np.cos(ang)) ** self.e + np.abs(np.sin(ang)) ** self.e) ** (-1 / self.e)
        X, Y = X * s * k, Y * s * k
        P = [tuple(self.on(side, x, y, float(self.dome(x, y)))) for x, y in zip(X.ravel(), Y.ravel())]
        F = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(n - 1) for j in range(n - 1)]
        o = B.poly(P, F if side > 0 else [f[::-1] for f in F], self.glass, name="glass", smooth=True)
        o.data.attributes.new("glow", "FLOAT", "POINT")
        self.panes.append((side, o, X.ravel(), Y.ravel()))

    def set(self, lids, brow, gx=0.0, gy=0.0):
        """lids: .18 at rest, 1 shut, as the poses have it; brow: the light bends to a crescent; gx (to the picture's
        right) and gy (up): where it glances, about -1 to 1."""
        wide = max(0.0, min(1.1, 1 - (lids - .18) / .82))
        for side, o, X, Y in self.panes:
            x, y = X * self.rx / self.ry - side * gx * .26, Y - gy * .2
            if self.kind == "light":
                sq = max(.16, wide)
                r = (np.abs((x - .10) / .50) ** 2.3 + np.abs((y + .04) / (.34 * sq)) ** 2.3) ** (1 / 2.3)
                g = step(1.22, .55, r)
                bite = min(1.0, brow * 3.2)
                g = g * (1 - bite * step(.98, .78, np.hypot((x - .10) / .66, (y + .56) / .56)))
            else:
                y = y + (.13 if self.kind == "shutter" else .0)
                sq = max(.07, wide) if self.kind == "lens" else 1.0
                r = np.hypot(x / .40, y / (.40 * sq))
                g = .92 * step(1.35, .25, r)
                if self.kind == "lens":
                    g = g * (1 - min(1.0, brow * 2.6) * step(1.05, .75, np.hypot(x / .60, (y + .74) / .60)))
                g = np.maximum(g, .16 * np.exp(-(np.hypot(x, y) / .75) ** 2) * wide)   # the glass is faintly warm round it
            o.data.attributes["glow"].data.foreach_set("value", g.astype(np.float32))
            o.data.update()
        for o in self.lamps:
            o.hide_render = wide < .2
        if self.kind == "shutter":
            self._shutters(wide, brow)

    def _shutters(self, wide, brow):
        for o in self.made:
            bpy.data.objects.remove(o)
        before = set(bpy.data.objects)
        for side in (-1, 1):
            for upper in (True, False):
                xs = np.sin(np.linspace(-1, 1, 41) * math.pi / 2)

                def line(x):
                    k = 1 - x * x
                    if upper:
                        return -.30 + wide * (.66 + .10 * k) - (.07 + .30 * brow) * x
                    return -.36 - wide * (.44 + .10 * k)
                P = []
                for t in np.linspace(0, 1, 16):
                    for x in xs:
                        far = math.sqrt(max(0.0, 1 - x * x)) * (1 if upper else -1)
                        e = min(line(x), far) if upper else max(line(x), far)
                        y = far + (e - far) * t
                        P.append(tuple(self.on(side, x, y, float(self.dome(x * .97, y * .97)) + (.0052 if upper else .0036))))
                F = [(i * 41 + j, i * 41 + j + 1, (i + 1) * 41 + j + 1, (i + 1) * 41 + j) for i in range(15) for j in range(40)]
                B.poly(P, F, self.brass, solid=.0030, name="shutter", smooth=True)
                B.tube(P[-39:-2], .0026, self.brass)
        self.made = list(set(bpy.data.objects) - before)
        for o in self.made:
            o.parent = self.head
