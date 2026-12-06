"""Paints what the fighter (the hornet) and the kamikaze craft (the maul) are flown from: for each a panel
picture (the instruments' wells, the console round them and the pieces the instruments are cut from) and a
frame laid over the view (the fighter's canopy, the kamikaze craft's armoured shell with its slit).

    craft_art.py <game dir>           # pictures/craft_hornet.png, craft_hornet_frame.png, craft_maul.png, craft_maul_frame.png
    craft_art.py <game dir> --check   # exits 1 if the four files are not what this would write

Everything is painted here, in code (no renders, no chance: two runs give the same bytes). A picture is
built as a relief: shapes are raised and sunk on a field of heights, each with its metal or its paint, the
field is lit from the upper left like the tug's cockpit, paint is chipped to the metal under it where a
surface turns, grime gathers in the hollows, rust runs from the bolts, lamps add their glow, and the whole
is put on the game's palette (the steady entries only) as the tug's cockpit is. What the game draws in is
then made plain: the wells black, the pieces in their ramps, a frame clear (entry 0) wherever nothing is
painted and below the view. The layout (layouts.py, from places.CRAFTS) names the four pictures and the
places; tools/pictures.md says where each is laid and what must stay clear. Needs numpy, scipy and Pillow.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import places
import quantise as Q
from tide_art import mixed, smooth

P = Q.pal()
W, H = 960, 540
BLACK = P["ramps"]["grey"][0]  # the darkest grey: opaque black (entry 0 is clear)
YY, XX = np.mgrid[0:H, 0:W]
LIGHT = np.array([-0.42, -0.70, 0.58]) / math.sqrt(0.42 ** 2 + 0.70 ** 2 + 0.58 ** 2)  # from the upper left
HALF = (LIGHT + np.array([0.0, 0.0, 1.0])) / np.linalg.norm(LIGHT + np.array([0.0, 0.0, 1.0]))


def entry(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, int(round(step))))


def rgb(name, step, gain=1.0):
    """A colour of the palette (0 to 1), to paint with."""
    return np.clip(np.array(P["colours"][entry(name, step)], dtype=np.float64) / 255.0 * gain, 0, 1)


def blend(a, b, t):
    return np.asarray(a) * (1.0 - t) + np.asarray(b) * t


# ---------------------------------------------------------------------------------------------------------------
# Shapes: each is a mask of the picture's pixels

def m_poly(points):
    img = Image.new("L", (W, H), 0)
    ImageDraw.Draw(img).polygon([(float(x), float(y)) for x, y in points], fill=255)
    return np.array(img) > 0


def m_rect(x, y, w, h, c=0):
    """A rectangle, its corners cut by `c`."""
    x1, y1 = x + w - 1, y + h - 1
    if c <= 0:
        return (XX >= x) & (XX <= x1) & (YY >= y) & (YY <= y1)
    return m_poly([(x + c, y), (x1 - c, y), (x1, y + c), (x1, y1 - c), (x1 - c, y1), (x + c, y1), (x, y1 - c),
                   (x, y + c)])


def m_discs(discs):
    """Discs: (x, y, radius) each."""
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    for x, y, r in discs:
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return np.array(img) > 0


def m_line(path, width):
    """A strip along a path of points, round at its ends and its turns."""
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    r = width / 2.0
    for a, b in zip(path, path[1:]):
        d.line([tuple(a), tuple(b)], fill=255, width=int(round(width)))
    for x, y in path:
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return np.array(img) > 0


def m_hexes(spots, r):
    """Six-sided heads at spots, `r` to a corner, each turned as a wrench left it."""
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)
    for x, y in spots:
        turn = 0.5 * float(mixed(int(x), int(y), 77))
        d.polygon([(x + r * math.cos(turn + i * math.pi / 3), y + r * math.sin(turn + i * math.pi / 3))
                   for i in range(6)], fill=255)
    return np.array(img) > 0


def inside(m, d):
    """The part of a mask further than `d` from its edge."""
    return ndimage.distance_transform_edt(m) > d


def about(m, d):
    """A mask grown by `d` all round."""
    return ndimage.distance_transform_edt(~m) <= d


def stripes(step=12):
    """Slanted warning stripes over the whole picture: true where the yellow is."""
    return ((XX + YY) // step) % 2 == 0


# ---------------------------------------------------------------------------------------------------------------
# The relief

class Paint:
    """A picture being painted: a field of heights and, for each pixel, the colour of its surface, how it
    shines, whether it is paint (and the metal under it), the shadow cast on it, its rust and its light."""

    def __init__(self, base, seed, spec=0.22, gloss=14.0):
        self.seed = seed
        self.h = np.zeros((H, W))
        self.alb = np.empty((H, W, 3))
        self.alb[:] = base
        self.bare = np.empty((H, W, 3))
        self.bare[:] = base
        self.paint = np.zeros((H, W))
        self.spec = np.full((H, W), spec)
        self.gloss = np.full((H, W), gloss)
        self.cast = np.ones((H, W))
        self.glow = np.zeros((H, W, 3))
        self.solid = np.zeros((H, W), dtype=bool)
        self.rust = np.zeros((H, W))

    def colour(self, m, col, paint=0.0, bare=None, spec=None, gloss=None, soft=0.6):
        """Gives a mask's pixels a surface: its colour, and if it is paint how thick (0 to 1) over what metal."""
        s = ndimage.gaussian_filter(m.astype(np.float64), soft) if soft else m.astype(np.float64)
        s3 = s[..., None]
        self.alb = self.alb * (1 - s3) + np.asarray(col) * s3
        self.paint = self.paint * (1 - s) + paint * s
        if bare is not None:
            self.bare = self.bare * (1 - s3) + np.asarray(bare) * s3
        elif not paint:
            self.bare = self.bare * (1 - s3) + np.asarray(col) * s3
        if spec is not None:
            self.spec = self.spec * (1 - s) + spec * s
        if gloss is not None:
            self.gloss = self.gloss * (1 - s) + gloss * s

    def raise_shape(self, m, height, bevel=2.0, col=None, flat=False, shadow=0.0, reach=7.0, **surface):
        """Raises a mask's pixels by `height` (sinks them, if it is less than nothing) with an edge `bevel`
        wide, round or (flat) cut straight; `col` and the rest give it a surface; `shadow` is how dark the
        shadow is that it casts down and to the right, `reach` how far."""
        d = ndimage.distance_transform_edt(m)
        t = np.clip(d / float(bevel), 0, 1)
        self.h += height * (t if flat else np.sqrt(1.0 - (1.0 - t) ** 2))
        self.solid |= m
        s = ndimage.gaussian_filter(m.astype(np.float64), 0.6)
        if col is not None:
            self.colour(m, col, **surface)
            self.cast = self.cast * (1 - s) + s
            self.rust *= 1 - s
        if shadow:
            far = ndimage.shift(ndimage.gaussian_filter(m.astype(np.float64), reach * 0.4),
                                (reach * 0.7, reach * 0.45), order=1, mode="constant")
            self.cast *= 1.0 - shadow * np.clip(far - s, 0, 1)

    def rivets(self, spots, r=2.5, col=None, height=None, **surface):
        """Domed heads at spots (x, y), with the small shadow each casts."""
        m = m_discs([(x, y, r) for x, y in spots])
        self.raise_shape(m, height if height is not None else r * 0.9, r, col=col, shadow=0.45, reach=3.0, **surface)

    def bolts(self, spots, r=7.0, col=None, rust=0.8):
        """Heavy six-sided bolts on washers, a run of rust below each."""
        col = rgb("grey", 7) if col is None else col
        self.raise_shape(m_discs([(x, y, r + 3) for x, y in spots]), 1.6, 1.5, col=blend(col, (0, 0, 0), 0.35), flat=True,
                  shadow=0.5, reach=5.0, spec=0.3)
        self.raise_shape(m_hexes(spots, r), 4.0, 2.2, col=col, flat=True, spec=0.55, gloss=22.0)
        for x, y in spots:
            if rust:
                self.run(x, y + r + 2, 26 + 30 * float(mixed(int(x), int(y), 5)),
                         3.5 + 3 * float(mixed(int(x), int(y), 6)), rust)

    def run(self, x, y, length, width, strength):
        """A run of rust down from a spot: strongest at its top, thinning and narrowing as it falls."""
        dy = (YY - y) / float(length)
        wob = (smooth(XX, YY, 3, 14, self.seed + 31) - 0.5) * 2.5
        dx = (XX - x - wob) / (width * (1.05 - 0.6 * np.clip(dy, 0, 1)))
        part = np.where((dy >= 0) & (dy <= 1), np.exp(-dx * dx) * (1 - np.clip(dy, 0, 1)) ** 1.4, 0.0)
        self.rust = np.maximum(self.rust, strength * part)

    def emit(self, m, col, core=0.9, halo=0.25, reach=4.0):
        """Light from a mask's pixels: a core in the mask and a halo round it."""
        f = m.astype(np.float64)
        self.glow += np.asarray(col) * (core * ndimage.gaussian_filter(f, 0.5) +
                                        halo * np.clip(ndimage.gaussian_filter(f, reach) * 3.0, 0, 1))[..., None]

    def lamp(self, x, y, r, col, lit=1.0, ring=None, spill=1.0):
        """A round lamp in a ring: a dome of dark glass, and its light if it is lit (`lit` 0 to 1)."""
        ring = rgb("grey", 6) if ring is None else ring
        self.raise_shape(m_discs([(x, y, r + 2)]), 1.6, 1.4, col=ring, shadow=0.4, reach=3.0, spec=0.5, gloss=20.0)
        self.raise_shape(m_discs([(x, y, r)]), r * 0.7, r, col=blend(col, (0, 0, 0), 0.72), spec=0.9, gloss=48.0)
        if lit:
            d2 = (XX - x) ** 2 + (YY - y) ** 2
            self.glow += np.asarray(col) * (lit * 0.95 * np.exp(-d2 / (2 * (0.72 * r) ** 2)) +
                                            lit * 0.30 * spill * np.exp(-d2 / (2 * (3.4 * r) ** 2)))[..., None]

    def weld(self, path, seed, r=2.3, col=None):
        """A bead of weld along a path: a row of lapped puddles, a little uneven."""
        spots = []
        for a, b in zip(path, path[1:]):
            n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 3.0))
            for k in range(n):
                t = k / float(n)
                x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                j = len(spots)
                spots.append((x + 1.2 * (float(mixed(j, seed, 1)) - 0.5), y + 1.2 * (float(mixed(j, seed, 2)) - 0.5),
                              r * (0.8 + 0.45 * float(mixed(j, seed, 3)))))
        self.raise_shape(m_discs(spots), 2.2, 2.0, col=rgb("grey", 6) if col is None else col, spec=0.45, gloss=10.0,
                  shadow=0.35, reach=3.0)

    def scratches(self, count, seed, where=None, long=60.0):
        """Fine scratches: bright lines with a dark line beside each."""
        rs = np.random.RandomState(seed)
        img = Image.new("L", (W, H), 0)
        d = ImageDraw.Draw(img)
        for _ in range(count):
            x, y = rs.rand() * W, rs.rand() * H
            turn = (rs.rand() - 0.5) * 1.3 + (0.0 if rs.rand() < 0.6 else math.pi / 2)
            n = 6 + rs.rand() ** 2 * long
            d.line([(x, y), (x + n * math.cos(turn), y + n * math.sin(turn))], fill=int(90 + 165 * rs.rand()))
        s = np.array(img) / 255.0
        if where is not None:
            s = s * where
        self.alb = np.clip(self.alb + (0.10 * s)[..., None], 0, 1) * (1 - 0.3 * np.roll(s, 1, axis=0))[..., None]

    def weather(self, chips=1.0, grime=1.0, rust=None):
        """Wears the surfaces: paint chips to its metal where the surface turns and in patches, metal is
        mottled and brushed, grime darkens the hollows, and rust (a colour, and how much of it lies in
        patches) runs where it was set to."""
        seed = self.seed
        h = self.h
        turn = np.clip(h - ndimage.gaussian_filter(h, 2.2), 0, 1.2)
        wear = (0.45 * turn + 1.25 * (smooth(XX, YY, 31, 23, seed + 1) - 0.5) +
                0.95 * (smooth(XX, YY, 6, 5, seed + 2) - 0.5) + 0.5 * (mixed(XX, YY, seed + 3) - 0.5))
        gone = np.clip((wear * chips - 0.62) * 5.0, 0, 1) * self.paint
        rim = np.clip(np.clip((wear * chips - 0.50) * 5.0, 0, 1) * self.paint - gone, 0, 1)
        g3 = gone[..., None]
        self.alb = self.alb * (1 - g3) + self.bare * g3
        self.alb *= (1 - 0.35 * rim)[..., None]  # the paint's dark edge round a chip
        self.spec = self.spec + 0.25 * gone
        # the surface's own unevenness: mottled, grained, and brushed where it is bare
        mott = (0.16 * (smooth(XX, YY, 70, 50, seed + 4) - 0.5) + 0.10 * (smooth(XX, YY, 13, 9, seed + 5) - 0.5) +
                0.05 * (mixed(XX, YY, seed + 6) - 0.5) +
                0.07 * (smooth(XX, YY, 90, 1.6, seed + 7) - 0.5) * (1 - self.paint))
        self.alb *= (1 + mott)[..., None]
        # grime in the hollows, and in slow patches
        hollow = np.clip((ndimage.gaussian_filter(h, 4.0) - h) / 3.0, 0, 1)
        dirt = grime * (0.55 * hollow + 0.25 * np.clip(smooth(XX, YY, 45, 60, seed + 8) - 0.55, 0, 1))
        self.alb *= (1 - np.clip(dirt, 0, 0.7))[..., None]
        if rust is not None:
            patch = np.clip((smooth(XX, YY, 38, 30, seed + 9) * 0.6 + smooth(XX, YY, 7, 7, seed + 10) * 0.4 - 0.62) * 3.5,
                            0, 1) ** 1.5
            r = np.maximum(0.8 * self.rust, 0.6 * patch * (1 - self.paint) * rust[1])
            r3 = np.clip(r * (0.45 + 1.1 * smooth(XX, YY, 3, 4, seed + 11)), 0, 0.8)[..., None]
            self.alb = self.alb * (1 - r3) + np.asarray(rust[0]) * r3
            self.spec = self.spec * (1 - 0.8 * r3[..., 0])
        self.alb = np.clip(self.alb, 0, 1)

    def render(self, tint=None, ambient=0.36):
        """The picture's colours (0 to 1): the relief lit from the upper left, with what the lamps give."""
        h = ndimage.gaussian_filter(self.h, 0.55)
        gy, gx = np.gradient(h)
        inv = 1.0 / np.sqrt(1.0 + gx * gx + gy * gy)
        nx, ny, nz = -gx * inv, -gy * inv, inv
        diff = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, None) / LIGHT[2]
        level = HALF[2] ** self.gloss
        shine = np.clip(nx * HALF[0] + ny * HALF[1] + nz * HALF[2], 0, 1) ** self.gloss
        shine = np.clip(shine - level, 0, None) / (1.0 - level)
        dark = (1 - 0.45 * np.clip((ndimage.gaussian_filter(h, 5.0) - h) / 4.0, 0, 1)) * self.cast
        lit = (ambient + (1 - ambient) * diff * dark) * (0.6 + 0.4 * dark)
        if tint is not None:
            lit = lit * tint
        out = self.alb * lit[..., None] + (shine * self.spec * dark)[..., None] * np.array([0.82, 0.90, 1.0])
        return np.clip(out + self.glow, 0, 1)


def on_palette(colours, ramps, lamps=()):
    """The colours put on the game's palette as the tug's cockpit is, with a fine dither, in the entries of the
    named ramps (steady ones); round each lamp (x, y, radius, ramp) its own ramp may be used as well."""
    c = np.clip(colours, 0, 1)
    a = Q.quantise(c, Q.entries(P, ramps), dither=0.03, p=P)
    for x, y, r, name in lamps:
        near = (XX - x) ** 2 + (YY - y) ** 2 <= r * r
        a[near] = Q.quantise(c, Q.entries(P, tuple(ramps) + (name,)), dither=0.03, p=P)[near]
    return a


def hazard_paint(p, m, step=12, bare=None):
    """Warning stripes painted on a mask's pixels: yellow and black, paint that chips."""
    bare = rgb("grey", 6) if bare is None else bare
    s = stripes(step)
    p.colour(m & s, rgb("mark", 0, 1.12), paint=1.0, bare=bare, spec=0.12, soft=0.5)
    p.colour(m & ~s, rgb("grey", 1), paint=0.9, bare=bare, spec=0.12, soft=0.5)


def fill(a, rect, value):
    x, y, w, h = rect
    a[y:y + h, x:x + w] = value


def bar_piece(w, h, name, lo, hi, cap, segments=True):
    """An instrument's piece: a column of a ramp, brightest at its top, shaded as a lit tube, in segments."""
    out = np.zeros((h, w), dtype=np.uint8)
    at = (np.arange(w) + 0.5) / w
    shade = np.where((at > 0.3) & (at < 0.42), 1, np.where((at < 0.16) | (at > 0.8), -1, 0))
    for y in range(h):
        level = int(round(hi - (hi - lo) * y / max(1, h - 1)))
        out[y, :] = [entry(name, max(lo, min(hi, level + int(d)))) for d in shade]
    out[:, 0] = entry(name, lo)
    out[:, -1] = entry(name, lo)
    if segments:
        out[np.arange(h) % 8 == 7, :] = BLACK
    out[:3, :] = cap
    return out


def put_pieces(a, spec):
    """Lays the three instruments' pieces where the layout cuts them from (places.CRAFTS): charge (the
    fighter's blasters), speed and hull."""
    w, h = spec["piece"]
    for (x, y), name, lo, hi in zip(spec["cuts"], ("signal", "go", "stop"), (2, 2, 2), (12, 6, 6)):
        if spec.get("skip") == name:
            continue
        a[y:y + h, x:x + w] = bar_piece(w, h, name, lo, hi, entry(name, 7 if name != "signal" else 15))


# ---------------------------------------------------------------------------------------------------------------
# The fighter: blue paint over bright metal, a yellow line round its plates, cyan light

HORNET_BLUE = blend(rgb("warden", 6), rgb("steel", 6), 0.25)
HORNET_METAL = rgb("steel", 9)
HORNET_RAMPS = ("grey", "steel", "warden", "ice", "signal", "paint", "glow", "orrow", "stop", "mark")
HORNET_LINE = blend(rgb("mark", 0), rgb("paint", 11), 0.45)


def hornet_frame():
    """The canopy: a thin arched bow, slim side rails and two slim tube struts close beside the rails, in worn
    blue paint with a bright strip and a seal round the glass, a short spine with a mirror and a small lamp, the
    release handles on the rails, and along the bottom of the view a low padded glare shield with the sight's box;
    the rest, nearly all the view, is clear."""
    spec = places.CRAFTS["hornet"]
    view_h = spec["view_h"]
    bow, sill_y, rail = spec["bow"], spec["sill"], spec["rail"]
    p = Paint(HORNET_METAL, 2101)
    view = YY < view_h
    u = (XX - 479.5) / 480.0
    ytop = bow[0] + bow[1] * u * u
    ysill = sill_y[0] - sill_y[1] * u * u
    xside = rail[0] + rail[1] * YY / float(view_h)
    opening = (YY > ytop) & (YY < ysill) & (XX > xside) & (XX < W - 1 - xside)
    opening = about(inside(opening, spec["round"]), spec["round"])  # (its corners rounded)
    shell = ~opening & view
    sill = shell & (YY >= sill_y[0] - sill_y[1] - 4)
    p.raise_shape(shell & ~sill, 6.0, 5.0, col=HORNET_BLUE, paint=1.0, bare=HORNET_METAL, spec=0.25)
    p.raise_shape(sill, 7.0, 6.0, col=rgb("grey", 3), spec=0.14, gloss=6.0)
    # round the glass: a bright strip that holds it
    edge = ndimage.distance_transform_edt(p.solid)
    p.colour(p.solid & ~sill & (edge > 1.2) & (edge <= 3.2), rgb("steel", 11), spec=0.7, gloss=26.0)
    # the struts, slim painted tubes from the shield up to the bow, close beside the rails
    (sx0, sy0), (sx1, sy1), sw = spec["strut"]
    for side in (1, -1):
        def mx(x):
            return x if side == 1 else W - 1 - x
        strut = m_line([(mx(sx0), sy0), (mx(sx1), sy1)], sw) & view & ~sill
        p.raise_shape(strut & ~p.solid, 5.0, sw / 2.0, col=HORNET_BLUE, paint=1.0, bare=HORNET_METAL, spec=0.3,
               shadow=0.45, reach=5.0)
    # and the seal round the glass
    edge = ndimage.distance_transform_edt(p.solid)
    p.colour(p.solid & (edge <= 1.2), rgb("grey", 1), spec=0.05, soft=0.3)
    # the shield's stitching
    p.colour(sill & (YY == sill_y[0] + 3) & (XX % 9 < 5) & (edge > 2.5), rgb("grey", 8), soft=0.3)
    # the spine, its lamp, and the mirror under it
    p.raise_shape(m_rect(473, 0, 14, 28), 3.0, 3.0, col=rgb("steel", 6), spec=0.4, shadow=0.4, reach=5.0)
    housing = m_rect(446, 24, 68, 18, c=6)
    p.raise_shape(housing, 5.0, 4.0, col=rgb("grey", 4), spec=0.5, gloss=20.0, shadow=0.5, reach=6.0)
    glass = inside(housing, 3.0)
    p.raise_shape(glass, -2.0, 2.0, col=rgb("grey", 0), spec=0.0)
    seen = np.clip(0.55 - (YY - 27) / 24.0 + 0.25 * np.exp(-((XX + YY - 518) / 5.0) ** 2), 0, 1)
    p.glow += (blend(rgb("steel", 3), rgb("ice", 9), seen[..., None])) * glass[..., None]
    p.lamp(480, 6, 3, rgb("glow", 20), lit=1.0)
    # the sight's box on the shield: a lit lens on top, a knob each side, a lamp each side
    bt = sill_y[0] - 18
    box = m_poly([(448, view_h), (456, bt), (504, bt), (512, view_h)])
    p.raise_shape(box, 5.0, 3.0, col=rgb("grey", 4), flat=True, spec=0.4, shadow=0.5, reach=6.0)
    lens = m_rect(466, bt - 5, 28, 8, c=2)
    p.raise_shape(lens, 3.0, 2.5, col=rgb("signal", 3), spec=0.9, gloss=40.0)
    p.emit(inside(lens, 1.2), rgb("signal", 10), core=0.75, halo=0.3, reach=5.0)
    p.rivets([(456, 322), (504, 322)], r=3.0, col=rgb("steel", 9), spec=0.7)
    p.lamp(432, 325, 2.5, rgb("go", 4), lit=1.0)
    p.lamp(528, 325, 2.5, rgb("stop", 4), lit=0.0)
    # the release handles on the rails
    for x in (1, W - 10):
        handle = m_rect(x, 148, 9, 46, c=2)
        p.raise_shape(handle, 4.0, 2.5, col=rgb("grey", 1), shadow=0.5, reach=4.0)
        hazard_paint(p, handle, 8, HORNET_METAL)
    # rivets: along the bow where it is deep enough, down the rails and up the struts
    spots = [(x, (bow[0] + bow[1] * ((x - 479.5) / 480.0) ** 2) / 2.0 - 1.5) for x in range(40, W - 20, 40)
             if bow[0] + bow[1] * ((x - 479.5) / 480.0) ** 2 >= 13 and abs(x - 480) > 30]
    spots += [(x, y) for x in (4, W - 5) for y in list(range(66, 140, 34)) + list(range(206, 300, 34))]
    for k in range(1, 9):
        t = k / 9.0
        x, y = sx0 + (sx1 - sx0) * t, sy0 + (sy1 - sy0) * t
        if 30 < y < 300:
            spots += [(x, y), (W - 1 - x, y)]
    p.rivets(spots, r=1.8, col=rgb("steel", 10), spec=0.7)
    p.weather(chips=1.25, grime=0.9)
    p.scratches(90, 2102, where=p.solid & ~sill)
    a = on_palette(p.render(tint=1.06 - 0.16 * YY / float(view_h)), HORNET_RAMPS, [(432, 325, 7, "go")])
    a[~(p.solid & view)] = 0
    return a


def hornet_panel():
    """The fighter's panel from its seat: a padded coaming, in the middle a hood over the radar (bigger than
    the tug's) with the name's strip above it and a lit line round its field, at the left a blue plate with
    the three instruments' well, its scale and a lamp under each column, at the right a blue plate of vents,
    the guarded switch, toggles, lamps, knobs and keys; the pieces the instruments are cut from lie inside
    the radar's field (the game clears it each frame)."""
    spec = places.CRAFTS["hornet"]
    top = spec["view_h"]
    rx, ry, rw, rh = spec["radar"]
    nx, ny, nw, nh = spec["name"]
    gx, gy, gw, gh = spec["gauges"]
    pw = spec["piece"][0]
    p = Paint(blend(rgb("grey", 4), rgb("steel", 4), 0.5), 4101)
    below = YY >= top
    # the coaming: a padded roll either side of the hood, stitched
    for x0, x1 in ((0, rx - 20), (rx + rw + 20, W)):
        p.raise_shape(m_rect(x0, top, x1 - x0, 11), 5.0, 5.5, col=rgb("grey", 2), spec=0.08, gloss=6.0, shadow=0.6, reach=9.0)
    p.colour((YY == top + 7) & (XX % 10 < 5) & ((XX < rx - 24) | (XX > rx + rw + 24)), rgb("grey", 9), soft=0.3)
    # looms in the gaps between the hood and the plates
    for x in (rx - 32, rx + rw + 31):
        p.raise_shape(m_line([(x, top + 12), (x, H + 4)], 6), 3.0, 3.0, col=rgb("grey", 2), spec=0.1, shadow=0.5, reach=4.0)
        p.raise_shape(m_line([(x + 6, top + 12), (x + 6, H + 4)], 3), 2.0, 1.5, col=rgb("signal", 5), spec=0.2)
        for y in (top + 44, top + 112, top + 180):
            p.raise_shape(m_rect(x - 6, y, 18, 5), 3.5, 1.5, col=rgb("steel", 8), spec=0.6, shadow=0.4, reach=3.0)
    # the two painted plates, a yellow line round each
    plates = []
    for x in (gx - 28, W - (gx - 28) - (gw + 48)):
        m = m_rect(x, top + 14, gw + 48, H - top - 14 + 12, c=12) & below
        p.raise_shape(m, 3.0, 2.5, col=HORNET_BLUE, paint=1.0, bare=HORNET_METAL, spec=0.2, shadow=0.55, reach=8.0)
        whole = m_rect(x, top + 14, gw + 48, H - top - 14 + 12, c=12)
        p.colour(inside(whole, 4.5) & ~inside(whole, 6.5) & (YY < H - 2), HORNET_LINE, paint=1.0, bare=HORNET_METAL,
                 soft=0.4)
        p.rivets([(x + 12, top + 26), (x + gw + 36, top + 26)], r=2.5, col=HORNET_METAL, spec=0.7)
        plates.append(x)
    # the instruments: a bright ring round their well, a scale at its left, a lamp and a tag under each column
    ring = m_rect(gx - 7, gy - 7, gw + 14, gh + 14, c=4)
    well = m_rect(gx - 2, gy - 2, gw + 4, gh + 4)
    p.raise_shape(ring & ~well, 2.6, 2.0, col=HORNET_METAL, spec=0.65, gloss=24.0, shadow=0.45, reach=4.0)
    p.raise_shape(well, -5.0, 3.0, col=rgb("grey", 0), flat=True, spec=0.0)
    for k in range(11):
        n = 8 if k % 5 == 0 else 4
        p.colour(m_rect(gx - 11 - n, spec["base"] - 14 * k - 1, n, 2), rgb("ice", 13), paint=1.0, bare=HORNET_METAL,
                 soft=0.3)
    for x, name in zip(spec["columns"], ("signal", "go", "stop")):
        cx = x + pw // 2
        p.lamp(cx - 8, gy + gh + 14, 3.5, rgb(name, 9 if name == "signal" else 4), lit=1.0, ring=HORNET_METAL)
        tag = m_rect(cx + 1, gy + gh + 10, 20, 8)
        p.raise_shape(tag, -1.5, 1.5, col=rgb("grey", 1), flat=True, spec=0.05)
        p.colour(m_rect(cx + 4, gy + gh + 13, 9, 2) | m_rect(cx + 15, gy + gh + 13, 3, 2), rgb("ice", 11), soft=0.3)
    # the hood over the radar, with the name's strip above it
    hood = m_poly([(rx - 20, H + 8), (rx - 20, top + 10), (rx - 10, top), (rx + rw + 9, top), (rx + rw + 19, top + 10),
                   (rx + rw + 19, H + 8)]) & below
    p.raise_shape(hood, 5.0, 3.0, col=blend(rgb("grey", 5), rgb("steel", 6), 0.5), flat=True, spec=0.35, shadow=0.6,
           reach=10.0)
    p.raise_shape(m_rect(rx - 4, ny - 2, rw + 8, ry + rh + 4 - (ny - 2)), -5.0, 3.0, col=rgb("grey", 0), flat=True, spec=0.0)
    p.colour(m_rect(rx - 4, ny + nh, rw + 8, 2), rgb("steel", 7), soft=0.3)
    line = m_rect(rx - 2, ry - 2, rw + 4, rh + 4) & ~m_rect(rx - 1, ry - 1, rw + 2, rh + 2)
    p.emit(line, rgb("signal", 9), core=0.0, halo=0.3, reach=2.5)
    p.rivets([(x, y) for x in (rx - 12, rx + rw + 11) for y in (top + 18, top + 110, H - 9)], r=3.0,
             col=rgb("steel", 10), spec=0.7)
    # the right plate. Vents:
    x0 = plates[1]
    p.raise_shape(m_rect(x0 + 16, top + 30, 146, 62, c=3), -4.0, 3.0, col=rgb("grey", 0), flat=True, spec=0.0)
    for k in range(6):
        p.raise_shape(m_rect(x0 + 19, top + 34 + 9 * k, 140, 5), 3.0, 2.5, col=blend(rgb("grey", 5), rgb("steel", 6), 0.5),
               spec=0.45)
    # the guarded switch: a red cover on a striped plate, hinged at its top
    base = m_rect(x0 + 182, top + 30, 104, 62, c=4)
    p.raise_shape(base, 1.5, 1.5, col=rgb("grey", 1), flat=True, shadow=0.4, reach=4.0)
    hazard_paint(p, base, 12, HORNET_METAL)
    cover = m_rect(x0 + 208, top + 38, 52, 46, c=8)
    p.raise_shape(cover, 7.0, 6.0, col=blend(rgb("orrow", 7), rgb("stop", 4), 0.5), paint=1.0, bare=HORNET_METAL, spec=0.6,
           gloss=30.0, shadow=0.65, reach=7.0)
    p.raise_shape(m_line([(x0 + 210, top + 38), (x0 + 257, top + 38)], 5), 3.0, 2.5, col=HORNET_METAL, spec=0.7)
    p.raise_shape(m_rect(x0 + 226, top + 80, 16, 6), 2.0, 2.0, col=HORNET_METAL, spec=0.7)
    # six toggles between two rails, a lamp under each
    ty = top + 118
    for y in (ty - 17, ty + 16):
        p.raise_shape(m_line([(x0 + 18, y), (x0 + 172, y)], 3), 3.0, 1.5, col=rgb("grey", 6), spec=0.5, shadow=0.4, reach=3.0)
    lamps = (("go", 4, 1.0), ("glow", 20, 0.9), ("stop", 4, 0.0), ("go", 4, 0.0), ("signal", 9, 1.0), ("stop", 4, 0.0))
    for k in range(6):
        x = x0 + 28 + 27 * k
        up = k in (0, 2, 3, 5)
        p.raise_shape(m_discs([(x, ty, 6)]), 2.0, 1.5, col=rgb("steel", 6), flat=True, spec=0.5, shadow=0.4, reach=3.0)
        tip = (x + 1, ty - 11) if up else (x + 1, ty + 9)
        p.raise_shape(m_line([(x, ty), tip], 4), 5.0, 2.5, col=rgb("steel", 12), spec=0.85, gloss=30.0, shadow=0.6, reach=5.0)
        p.raise_shape(m_discs([(tip[0], tip[1], 3.2)]), 2.0, 3.0, col=rgb("steel", 13), spec=0.9, gloss=30.0)
        name, step, lit = lamps[k]
        p.lamp(x, ty + 30, 3.5, rgb(name, step), lit=lit, ring=HORNET_METAL)
    # two knobs with their marks
    for k, cx in enumerate((x0 + 214, x0 + 262)):
        cy = top + 134
        for j in range(9):
            t = math.radians(210 - 30 * j)
            p.colour(m_discs([(cx + 21 * math.cos(t), cy - 21 * math.sin(t), 1.2)]), rgb("ice", 12), paint=1.0,
                     bare=HORNET_METAL, soft=0.3)
        p.raise_shape(m_discs([(cx, cy, 16)]), 2.0, 1.5, col=rgb("grey", 3), flat=True, spec=0.3, shadow=0.5, reach=5.0)
        p.raise_shape(m_discs([(cx, cy, 12)]), 7.0, 5.0, col=rgb("grey", 4), spec=0.55, gloss=18.0, shadow=0.5, reach=6.0)
        t = math.radians((150, 60)[k])
        p.colour(m_line([(cx + 3 * math.cos(t), cy - 3 * math.sin(t)), (cx + 11 * math.cos(t), cy - 11 * math.sin(t))], 2),
                 rgb("ice", 13), soft=0.3)
    # five keys (one lit) and a maker's plate
    for k in range(5):
        key = m_rect(x0 + 20 + 31 * k, top + 168, 26, 20, c=2)
        p.raise_shape(key, 2.5, 2.0, col=rgb("grey", 6), spec=0.35, shadow=0.5, reach=4.0)
        if k == 1:
            p.emit(inside(key, 3), rgb("glow", 18), core=0.45, halo=0.2, reach=4.0)
    tag = m_rect(x0 + 196, top + 168, 90, 22, c=2)
    p.raise_shape(tag, 1.2, 1.2, col=rgb("steel", 8), flat=True, spec=0.6, shadow=0.4, reach=3.0)
    for j in range(3):
        p.colour(m_rect(x0 + 204, top + 173 + 5 * j, (60, 44, 68)[j], 2), rgb("steel", 3), soft=0.3)
    p.rivets([(x0 + 200, top + 172), (x0 + 281, top + 172), (x0 + 200, top + 185), (x0 + 281, top + 185)], r=1.6,
             col=rgb("steel", 11))
    p.weather(chips=1.0, grime=1.0)
    p.scratches(150, 4102, where=below)
    down = np.clip((YY - top) / float(H - top), 0, 1)
    green = [(spec["columns"][1] + pw // 2 - 8, gy + gh + 14, 9, "go"), (x0 + 28, ty + 30, 9, "go"),
             (x0 + 109, ty + 30, 6, "go")]
    a = on_palette(p.render(tint=(1.06 - 0.26 * down ** 1.3) * (1 - 0.16 * ((XX - 480) / 480.0) ** 2)), HORNET_RAMPS,
                   green)
    # what the game draws in: the line round the radar's field, the wells, and the pieces they are cut from
    a[line] = entry("signal", 9)
    for rect in (spec["radar"], spec["name"], spec["gauges"]):
        fill(a, rect, BLACK)
    put_pieces(a, spec)
    a[:top, :] = 0
    return a


# ---------------------------------------------------------------------------------------------------------------
# The kamikaze craft: bare iron, welded and bolted, rusting, with red lamps and warning stripes

MAUL_IRON = blend(rgb("grey", 5), rgb("steel", 5), 0.3)
MAUL_RUST = (blend(rgb("orrow", 4), rgb("paint", 4), 0.5), 1.0)
MAUL_RAMPS = ("grey", "steel", "paint", "glow", "orrow", "stop", "ice", "mark")


def iron(gain):
    return np.clip(MAUL_IRON * gain, 0, 1)


def maul_frame():
    """The armoured shell: iron all over the view but a wide slit with slanted ends. A welded plate between
    two ribs, on it a heavy block round the slit, cut back to the slit so that the light from outside lies on
    its lower face, eight big bolts, warning stripes above and below, a caged red lamp at each upper corner and
    a grab bar under it; rivets, scratches and rust."""
    spec = places.CRAFTS["maul"]
    view_h = spec["view_h"]
    view = YY < view_h
    p = Paint(iron(0.9), 7717, spec=0.25, gloss=10.0)
    p.solid |= view
    slit_at = spec["slit"]
    slit = m_poly(slit_at)
    cx = sum(q[0] for q in slit_at) / len(slit_at)
    cy = sum(q[1] for q in slit_at) / len(slit_at)
    half_w = max(abs(q[0] - cx) for q in slit_at)
    half_h = max(abs(q[1] - cy) for q in slit_at)

    def grown(d):
        # (the slit made larger by `d` all round: each side's distance from the middle is stretched by it)
        return m_poly([(cx + (x - cx) * (1 + d / half_w), cy + (y - cy) * (1 + d / half_h)) for x, y in slit_at])
    sx, sy = spec["seams_x"], spec["seams_y"]
    # the ribs, bolted
    for x in (sx[0] - 26, sx[1] + 4):
        p.raise_shape(m_rect(x, 0, 22, view_h), 6.0, 4.0, col=iron(1.05), flat=True, shadow=0.6, reach=9.0)
        p.rivets([(x + 11, y) for y in range(22, view_h, 44)], r=3.5, col=iron(1.45), spec=0.5)
    # the plate between the seams, welded on all round
    x0, y0, x1, y1 = sx[0] + 6, sy[0] + 6, sx[1] - 7, sy[1] - 7
    c = 16
    p.raise_shape(m_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, c=c), 3.5, 2.5, col=iron(1.0), flat=True, shadow=0.5, reach=7.0)
    p.weld([(x0 + c, y0 - 1), (x1 - c, y0 - 1), (x1 + 1, y0 + c), (x1 + 1, y1 - c), (x1 - c, y1 + 1), (x0 + c, y1 + 1),
            (x0 - 1, y1 - c), (x0 - 1, y0 + c), (x0 + c, y0 - 1)], 7718)
    # rivets along the shell above and below the plate
    p.rivets([(x, y) for y in (sy[0] - 18, sy[1] + 20) for x in range(90, W - 60, 60)
              if not (y > 200 and 400 < x < 560)], r=3.0, col=iron(1.4), spec=0.5)
    for k, x in enumerate(range(150, W - 60, 120)):
        p.run(x, sy[0] - 14, 34 + 40 * float(mixed(k, 7719)), 3.0, 0.7)
    # warning stripes above and below the block
    hx0, hx1 = spec["hazard_x"]
    for ya, yb in spec["hazard_y"]:
        hazard_paint(p, m_rect(hx0, ya, hx1 - hx0, yb - ya), 12, iron(1.3))
    # the block round the slit, cut back to it
    p.raise_shape(grown(36), 8.0, 6.0, col=iron(1.14), flat=True, spec=0.3, shadow=0.65, reach=10.0)
    reveal = grown(12)
    p.raise_shape(reveal, -11.0, 15.0, col=iron(0.8), flat=True, spec=0.2)
    p.colour(about(slit, 2.5), rgb("steel", 11), spec=0.7, gloss=24.0)
    low = np.clip((YY - cy) / half_h * 0.5 + 0.5, 0, 1)
    p.glow += rgb("ice", 8) * (0.24 * ndimage.gaussian_filter((reveal & ~slit).astype(np.float64), 0.8) *
                               (0.3 + 0.7 * low))[..., None]
    p.bolts(spec["bolts"], r=7.0, col=iron(1.5))
    # a caged red lamp at each upper corner of the plate
    for x, lit in ((x0 + 52, 1.0), (x1 - 52, 0.7)):
        y = y0 + 15
        p.lamp(x, y, 6.5, rgb("stop", 4), lit=lit, ring=iron(1.3), spill=2.2)
    # the grab bar under the slit
    p.raise_shape(m_line([(420, view_h + 6), (420, 307), (540, 307), (540, view_h + 6)], 7) & view, 6.0, 3.5,
           col=rgb("grey", 7), spec=0.6, gloss=20.0, shadow=0.6, reach=6.0)
    p.weather(chips=1.3, grime=1.3, rust=MAUL_RUST)
    p.scratches(240, 7720, where=view)
    away = ndimage.distance_transform_edt(~slit)
    a = on_palette(p.render(tint=0.72 + 0.42 * np.exp(-away / 75.0)), MAUL_RAMPS)
    a[slit] = 0
    a[view_h:, :] = 0
    return a


def maul_panel():
    """The armoured console under the slit: a welded block with the radar in the middle, in a bolted ring with a
    pale line round its glass and a strip of warning stripes under it, and either side of it a deep well for one
    of the two readings (the hull's integrity at the left, the speed at the right) in a ring with yellow ticks
    on its outer side and a lamp between two yellow marks under it; six bolts; at the left a striped plate with
    a grab bar, at the right a striped plate with the arming lever in its slot and its pin; nothing else. The
    pieces the readings are cut from lie inside the radar's field (the game clears it each frame)."""
    spec = places.CRAFTS["maul"]
    top = spec["view_h"]
    rx, ry, rw, rh = spec["radar"]
    pw = spec["piece"][0]
    p = Paint(iron(0.85), 7723, spec=0.25, gloss=10.0)
    below = YY >= top
    # a heavy lip under the shell
    p.raise_shape(m_rect(0, top, W, 9), 6.0, 4.0, col=iron(1.3), flat=True, spec=0.4, shadow=0.6, reach=10.0)
    # the block, welded on, from the hull's well to the speed's
    (hx, hy, hw, hh), (sx, sy, sw, sh) = spec["wells"]
    bx0, bx1, by0 = hx - 54, sx + sw + 53, top + 8
    block = m_poly([(bx0, H + 8), (bx0, by0 + 16), (bx0 + 16, by0), (bx1 - 16, by0), (bx1, by0 + 16), (bx1, H + 8)])
    p.raise_shape(block & below, 7.0, 5.0, col=iron(1.12), flat=True, spec=0.3, shadow=0.65, reach=10.0)
    p.weld([(bx0 - 2, H), (bx0 - 2, by0 + 16), (bx0 + 16, by0 - 2), (bx1 - 16, by0 - 2), (bx1 + 2, by0 + 16),
            (bx1 + 2, H)], 7724)
    p.bolts([(x, y) for x in (bx0 + 19, bx1 - 19) for y in (top + 34, top + 100, top + 166)], r=6.5, col=iron(1.5))
    # the radar: a bolted ring round its glass, sunk deep, a pale line round the field, and under it a strip
    # of warning stripes between two rivets
    ring = m_rect(rx - 10, ry - 9, rw + 20, rh + 18, c=7)
    glass = m_rect(rx - 3, ry - 3, rw + 6, rh + 6)
    p.raise_shape(ring & ~glass, 3.5, 3.0, col=iron(1.5), flat=True, spec=0.55, gloss=18.0, shadow=0.5, reach=5.0)
    p.raise_shape(glass, -8.0, 4.0, col=rgb("grey", 0), flat=True, spec=0.0)
    p.rivets([(rx - 5, ry - 4), (rx + rw + 4, ry - 4), (rx - 5, ry + rh + 3), (rx + rw + 4, ry + rh + 3)], r=2.6,
             col=iron(1.6), spec=0.55)
    line = m_rect(rx - 2, ry - 2, rw + 4, rh + 4) & ~m_rect(rx - 1, ry - 1, rw + 2, rh + 2)
    p.emit(line, rgb("ice", 7), core=0.0, halo=0.25, reach=2.5)
    strip = m_rect(rx + 24, ry + rh + 14, rw - 48, 14, c=2)
    p.raise_shape(strip, 1.5, 1.5, col=rgb("grey", 1), flat=True, shadow=0.4, reach=3.0)
    hazard_paint(p, strip, 10, iron(1.3))
    p.rivets([(rx + 14, ry + rh + 21), (rx + rw - 15, ry + rh + 21)], r=3.0, col=iron(1.45), spec=0.5)
    # the two wells, each in its ring, with ticks on the outer side, a lamp between two marks under it
    for (x, y, w, h), col_x, name, side in (((hx, hy, hw, hh), spec["columns"][2], "stop", -1),
                                             ((sx, sy, sw, sh), spec["columns"][1], "go", 1)):
        rim = m_rect(x - 7, y - 7, w + 14, h + 14, c=5)
        well = m_rect(x, y, w, h)
        p.raise_shape(rim & ~well, 3.0, 3.0, col=iron(1.5), flat=True, spec=0.55, gloss=18.0, shadow=0.45, reach=4.0)
        p.raise_shape(well, -8.0, 4.0, col=rgb("grey", 0), flat=True, spec=0.0)
        edge = x - 9 if side < 0 else x + w + 9
        for k in range(11):
            n = 8 if k % 5 == 0 else 4
            p.colour(m_rect(edge - n if side < 0 else edge, spec["base"] - 14 * k - 1, n, 2), rgb("mark", 0, 1.1),
                     paint=1.0, bare=iron(1.3), soft=0.3)
        cx = col_x + pw // 2
        p.lamp(cx, y + h + 16, 4.5, rgb(name, 4), lit=1.0, ring=iron(1.4), spill=1.6)
        for s in (-1, 1):
            mark = m_poly([(cx + s * 14, y + h + 21), (cx + s * 20, y + h + 11), (cx + s * 26, y + h + 21)])
            p.colour(mark, rgb("mark", 0, 1.1), paint=1.0, bare=iron(1.3), soft=0.4)
    # the two side plates, striped round their edges
    plates = []
    pw_side = 180
    for x0 in (24, W - 24 - pw_side):
        m = m_rect(x0, top + 26, pw_side, 156, c=10)
        p.raise_shape(m, 3.0, 2.5, col=iron(1.0), flat=True, shadow=0.55, reach=8.0)
        hazard_paint(p, m & ~inside(m, 14), 14, iron(1.3))
        p.rivets([(x0 + dx, top + 26 + dy) for dx in (22, pw_side - 22) for dy in (22, 134)], r=3.0, col=iron(1.45),
                 spec=0.5)
        p.rivets([(x, H - 12) for x in range(x0 + 12, x0 + pw_side, 36)], r=3.0, col=iron(1.4), spec=0.5)
        p.run(x0 + 30, top + 182, 22, 5.0, 0.6)
        p.run(x0 + pw_side - 34, top + 182, 16, 4.0, 0.5)
        plates.append(x0)
    # the grab bar, in a hollow of the left plate
    x0 = plates[0]
    p.raise_shape(m_rect(x0 + 22, top + 70, 136, 68, c=6), -4.0, 3.0, col=iron(0.6), flat=True, spec=0.1)
    for x in (x0 + 28, x0 + 138):
        p.raise_shape(m_rect(x, top + 92, 14, 24, c=2), 5.0, 2.5, col=iron(1.25), flat=True, spec=0.4, shadow=0.5, reach=5.0)
    bar = m_line([(x0 + 35, top + 104), (x0 + 145, top + 104)], 13)
    p.raise_shape(bar, 9.0, 6.5, col=rgb("grey", 7), spec=0.7, gloss=22.0, shadow=0.7, reach=9.0)
    p.colour(bar & (XX > x0 + 54) & (XX < x0 + 126) & (XX % 6 < 3), rgb("grey", 3), spec=0.2, soft=0.4)
    # the arming lever in its slot, with three marks beside it and its pin on a wire
    x1 = plates[1]
    p.raise_shape(m_rect(x1 + 79, top + 50, 22, 112, c=4), -5.0, 3.0, col=rgb("grey", 0), flat=True, spec=0.0)
    for y in (top + 62, top + 104, top + 146):
        p.colour(m_rect(x1 + 107, y, 13, 4), rgb("mark", 0, 1.1), paint=1.0, bare=iron(1.3), soft=0.3)
    p.raise_shape(m_line([(x1 + 138, top + 140), (x1 + 126, top + 122), (x1 + 106, top + 100)], 2), 1.5, 1.0,
           col=rgb("grey", 8), spec=0.6)
    p.raise_shape(m_discs([(x1 + 140, top + 142, 7)]) & ~m_discs([(x1 + 140, top + 142, 3.6)]), 2.2, 1.6,
           col=rgb("mark", 0, 1.1), paint=1.0, bare=iron(1.5), spec=0.5, shadow=0.5, reach=3.0)
    p.raise_shape(m_line([(x1 + 90, top + 140), (x1 + 90, top + 76)], 8), 6.0, 4.0, col=rgb("steel", 10), spec=0.75,
           gloss=24.0, shadow=0.6, reach=6.0)
    p.raise_shape(m_line([(x1 + 62, top + 72), (x1 + 118, top + 72)], 14), 10.0, 7.0, col=blend(rgb("orrow", 7), rgb("stop", 4), 0.5),
           paint=1.0, bare=iron(1.5), spec=0.6, gloss=30.0, shadow=0.7, reach=9.0)
    p.weather(chips=1.3, grime=1.3, rust=MAUL_RUST)
    p.scratches(170, 7725, where=below)
    down = np.clip((YY - top) / float(H - top), 0, 1)
    a = on_palette(p.render(tint=1.02 - 0.26 * down ** 1.2), MAUL_RAMPS,
                   [(spec["columns"][1] + pw // 2, sy + sh + 16, 11, "go")])
    # what the game draws in: the radar's field, and the readings' wells the pieces are laid over
    a[line] = entry("ice", 7)
    for rect in (spec["radar"], spec["gauges"]) + tuple(spec["wells"]):
        fill(a, rect, BLACK)
    put_pieces(a, spec)
    a[:top, :] = 0
    return a


MAKERS = {"craft_hornet": hornet_panel, "craft_hornet_frame": hornet_frame, "craft_maul": maul_panel,
          "craft_maul_frame": maul_frame}


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        game = args[0]
    check = "--check" in sys.argv
    bad = False
    for name, make in MAKERS.items():
        idx = make()
        path = os.path.join(game, "pictures", name + ".png")
        if check:
            import tempfile
            with tempfile.TemporaryDirectory() as tmp:
                other = os.path.join(tmp, name + ".png")
                Q.write_indexed(other, idx, P)
                if not os.path.exists(path) or open(path, "rb").read() != open(other, "rb").read():
                    print("pictures/%s.png is not what craft_art.py writes" % name)
                    bad = True
        else:
            Q.write_indexed(path, idx, P)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
