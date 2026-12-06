"""Draws what the fighter (the hornet) and the kamikaze craft (the maul) are flown from: for each a panel
picture (the instruments' wells, the console round them and the pieces the instruments are cut from) and a
frame laid over the view (the fighter's canopy, the kamikaze craft's armoured shell with its slit).

    craft_art.py <game dir>           # pictures/craft_hornet.png, craft_hornet_frame.png, craft_maul.png, craft_maul_frame.png
    craft_art.py <game dir> --check   # exits 1 if the four files are not what this would write

Everything is drawn here, from polygons and the palette's own entries (no renders, no chance: two runs give
the same bytes). These are drawings to stand in until the pictures are painted: the layout (layouts.py, from
places.CRAFTS) names the four pictures, so a painted picture of the same name and size replaces each one, and
nothing else has to change; tools/pictures.md says where each is laid and what must stay clear. Colour 0 of a
frame lets the view show; the panels are solid below the view, but for the wells the game clears and draws in.
Needs numpy and Pillow.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import places
import quantise as Q

P = Q.pal()
W, H = 960, 540
BLACK = P["ramps"]["grey"][0]  # the darkest grey: opaque black (entry 0 is clear)


def entry(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, int(round(step))))


class Sheet:
    """A picture of palette entries being drawn, with polygons, lines and shaded strips."""

    def __init__(self):
        self.img = Image.new("L", (W, H), 0)
        self.d = ImageDraw.Draw(self.img)

    def poly(self, points, value):
        self.d.polygon([(float(x), float(y)) for x, y in points], fill=int(value))

    def rect(self, x, y, w, h, value):
        self.d.rectangle([x, y, x + w - 1, y + h - 1], fill=int(value))

    def line(self, p0, p1, value, width=1):
        self.d.line([p0, p1], fill=int(value), width=width)

    def disc(self, x, y, r, value):
        self.d.ellipse([x - r, y - r, x + r, y + r], fill=int(value))

    def tube(self, path, width, ramp, lo, hi, steps=6, light=(-0.35, -0.5)):
        """A strip along `path` (points), `width` across, shaded as a lit tube: dark at its edges, the
        brightest line a little toward the light."""
        for k in range(steps):
            w = width * (1.0 - k / float(steps))
            if w < 1.0:
                break
            shift = (width - w) * 0.5
            value = entry(ramp, lo + (hi - lo) * k / max(1, steps - 1))
            for a, b in zip(path, path[1:]):
                dx, dy = b[0] - a[0], b[1] - a[1]
                n = math.hypot(dx, dy) or 1.0
                nx, ny = -dy / n, dx / n
                # the shift is toward the light, along the normal's side that faces it
                side = 1.0 if nx * light[0] + ny * light[1] > 0 else -1.0
                ox, oy = nx * shift * side * 0.5, ny * shift * side * 0.5
                hw = w / 2.0
                quad = [(a[0] + nx * hw + ox, a[1] + ny * hw + oy), (b[0] + nx * hw + ox, b[1] + ny * hw + oy),
                        (b[0] - nx * hw + ox, b[1] - ny * hw + oy), (a[0] - nx * hw + ox, a[1] - ny * hw + oy)]
                self.poly(quad, value)
                self.disc(a[0] + ox, a[1] + oy, hw, value)
                self.disc(b[0] + ox, b[1] + oy, hw, value)

    def rivet(self, x, y, ramp="steel", r=2):
        self.disc(x + 1, y + 1, r, entry(ramp, 2))
        self.disc(x, y, r, entry(ramp, 9))
        self.disc(x - 1, y - 1, max(1, r - 1), entry(ramp, 13))

    def array(self):
        return np.array(self.img, dtype=np.uint8)


def gradient(a, rect, ramp, lo, hi, vertical=True):
    """Fills `rect` of the array with a ramp that runs from `lo` to `hi` along it."""
    x, y, w, h = rect
    n = h if vertical else w
    for i in range(n):
        v = entry(ramp, lo + (hi - lo) * i / max(1, n - 1))
        if vertical:
            a[y + i, x:x + w] = v
        else:
            a[y:y + h, x + i] = v


def bevel_rect(s, rect, ramp, outer=4, deep=3):
    """A rectangular bezel round `rect` (a well): lit on its top and left, dark on its bottom and right, and a
    black well inside."""
    x, y, w, h = rect
    o = outer
    s.rect(x - o, y - o, w + 2 * o, h + 2 * o, entry(ramp, deep + 5))
    s.poly([(x - o, y - o), (x + w + o, y - o), (x + w, y), (x, y)], entry(ramp, deep + 9))
    s.poly([(x - o, y - o), (x, y), (x, y + h), (x - o, y + h + o)], entry(ramp, deep + 7))
    s.poly([(x + w + o, y - o), (x + w + o, y + h + o), (x + w, y + h), (x + w, y)], entry(ramp, deep))
    s.poly([(x - o, y + h + o), (x, y + h), (x + w, y + h), (x + w + o, y + h + o)], entry(ramp, deep - 1))
    s.rect(x, y, w, h, BLACK)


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


def hazard(a, rect, ramp_dark, step=14):
    """Diagonal stripes of the yellow mark and a dark colour in `rect`."""
    x, y, w, h = rect
    yy, xx = np.mgrid[0:h, 0:w]
    stripe = ((xx + yy) // step) % 2 == 0
    a[y:y + h, x:x + w] = np.where(stripe, P["ramps"]["mark"][0], ramp_dark)


def edge_lines(a, mask, light, dark):
    """A line of `light` along the top and left edges of a mask's solid part and of `dark` along the bottom and
    right edges (a bevel an instrument maker would cut)."""
    up = np.zeros_like(mask)
    up[1:, :] = ~mask[:-1, :]
    left = np.zeros_like(mask)
    left[:, 1:] = ~mask[:, :-1]
    down = np.zeros_like(mask)
    down[:-1, :] = ~mask[1:, :]
    right = np.zeros_like(mask)
    right[:, :-1] = ~mask[:, 1:]
    a[mask & (up | left)] = light
    a[mask & (down | right) & ~(up | left)] = dark


# ---------------------------------------------------------------------------------------------------------------
# The fighter

def hornet_frame():
    """The canopy: an arched top rail, two slanted struts, the side rails, a short spine at the top, and the sill
    (the glare shield) along the bottom of the view; the rest is clear."""
    spec = places.CRAFTS["hornet"]
    view_h = spec["view_h"]
    s = Sheet()
    # the arch
    arch = [(x, 12 + 30 * ((x - 480) / 480.0) ** 2) for x in range(-20, 981, 40)]
    # side rails and slanted struts first (the arch is laid over their tops)
    for side in (1, -1):
        def mx(x):
            return x if side == 1 else W - x
        s.tube([(mx(14), view_h + 4), (mx(14), 48)], 22, "steel", 2, 11)
        s.tube([(mx(92), view_h + 4), (mx(226), 30)], 30, "steel", 2, 12)
        # a gusset where the strut meets the arch
        s.poly([(mx(190), 22), (mx(262), 22), (mx(236), 60)], entry("steel", 6))
        s.poly([(mx(190), 22), (mx(236), 22), (mx(218), 44)], entry("steel", 9))
    s.tube(arch, 28, "steel", 2, 12)
    # the short spine at the top, with its brace
    s.poly([(450, 0), (510, 0), (492, 70), (468, 70)], entry("steel", 4))
    s.tube([(480, 0), (480, 66)], 18, "steel", 3, 12)
    s.disc(480, 70, 11, entry("steel", 5))
    s.disc(480, 70, 7, entry("steel", 10))
    # the sill: a glare shield that rises a little in the middle where the hood is
    sill = [(0, view_h), (0, 296), (150, 304), (330, 311), (480, 314), (630, 311), (810, 304), (960, 296),
            (960, view_h)]
    s.poly(sill, entry("grey", 3))
    s.poly([(0, 296), (150, 304), (330, 311), (480, 314), (630, 311), (810, 304), (960, 296), (960, 300),
            (810, 308), (630, 315), (480, 318), (330, 315), (150, 308), (0, 300)], entry("steel", 11))
    # rivets along the struts, the rails and the arch
    for side in (1, -1):
        for k in range(1, 9):
            t = k / 9.0
            x = 92 + (226 - 92) * t
            y = view_h + 4 + (30 - view_h - 4) * t
            s.rivet(x - 9 if side == 1 else W - x + 9, y, "steel", 2)
        for y in range(70, view_h - 20, 38):
            s.rivet(14 if side == 1 else W - 14, y, "steel", 2)
    for x in range(30, W, 52):
        s.rivet(x, 12 + 30 * ((x - 480) / 480.0) ** 2, "steel", 2)
    a = s.array()
    a[view_h:, :] = 0
    # (what the sill leaves of the view is clear: nothing but the frame is drawn)
    return a


def hornet_panel():
    """The fighter's panel from its seat: a dash under the glass, the radar's well in the middle (bigger than
    the tug's), the three instruments' wells at the left, the pieces they are cut from inside the radar's well
    (the game clears it each frame), and a plate of switches and lamps at the right."""
    spec = places.CRAFTS["hornet"]
    s = Sheet()
    a = np.zeros((H, W), dtype=np.uint8)
    top = spec["view_h"]
    gradient(a, (0, top, W, H - top), "steel", 3, 6)
    s.img = Image.fromarray(a, "L")
    s.d = ImageDraw.Draw(s.img)
    # the coaming: a lip under the glass, lit on its top
    s.rect(0, top, W, 6, entry("steel", 12))
    s.rect(0, top + 6, W, 3, entry("steel", 8))
    s.rect(0, top + 9, W, 2, BLACK)
    # panel seams
    for x in (320, 616):
        s.rect(x, top + 11, 2, H - top, entry("steel", 1))
        s.rect(x + 2, top + 11, 1, H - top, entry("steel", 8))
    # the radar's well (bigger than the tug's) and the instruments' well
    rx, ry, rw, rh = spec["radar"]
    bevel_rect(s, (rx, ry, rw, rh), "steel", outer=6)
    gx, gy, gw, gh = spec["gauges"]
    bevel_rect(s, (gx, gy, gw, gh), "steel", outer=6)
    # a lamp over each column: the charge's (cyan), the speed's (green) and the hull's (red)
    for (px, py), name in zip(spec["cuts"], ("signal", "go", "stop")):
        pass
    for x, name in zip(spec["columns"], ("signal", "go", "stop")):
        cx = x + spec["piece"][0] // 2
        s.disc(cx, gy - 17, 5, entry("steel", 3))
        s.disc(cx, gy - 17, 4, entry(name, 5))
        s.disc(cx - 1, gy - 18, 1, entry(name, 7))
    # the right plate: vents, switches and dim lamps
    px0 = 640
    for k in range(5):
        y = top + 24 + k * 12
        s.rect(px0, y, 150, 6, BLACK)
        s.rect(px0, y + 6, 150, 1, entry("steel", 10))
    for k in range(6):
        x = px0 + 12 + k * 26
        s.rect(x, top + 104, 12, 26, entry("steel", 2))
        s.rect(x + 2, top + 106 + (14 if k % 2 else 0), 8, 10, entry("steel", 12))
        s.disc(x + 6, top + 146, 5, entry("steel", 3))
        s.disc(x + 6, top + 146, 3, entry(("stop", "go", "signal")[k % 3], 2))
    s.rect(px0 + 170, top + 22, 100, 100, entry("steel", 2))
    s.rect(px0 + 174, top + 26, 92, 92, BLACK)
    for k in range(4):
        s.rect(px0 + 182 + k * 20, top + 34, 12, 76, entry("steel", 4))
        s.rect(px0 + 182 + k * 20, top + 34 + 10 * k, 12, 6, entry("steel", 12))
    for x in range(10, W, 46):
        s.rivet(x, top + 17, "steel", 2)
    for x in (24, 296, 336, 600, 632, 936):
        for y in (top + 28, H - 14):
            s.rivet(x, y, "steel", 2)
    a = s.array()
    # the pieces the instruments are cut from, where the game clears the radar's field each frame
    put_pieces(a, spec)
    a[:top, :] = 0
    return a


# ---------------------------------------------------------------------------------------------------------------
# The kamikaze craft

def maul_frame():
    """The armoured shell: heavy plates over all of the view but a narrow slit with slanted ends, a bevelled
    lip round the slit with warning stripes above and below it, seams, bolts and streaks of rust."""
    spec = places.CRAFTS["maul"]
    view_h = spec["view_h"]
    a = np.zeros((H, W), dtype=np.uint8)
    # the plates: dark gunmetal, lighter toward the slit, with a faint grain
    rng = np.random.RandomState(1279)
    base = np.zeros((view_h, W), dtype=np.float32)
    mid = (spec["slit"][0][1] + spec["slit"][3][1]) / 2.0
    yy = np.arange(view_h, dtype=np.float32)[:, None]
    base += 3.0 + 3.5 * (1.0 - np.minimum(1.0, np.abs(yy - mid) / 170.0))
    base += rng.rand(view_h, W).astype(np.float32) * 1.2
    a[:view_h, :] = np.vectorize(lambda v: entry("grey", v))(base).astype(np.uint8)
    s = Sheet()
    s.img = Image.fromarray(a, "L")
    s.d = ImageDraw.Draw(s.img)
    # seams of the plates: a dark line with a light line under it, and bolts along them
    for y in spec["seams_y"]:
        s.rect(0, y, W, 3, entry("grey", 0))
        s.rect(0, y + 3, W, 1, entry("grey", 7))
    for x in spec["seams_x"]:
        s.rect(x, 0, 3, view_h, entry("grey", 0))
        s.rect(x + 3, 0, 1, view_h, entry("grey", 7))
    # the lip of the slit: a bevel of three steps, drawn as the slit polygon grown
    slit = spec["slit"]
    cx = sum(p[0] for p in slit) / len(slit)
    cy = sum(p[1] for p in slit) / len(slit)

    half_w = max(abs(p[0] - cx) for p in slit)
    half_h = max(abs(p[1] - cy) for p in slit)

    def grown(points, d):
        # (the slit made larger by `d` all round: each side's distance from the middle is stretched by it)
        return [(cx + (x - cx) * (1 + d / half_w), cy + (y - cy) * (1 + d / half_h)) for x, y in points]
    for d, v in ((30, 2), (24, 6), (18, 10), (12, 5), (6, 8)):
        s.poly(grown(slit, d), entry("grey", v))
    a = s.array()
    # warning stripes on the shell above and below the slit, between the slit's lip and the first seam
    hx0, hx1 = spec["hazard_x"]
    for y0, y1 in spec["hazard_y"]:
        mask = np.zeros((H, W), dtype=bool)
        mask[y0:y1, hx0:hx1] = True
        stripe = (((np.arange(W)[None, :] + np.arange(H)[:, None]) // 12) % 2 == 0)
        a[mask & stripe] = P["ramps"]["mark"][0]
        a[mask & ~stripe] = entry("grey", 1)
        a[y0:y0 + 2, hx0:hx1] = entry("grey", 1)
        a[y1 - 2:y1, hx0:hx1] = entry("grey", 1)
    s.img = Image.fromarray(a, "L")
    s.d = ImageDraw.Draw(s.img)
    # bolts: big ones at the corners of the slit's lip and along the seams
    for x, y in spec["bolts"]:
        s.disc(x + 2, y + 2, 7, entry("grey", 1))
        s.disc(x, y, 7, entry("grey", 9))
        s.disc(x - 1, y - 1, 5, entry("grey", 12))
        s.rect(x - 4, y - 1, 8, 2, entry("grey", 3))
    for y in spec["seams_y"]:
        for x in range(24, W, 60):
            s.rivet(x, y - 9, "grey", 3)
            s.rivet(x, y + 12, "grey", 3)
    a = s.array()
    # grime: a few streaks run down from the bolts of the top seam
    for x in range(54, W, 120):
        length = 30 + int(rng.rand() * 50)
        for dy in range(length):
            y = spec["seams_y"][0] + 12 + dy
            if y >= view_h or a[y, x] == 0:
                continue
            a[y, x:x + 2] = entry("grey", 1 + 2 * dy / float(length))
    # the slit itself is clear, and so is everything below the view
    hole = Image.new("L", (W, H), 0)
    ImageDraw.Draw(hole).polygon([(float(x), float(y)) for x, y in slit], fill=255)
    a[np.array(hole) > 0] = 0
    a[view_h:, :] = 0
    return a


def maul_panel():
    """The armoured console under the slit: two deep wells for the only two readings (the hull's integrity and the
    speed), thick plates and bolts round them and warning stripes at the sides; nothing else."""
    spec = places.CRAFTS["maul"]
    s = Sheet()
    a = np.zeros((H, W), dtype=np.uint8)
    top = spec["view_h"]
    gradient(a, (0, top, W, H - top), "grey", 3, 5)
    s.img = Image.fromarray(a, "L")
    s.d = ImageDraw.Draw(s.img)
    # a heavy lip under the shell
    s.rect(0, top, W, 10, entry("grey", 11))
    s.rect(0, top + 10, W, 4, entry("grey", 5))
    s.rect(0, top + 14, W, 2, BLACK)
    gx, gy, gw, gh = spec["gauges"]
    # the plate round the two wells, with a deep bezel
    s.rect(gx - 30, gy - 22, gw + 60, gh + 40, entry("grey", 4))
    s.rect(gx - 30, gy - 22, gw + 60, 3, entry("grey", 10))
    bevel_rect(s, (gx, gy, gw, gh), "grey", outer=8, deep=2)
    a = s.array()
    # warning stripes at the sides, on plates of their own
    for x0 in (36, W - 36 - 180):
        hazard(a, (x0, top + 40, 180, 96), entry("grey", 1))
        a[top + 40:top + 42, x0:x0 + 180] = entry("grey", 1)
        a[top + 134:top + 136, x0:x0 + 180] = entry("grey", 1)
    s.img = Image.fromarray(a, "L")
    s.d = ImageDraw.Draw(s.img)
    for x0 in (36, W - 36 - 180):
        s.rect(x0 - 3, top + 37, 186, 3, entry("grey", 11))
        s.rect(x0 - 3, top + 136, 186, 3, entry("grey", 1))
        for y in (top + 160, top + 188):
            for x in range(x0 + 10, x0 + 180, 40):
                s.rivet(x, y, "grey", 3)
    for x, y in ((gx - 20, gy - 12), (gx + gw + 20, gy - 12), (gx - 20, gy + gh + 14), (gx + gw + 20, gy + gh + 14)):
        s.disc(x + 2, y + 2, 7, entry("grey", 1))
        s.disc(x, y, 7, entry("grey", 9))
        s.disc(x - 1, y - 1, 5, entry("grey", 12))
    # two unlit lamps over the wells' middle, one for each reading
    for x in (spec["columns"][1] + spec["piece"][0] // 2, spec["columns"][2] + spec["piece"][0] // 2):
        s.disc(x, gy - 16, 5, entry("grey", 2))
        s.disc(x, gy - 16, 3, entry("grey", 6))
    a = s.array()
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
