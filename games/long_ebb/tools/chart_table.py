"""The star chart's picture: a navigator's table of brass and steel whose glass shows the Shoal's dust.

Two halves, both for the places of places.py (CHART):

  relief(B, pal, M, rivets)   builds the table in Blender (rooms.py calls it and renders chart_table.png)
  picture(src, game)          draws the dust under the glass and the legend's card on that render, and
                              writes pictures/chart_table.png on the shared palette (pictures.py calls it)

  chart_table.py <game dir>           # draws both again on the pictures/chart_table.png that is there
  chart_table.py <game dir> --check   # exits 1 if the picture is not what this would write

The glass has nothing of the map itself: the game draws the systems over it in three dimensions and turns
them (layouts/chart.json, `"mode": "space"`), and whatever were painted here would stay behind. So there is only
dust and a few faint, far stars. The legend tells whose each sun is: the balls of the suns a people holds
(clusters/1.json) in the colours the game draws them in (content/star_map.json), by the people's name. The game
writes the systems' names, its marks, the heading, the bar, the fuel and the help over the picture, so the wells
for those are left plain. The navigator's dial under the fuel is rendered with a needle fixed at one place;
`picture` paints a clean face over it (chart_dial.py), and the game lays the needle of the day over that.
Everything is made from numbers here; the same run gives the same picture.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import places

SEED = 1620
FAR_STARS, FAR_LIGHT = 700, 0.5  # how many far stars there are under the glass, and how much of their light is left
UNHELD = "Uninhabited"  # what the legend calls a sun that no people holds
DUST_LIGHT = 0.5  # how bright the dust is under the glass: low, so that no sun or name is lost over it


def half(r):
    """A rectangle of the 1920 x 1080 places in the 960 x 540 units the panels are built in."""
    return tuple(v / 2.0 for v in r)


# ---------------------------------------------------------------------------------------------
# The table, in Blender


def relief(B, pal, M, rivets):
    """The table: a dark steel top, the chart's glass in a brass rim with graduated corners, wells for the
    heading, the bar, the help, the legend and the fuel, and a navigator's dial and knobs."""
    C = places.CHART
    R = math.radians
    P = B.Panel(960, 540)
    top = B.mat("table", pal("steel", 4), 0.6, 0.35, bump=0.22, bscale=28, grain=0.4)
    brass = M["brass"]
    old_brass = B.mat("old_brass", pal("glow", 15), 0.5, 0.65, bump=0.1, bscale=60, grain=0.35,
                      wear=pal("paint", 4), wscale=9.0, wamount=0.3)
    slab = P.box(0, 0, 960, 540, 10, 20, top, 0, name="table")
    # plates of the table's top
    for sx in (240, 480, 720):
        P.box(sx - 0.5, 0, 1, 540, 10.15, 1, M["black"], 0)
    # the glass: a deep well, a brass rim, a steel lip inside it
    x, y, w, h = half(C["view"])
    P.well(slab, x, y, w, h, 10, 40)
    P.box(x - 10, y - 10, w + 20, h + 20, -8, 4, M["black"], 0)
    for bx, by, bw, bh in ((x - 10, y - 10, w + 20, 10), (x - 10, y + h, w + 20, 10), (x - 10, y - 10, 10, h + 20),
                           (x + w, y - 10, 10, h + 20)):
        P.box(bx, by, bw, bh, 16, 8, brass, 1.6)
    for bx, by, bw, bh in ((x - 3, y - 3, w + 6, 3), (x - 3, y + h, w + 6, 3), (x - 3, y - 3, 3, h + 6),
                           (x + w, y - 3, 3, h + 6)):
        P.box(bx, by, bw, bh, 12, 6, M["steel_dark"], 0.6)
    pts = [(x - 5 + i * (w + 10) / 18, y - 5) for i in range(19)] + [(x - 5 + i * (w + 10) / 18, y + h + 5) for i in range(19)]
    pts += [(x - 5, y - 5 + i * (h + 10) / 10) for i in range(1, 10)] + [(x + w + 5, y - 5 + i * (h + 10) / 10) for i in range(1, 10)]
    rivets(P, M["steel_light"], pts, 16, 1.5)
    # the corners: brass plates with a stud
    for cx_, cy_ in ((x - 10, y - 10), (x + w + 10, y - 10), (x - 10, y + h + 10), (x + w + 10, y + h + 10)):
        P.box(cx_ - 10, cy_ - 10, 20, 20, 18, 6, old_brass, 2.0)
        a = P.at(cx_, cy_, 18)
        B.cyl((a[0], a[1], a[2] + 1.5 * P.s), 5 * P.s, 4 * P.s, M["steel_light"], verts=24, bevel=1.0 * P.s)
    # the wells the game writes in: a steel bezel, a sunk bed
    for key, mm in (("title", old_brass), ("bar", M["steel"]), ("help", M["steel_dark"]), ("legend", old_brass)):
        wx, wy, ww, wh = half(C[key])
        bz = P.box(wx - 7, wy - 7, ww + 14, wh + 14, 15, 7, mm, 1.6)
        P.well(bz, wx - 1, wy - 1, ww + 2, wh + 2, 15, 9)
        P.well(slab, wx - 1, wy - 1, ww + 2, wh + 2, 10, 6)
        P.box(wx - 2, wy - 2, ww + 4, wh + 4, 5, 2, M["black"], 0)
        rivets(P, M["steel_light"], [(wx - 3.5, wy - 3.5), (wx + ww + 3.5, wy - 3.5), (wx - 3.5, wy + wh + 3.5),
                                     (wx + ww + 3.5, wy + wh + 3.5)], 15, 1.3)
    f0, f1 = (half(r) for r in C["fuel"])
    fx, fy, fw, fh = f0[0], f0[1], f0[2], f1[1] + f1[3] - f0[1]
    bz = P.box(fx - 7, fy - 7, fw + 14, fh + 14, 15, 7, M["steel"], 1.6)
    for wx, wy, ww, wh in (f0, f1):
        P.well(bz, wx - 1, wy - 1, ww + 2, wh + 2, 15, 9)
        P.well(slab, wx - 1, wy - 1, ww + 2, wh + 2, 10, 6)
        P.box(wx - 2, wy - 2, ww + 4, wh + 4, 5, 2, M["black"], 0)
    rivets(P, brass, [(fx - 3.5, fy - 3.5), (fx + fw + 3.5, fy - 3.5), (fx - 3.5, fy + fh + 3.5),
                      (fx + fw + 3.5, fy + fh + 3.5)], 15, 1.3)
    # the navigator's dial under the fuel: a brass ring, a pale face, a needle, and two knobs
    dx, dy_ = fx + fw / 2 - 36, fy + fh + 62
    a = P.at(dx, dy_, 10)
    B.cyl((a[0], a[1], a[2] + 3 * P.s), 44 * P.s, 6 * P.s, old_brass, verts=64, bevel=1.5 * P.s)
    B.cyl((a[0], a[1], a[2] + 6.2 * P.s), 37 * P.s, 1.0 * P.s, B.mat("face", pal("vellid", 14), 0.5), verts=64)
    for i in range(24):
        ang = R(i * 15)
        long_ = i % 6 == 0
        r0 = 33 - (7 if long_ else 3.5)
        px_, py_ = dx + math.sin(ang) * (r0 + 33) / 2, dy_ - math.cos(ang) * (r0 + 33) / 2
        t = P.at(px_, py_, 16.9)
        B.box(t, ((1.4 if long_ else 0.8) * P.s, (33 - r0) * P.s, 0.3 * P.s), M["black"], rot=(0, 0, -ang))
    n = P.at(dx + 9, dy_ - 9, 17.6)
    B.box(n, (2.0 * P.s, 44 * P.s, 0.8 * P.s), B.mat("needle", pal("stop", 4), 0.4, 0.2), rot=(0, 0, R(-45)))
    B.cyl((a[0], a[1], a[2] + 8.5 * P.s), 4.5 * P.s, 3 * P.s, brass, verts=24, bevel=0.8 * P.s)
    for k, (kx, ky, kr) in enumerate(((dx + 82, dy_ - 22, 15), (dx + 82, dy_ + 24, 15))):
        b = P.at(kx, ky, 10)
        B.cyl((b[0], b[1], b[2] + 1.5 * P.s), (kr + 4) * P.s, 3 * P.s, M["steel_dark"], verts=32, bevel=0.8 * P.s)
        B.cyl((b[0], b[1], b[2] + 6 * P.s), kr * P.s, 9 * P.s, M["rubber"], verts=32, bevel=1.6 * P.s)
        ang = R(35 if k == 0 else -60)
        B.box((b[0] + math.sin(ang) * kr * 0.5 * P.s, b[1] + math.cos(ang) * kr * 0.5 * P.s, b[2] + 10.7 * P.s),
              (2.2 * P.s, kr * 0.9 * P.s, 0.8 * P.s), M["steel_light"], rot=(0, 0, -ang))
    # a brass rule along the top, between the heading and the legend, with its divisions
    tx, ty, tw, th = half(C["title"])
    rx0, rx1 = tx + tw + 24, x + w + 4
    P.box(rx0, ty + th / 2 - 7, rx1 - rx0, 14, 13, 4, brass, 1.2)
    steps = int((rx1 - rx0 - 12) // 8)
    for i in range(steps + 1):
        tall = 9 if i % 5 == 0 else 5
        P.box(rx0 + 6 + i * 8 - 0.5, ty + th / 2 + 7 - tall - 1, 1, tall, 13.2, 1, M["black"], 0)
    rivets(P, M["steel_light"], [(rx0 + 3.2, ty + th / 2 - 4), (rx1 - 3.2, ty + th / 2 - 4)], 13, 1.2)
    # the lower left: a plate of three switches beside the bar
    bx_, by_, bw_, bh_ = half(C["bar"])
    px0 = x - 4
    P.box(px0, by_ - 4, bx_ - 22 - px0, bh_ + 8, 13, 4, M["steel_dark"], 1.6)
    for i in range(3):
        sx = px0 + 24 + i * 40
        b = P.at(sx, by_ + bh_ / 2, 13)
        B.cyl((b[0], b[1], b[2] + 1.2 * P.s), 9 * P.s, 2.4 * P.s, brass, verts=24, bevel=0.6 * P.s)
        B.cyl((b[0], b[1] + (3 if i != 1 else -3) * P.s, b[2] + 6 * P.s), 3.2 * P.s, 10 * P.s, M["steel_light"],
              rot=(R(-18 if i != 1 else 18), 0, 0), verts=16, bevel=0.6 * P.s)
    rivets(P, M["steel_light"], [(px0 + 4, by_), (px0 + 4, by_ + bh_), (bx_ - 26, by_), (bx_ - 26, by_ + bh_)], 13, 1.2)
    P.camera()
    P.lights(3.0, 0.8)
    B.lamp(P.at(480, 250, 220), 55, pal("glow", 24), radius=1.5)
    return dict(width=1920, height=1080, samples=48)


# ---------------------------------------------------------------------------------------------
# What is under the glass, drawn


def _glass(P, np, gaussian_filter):
    """The dust under the glass, as colours 0 to 1 (rows x columns x 3) of the view's size."""
    _, _, W, H = places.CHART["view"]
    rng = np.random.RandomState(SEED)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u, v = xx / W, yy / H

    def col(name, step):
        first, count = P["ramps"][name]
        return np.array(P["colours"][first + max(0, min(count - 1, step))], dtype=np.float32) / 255.0

    def cloud(sigma):
        g = gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), sigma)
        return (g - g.min()) / (g.max() - g.min())

    # night: the dust ramp's dark end, a little lighter where the lane lies
    rgb = np.empty((H, W, 3), dtype=np.float32)
    rgb[:] = col("dust", 0) * 0.62
    # the dust lane across the Shoal, from the lower left to the upper right, with rifts in it
    billow = 0.52 * cloud(95) + 0.28 * cloud(42) + 0.14 * cloud(17) + 0.06 * cloud(6)
    billow = (billow - billow.min()) / (billow.max() - billow.min())
    mid = 0.86 - 0.62 * u + 0.07 * np.sin(u * 5.2 + 0.6)
    lane = np.exp(-((v - mid) / 0.21) ** 2)
    dense = np.clip((billow - 0.36) * 2.3, 0, 1) * (0.16 + 0.95 * lane)
    rift = np.clip((cloud(26) - 0.56) * 4.0, 0, 1) * lane
    dense *= 1.0 - 0.6 * rift
    rgb += dense[..., None] * col("dust", 6) * 0.62 * DUST_LIGHT
    rgb += (dense ** 2.4)[..., None] * col("dust", 10) * 0.42 * DUST_LIGHT
    rgb += (dense ** 5.0)[..., None] * col("dust", 13) * 0.25 * DUST_LIGHT
    # the cold bank the Ebb comes in from, at the left
    bank = np.clip(1.0 - u * 2.6, 0, 1) ** 1.6 * np.clip((cloud(70) - 0.3) * 2.0, 0, 1)
    rgb += bank[..., None] * col("ice", 5) * 0.34 * DUST_LIGHT
    # the far stars, a pixel each and faint, so that none is taken for a system
    far = np.zeros((H, W, 3), dtype=np.float32)
    tints = [col("ice", 14), col("vellid", 14), col("glow", 29), col("warden", 13), col("grey", 14)]
    for _ in range(FAR_STARS):
        sx, sy = rng.randint(0, W), rng.randint(0, H)
        far[sy, sx] += tints[rng.randint(len(tints))] * FAR_LIGHT * (0.16 + 0.6 * rng.random_sample() ** 3.0)
    rgb += far * (1.0 - 0.55 * dense[..., None])
    # the glass: darker towards its edges, and the rim's shadow along the top and the left
    edge = np.minimum(np.minimum(xx, W - 1 - xx), np.minimum(yy, H - 1 - yy))
    rgb *= (0.55 + 0.45 * np.clip(edge / 26.0, 0, 1) ** 0.6)[..., None]
    rgb *= (1.0 - 0.22 * ((u - 0.5) ** 2 + (v - 0.5) ** 2) * 2.0)[..., None]
    shade = np.clip(1.0 - np.minimum(yy / 18.0, xx / 18.0), 0, 1)
    rgb *= (1.0 - 0.5 * shade)[..., None]
    return np.clip(rgb, 0, 1)


def _ball(np, colour, radius):
    """A sun's ball as the game draws one (`ball_at` of games/common/screens/star_map_dots.cpp): a square of
    colours 0 to 1 and which of its places are on the ball."""
    axis = (np.arange(2 * radius) + 0.5) / radius - 1
    x, y = np.meshgrid(axis, axis)
    off = x * x + y * y
    lit = np.maximum(0, x * -0.42 + y * -0.5 + np.sqrt(np.clip(1 - off, 0, 1)) * 0.757)
    shine = (0.6 * lit ** 14)[..., None]
    base = np.array(colour, dtype=np.float32) / 255.0
    return np.minimum(1, base * (0.34 + 0.76 * lit)[..., None]) * (1 - shine) + shine, off <= 1


def _legend(idx, P, game, np, font, Q):
    """The legend's card, written into its well: each people, and UNHELD, with the balls of the suns it
    holds as a game begins, in the game's own words and its body font."""
    x0, y0, w, h = places.CHART["legend"]

    def read(*path):
        with open(os.path.join(game, *path), encoding="utf-8") as f:
            return json.load(f)

    words = read("content", "screen_words.json")
    look = read("content", "star_map.json")["systems"]
    suns = [(s.get("species"), look[s["name"].lower()]["colour"]) for s in read("clusters", "1.json")["systems"]]
    owners = [(2 + i, name) for i, name in enumerate(words["species_names"])] + [(None, UNHELD)]
    body = font.Font(os.path.join(game, "fonts"), "body", 1)

    def entry(name, step):
        first, count = P["ramps"][name]
        return first + max(0, min(count - 1, step))

    card = idx[y0:y0 + h, x0:x0 + w]
    card[:] = entry("dust", 0)
    card[6:8, 8:w - 8] = card[h - 8:h - 6, 8:w - 8] = entry("glow", 14)
    card[6:h - 6, 8:10] = card[6:h - 6, w - 10:w - 8] = entry("glow", 14)
    radius, apart, row = 16, 44, (h - 28) // len(owners)
    for i, (holder, name) in enumerate(owners):
        middle = 14 + i * row + row // 2
        held = [colour for species, colour in suns if species == holder]
        assert 1 <= len(held) <= 2, "the card has room for two suns to a people"
        for k, colour in enumerate(held):
            ball, on = _ball(np, colour, radius)
            left = 28 + k * apart
            card[middle - radius:middle + radius, left:left + 2 * radius][on] = Q.quantise(ball, dither=0.0, p=P)[on]
        body.draw(card, 28 + 2 * apart + 16, middle - body.line // 2, name, entry("ice", 13))


def _draw(idx, P, game):
    """Draws what is under the glass, the legend, the plain wells and the dial's face on the table (in place)."""
    import numpy as np
    from scipy.ndimage import gaussian_filter

    import chart_dial
    import font
    import quantise as Q

    C = places.CHART
    x, y, w, h = C["view"]
    # (in the dust's and the cold's own colours: dim dust would else come out grey)
    idx[y:y + h, x:x + w] = Q.quantise(_glass(P, np, gaussian_filter), Q.entries(P, only=("dust", "ice")), dither=0.03, p=P)
    for wx, wy, ww, wh in (C["title"], C["bar"], C["help"], *C["fuel"]):
        idx[wy:wy + wh, wx:wx + ww] = P["ramps"]["grey"][0]
    _legend(idx, P, game, np, font, Q)
    chart_dial.paint_face(idx)   # (the navigator's dial's face, clean: the day's needle is chart_dial.png's)


def picture(src, game):
    """pictures/chart_table.png from the render: the glass, the legend, the plain wells."""
    import quantise as Q

    P = Q.pal()
    rgba = Q.read_rgba(os.path.join(src, "chart_table.png"), (1920, 1080))
    idx = Q.quantise(rgba[..., :3], dither=0.03, p=P)
    _draw(idx, P, game)
    Q.write_indexed(os.path.join(game, "pictures", "chart_table.png"), idx, P, clear=False)


def main(game, check):
    """Draws the glass and the legend again on the picture that is there: the table round them is as rendered."""
    import numpy as np

    import quantise as Q

    path = os.path.join(game, "pictures", "chart_table.png")
    P = Q.pal()
    there = Q.read_indexed(path)
    idx = np.array(there)
    _draw(idx, P, game)
    if check:
        ok = np.array_equal(idx, there)
        print("the star chart's picture is %s" % ("as written" if ok else "not what chart_table.py writes"))
        return 0 if ok else 1
    Q.write_indexed(path, idx, P, clear=False)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], "--check" in sys.argv[2:]))
