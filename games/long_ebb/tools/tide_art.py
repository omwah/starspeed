"""Draws the Ebb as it rises over the star chart: `pictures/chart_tide.png`, which `map.tide.picture` of
`layouts/chart.json` names (layouts.py writes the name; places.CHART gives the view's size).

    tide_art.py <game dir>           # pictures/chart_tide.png
    tide_art.py <game dir> --check   # exits 1 if the file is not what this would write

The game lays the picture's lower part over the chart's view, its bottom edge on the view's, as many rows of
it as the day's percent of the view's height: the picture does not move, it is cut. So the row the cut falls
on is the tide's leading edge, and the picture is made to have an edge there whatever the percent:

  * it is built of forty swells, one for each day, stacked from the bottom. The top row of the swell of day d
    is the row the cut of day d falls on (day * 100 / 40 percent, as the game's rules count it), and each swell
    begins there with a ragged crest: clear down to the crest, a stipple of spray thinning upward over it and a
    pale rim along it. The swell of the day above ends in a short ragged underside, so the seam between two
    swells is a thin ragged gap and nowhere a ruled line;
  * the rows the other percents cut on (a hundred in all) are broken by short clear dashes, so that no cut
    shows a whole straight edge.

What it shows: the Ebb is cold dust, a cold starless front (the story's words). The body is a cold slate
blue, dark, in slow level bands with a few long pale streaks and a few short glints of sheen on the dust (no
stars: it is starless), going to black toward the bottom edge. The chart shows only through the seams and the
spray: plainly under the leading crest, as dotted slivers lower down.

Everything is drawn here from the palette's own entries, by numbers alone (no renders, no chance: two runs give
the same bytes). It uses the steel ramp, the darkest grey and four dim entries of the ice ramp: none the
engine turns, and none the chart writes its names, lines or marks in. Needs numpy.
"""
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import places
import quantise as Q

P = Q.pal()
W, H = places.CHART["view"][2], places.CHART["view"][3]
DAYS = 40  # (numbers.lua: the Ebb arrives on day forty)
STEEL = P["ramps"]["steel"][0]
ICE = P["ramps"]["ice"][0]
BLACK = P["ramps"]["grey"][0]  # the darkest grey: opaque black (entry 0 is clear)
SWELL = 1.5  # how many steps a swell is lighter at its crest, and darker at its foot, than the body there
BODY_TOP = 8  # the lightest step of the steel ramp the body, its rims and its spray may reach
GLINTS = (ICE + 4, ICE + 5, ICE + 6, ICE + 7)  # dim, cold; below the chart's own 200, 203 and 205


def cut(percent):
    """The first row of the picture that is shown at a percent (the game's own sum)."""
    return H - H * percent // 100


def mixed(*parts):
    """A number 0 to 1 for each element, from whole numbers alone (the same on every machine)."""
    shape = np.broadcast(*[np.asarray(p) for p in parts]).shape
    h = np.zeros(shape or (1,), dtype=np.uint32)  # (sums of whole arrays wrap; a lone number's would warn)
    for k, p in enumerate(parts):
        h = (h ^ (np.asarray(p).astype(np.int64) & 0xFFFFFFFF).astype(np.uint32)) * np.uint32(0x9E3779B1 + 2 * k)
        h ^= h >> np.uint32(15)
    h *= np.uint32(0x85EBCA6B)
    h ^= h >> np.uint32(13)
    h *= np.uint32(0xC2B2AE35)
    h ^= h >> np.uint32(16)
    return (h.astype(np.float64) / 4294967296.0).reshape(shape)


def smooth(x, y, sx, sy, seed):
    """Smooth noise 0 to 1 over the plane, one knot every sx by sy."""
    fx, fy = np.asarray(x, dtype=np.float64) / sx, np.asarray(y, dtype=np.float64) / sy
    ix, iy = np.floor(fx).astype(np.int64), np.floor(fy).astype(np.int64)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a, b = mixed(ix, iy, seed), mixed(ix + 1, iy, seed)
    c, d = mixed(ix, iy + 1, seed), mixed(ix + 1, iy + 1, seed)
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def crest(day, xs):
    """How many rows below its cut the swell of a day begins, for each column: 0 at its highest
    points, a long slow wave with ragged detail on it, and a deeper notch here and there."""
    wave = (0.50 * smooth(xs, 0, 150, 1, 100 + day) + 0.30 * smooth(xs, 0, 47, 1, 200 + day) +
            0.20 * smooth(xs, 0, 11, 1, 300 + day))
    wave = (wave - wave.min()) / (wave.max() - wave.min())
    notch = np.clip((smooth(xs, 0, 60, 1, 400 + day) - 0.72) / 0.28, 0, 1)
    return np.rint(8.0 * (1 - wave) ** 1.2 + 5.0 * notch).astype(np.int64)


def tide():
    xs = np.arange(W)
    yy, xx = np.mgrid[0:H, 0:W]
    depth = yy / float(H - 1)

    # The body: a step of the steel ramp for each pixel, lighter above and black at the bottom, in
    # slow level bands that sag and rise a little along the view.
    sag = 14.0 * smooth(xx, 0, 420, 1, 1) + 5.0 * smooth(xx, 0, 130, 1, 2)
    level = 4.4 - 2.6 * depth ** 0.85
    level += 1.5 * (smooth(xx, yy + sag, 330, 17, 3) - 0.5) + 0.9 * (smooth(xx, yy + sag, 120, 7, 4) - 0.5)
    streak = smooth(xx, yy + sag, 210, 3.2, 5)
    level += np.clip((streak - 0.80) / 0.2, 0, 1) * (1.6 - 0.9 * depth)
    level -= np.clip((depth - 0.90) / 0.10, 0, 1) * 2.2  # the last rows go to black

    lit = np.clip(1.8 * smooth(xx, yy + sag, 380, 70, 6) - 0.4, 0, 1)  # slow patches where the swells catch the light
    level += 1.0 * (lit - 0.5)
    bayer = Q.BAYER8[yy % 8, xx % 8] / 64.0
    clear = np.zeros((H, W), dtype=bool)
    veil = np.zeros((H, W), dtype=bool)
    spray = np.zeros((H, W), dtype=bool)
    grain = mixed(xx, yy, 7)
    tuft = 0.55 * grain + 0.45 * smooth(xx, yy, 5, 2, 8)
    cuts = [H] + [cut(day * 100 // DAYS) for day in range(1, DAYS + 1)]
    for day in range(1, DAYS + 1):
        top, below = cuts[day], cuts[day - 1]
        c = crest(day, xs)
        gain = np.clip(1.7 * smooth(xs, 0, 170, 1, 500 + day) - 0.3, 0.08, 1.0) * (1.0 - 0.4 * top / float(H))
        for y in range(top, below):
            rel = y - top - c  # rows below the crest; negative above it
            over = rel < 0
            dense = np.exp(rel / 2.2) * (0.8 + 0.5 * smooth(xs, y, 23, 3, 600 + day))
            wet = over & (dense > tuft[y])
            clear[y] |= over & ~wet
            # under the cut the gap is open; lower in it a thin dark veil gathers, to half at most
            veil[y] |= over & ~wet & (np.minimum(0.5, 0.13 * (y - top - 1)) > bayer[y])
            spray[y] |= wet
            # the swell is lit along its crest and dark at its foot, where the next one's seam is
            fall = np.clip(rel / np.maximum(1.0, below - top - c - 1.0), 0, 1)
            level[y] += np.where(wet, 1.6, SWELL * ((0.5 + 0.5 * lit[y]) - (1.5 + 0.5 * lit[y]) * fall ** 0.7))
            # the rim: palest on the crest's own row, gone four rows down
            level[y] += np.where(rel == 0, 2.6, np.where(rel == 1, 1.4, np.where((rel == 2) | (rel == 3), 0.5, 0))) * gain
        # the underside of the swell above: a few rows eaten away over the deepest of this crest
        if day < DAYS:
            under = np.minimum(3, c * 2 // 5)
            for k in range(1, 4):
                y = top - k
                eaten = (under >= k) & (np.exp(-(k - 1) / 1.6) * 0.9 > tuft[y])
                clear[y] |= eaten

    # The rows the other percents cut on: short clear dashes, so no cut is a whole straight edge.
    for percent in range(1, 101):
        y = cut(percent)
        if y in cuts or y >= H:
            continue
        dash = 0.6 * smooth(xs, 0, 4, 1, 700 + percent) + 0.4 * mixed(xs, 800 + percent)
        clear[y] |= (dash > 0.70) & ~spray[y]

    # The steps, with an ordered dither between them.
    step = np.floor(level + bayer).astype(np.int64)
    idx = np.where(step < 0, BLACK, STEEL + np.clip(step, 0, BODY_TOP)).astype(np.uint8)

    # A few glints: short level dashes of sheen, in the body only and thinning with the depth.
    gx, gy = np.meshgrid(np.arange(0, W, 44), np.arange(0, H, 19))
    for cx, cy in zip(gx.ravel(), gy.ravel()):
        if mixed(cx, cy, 11) > 0.050 * (1.25 - cy / float(H)):
            continue
        x = int(cx + 40 * mixed(cx, cy, 12))
        y = int(cy + 17 * mixed(cx, cy, 13))
        half = 2 + int(4 * mixed(cx, cy, 14))
        if y >= H - 40 or x - half < 0 or x + half >= W:
            continue
        if clear[y - 1:y + 2, x - half:x + half + 1].any() or spray[y - 1:y + 2, x - half:x + half + 1].any():
            continue
        idx[y, x - half:x + half + 1] = GLINTS[0]
        idx[y, x - half // 2:x + half // 2 + 1] = GLINTS[1 + int(2 * mixed(cx, cy, 15))]
        idx[y, x] = GLINTS[3]

    idx[clear] = 0
    idx[veil] = STEEL
    return idx


MAKERS = {"chart_tide": tide}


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
                    print("pictures/%s.png is not what tide_art.py writes" % name)
                    bad = True
        else:
            Q.write_indexed(path, idx, P)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
