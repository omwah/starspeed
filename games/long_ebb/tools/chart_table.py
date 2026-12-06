"""The star chart's picture: a navigator's table of brass and steel whose glass shows the Shoal as a map.

Two halves, both for the places of places.py (CHART):

  relief(B, pal, M, rivets)   builds the table in Blender (rooms.py calls it and renders chart_table.png)
  picture(src, game)          draws the map under the glass and the legend's card on that render, and
                              writes pictures/chart_table.png on the shared palette (pictures.py calls it)

The map is drawn from the game's own files: the seven systems where the chart's view shows them
(places.chart_point, the program's own sums), each a star in its holder's colour ringed for what it is (a
home twice, a colony once, an empty place with a broken ring); dust across the cluster, a grid of ten
units with every fifth line marked, range rings about the home system, the lines of the constellation
inked by hand, a compass and a scale. The game writes the systems' names, its marks, the heading, the
bar, the fuel and the help over it, so the wells for those are left plain. The navigator's dial under the fuel
is rendered with a needle fixed at one place; `picture` paints a clean face over it (chart_dial.py), and the
game lays the needle of the day over that. Everything is made from
numbers here; the same run gives the same picture.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import places

SEED = 1620
# The lines of the constellation, by the systems' names: a loop about the home system and a tail.
LINKS = (("Lectern", "Margin"), ("Margin", "Harbour"), ("Harbour", "Lowwater"), ("Lowwater", "Shepherd"),
         ("Shepherd", "Slag"), ("Slag", "Anvil"), ("Anvil", "Harbour"))
RINGS = (25, 50, 75, 100)  # the range rings' radii, in the cluster's units
# A holder's star: the ramp of its halo, the ramp of its ring, and its legend's place among the owners.
HOLDERS = {2: ("vellid", "dust", "vellid"), 3: ("orrow", "orrow", "orrow"), 4: ("signal", "sesh", "signal"),
           5: ("glow", "glow", "glow"), None: ("ice", "ice", "ice")}
# A kind of place: the star's core and halo radii, and its rings (radius, dashed).
KINDS = {"home": (8.5, 24.0, ((21, False), (27, False))), "colony": (6.5, 17.0, ((22, False),)),
         "empty": (5.5, 13.0, ((22, True),))}


def tone(ramp_name, step):
    """A step of a holder's ramp, counted as in a ramp of 16: the 32 shades of `glow` are gold only in
    their upper half, so its steps start there."""
    return step + 14 if ramp_name == "glow" else step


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
# The map, drawn


def systems(game):
    """The cluster's systems: name, where the view shows it, who holds it and what it is."""
    with open(os.path.join(game, "clusters", "1.json")) as f:
        cluster = json.load(f)["systems"]
    return [{"name": s["name"], "at": places.chart_point(*s["position"]), "holder": s.get("species"),
             "kind": s["kind"], "position": s["position"]} for s in cluster]


def _field(P, game, np, gaussian_filter, Image, ImageDraw, font, shade=1.0):
    """The map under the glass, as colours 0 to 1 (rows x columns x 3) of the view's size. With `shade` below
    one every star is drawn that much dimmer (its halo, rays, core and rings; the rest as it was)."""
    C = places.CHART
    _, _, W, H = C["view"]
    rng = np.random.RandomState(SEED)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    u, v = xx / W, yy / H

    def col(name, step):
        first, count = P["ramps"][name]
        return np.array(P["colours"][first + max(0, min(count - 1, step))], dtype=np.float32) / 255.0

    def cloud(sigma):
        g = gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), sigma)
        return (g - g.min()) / (g.max() - g.min())

    def place(x, y):  # the cluster's flat to the view's pixels (floats; the systems' own are whole)
        ox, oy = places.chart_point(0, 0, C["eye"]["at"][2])
        px, py = places.chart_point(1000, 1000, C["eye"]["at"][2])
        return ox + x * (px - ox) / 1000.0, oy + y * (py - oy) / 1000.0

    stars = systems(game)
    at = {s["name"]: s["at"] for s in stars}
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
    rgb += dense[..., None] * col("dust", 6) * 0.62
    rgb += (dense ** 2.4)[..., None] * col("dust", 10) * 0.42
    rgb += (dense ** 5.0)[..., None] * col("dust", 13) * 0.25
    # the cold bank the Ebb comes in from, at the left
    bank = np.clip(1.0 - u * 2.6, 0, 1) ** 1.6 * np.clip((cloud(70) - 0.3) * 2.0, 0, 1)
    rgb += bank[..., None] * col("ice", 5) * 0.34
    # the far stars: many faint, a few bright, tinted
    far = np.zeros((H, W, 3), dtype=np.float32)
    tints = [col("ice", 14), col("vellid", 14), col("glow", 29), col("warden", 13), col("grey", 14)]
    for _ in range(1300):
        sx, sy = rng.randint(0, W), rng.randint(0, H)
        far[sy, sx] += tints[rng.randint(len(tints))] * (0.16 + 0.6 * rng.random_sample() ** 3.0)
    big = np.zeros((H, W, 3), dtype=np.float32)
    for _ in range(46):
        sx, sy = rng.randint(4, W - 4), rng.randint(4, H - 4)
        big[sy, sx] += tints[rng.randint(len(tints))] * (2.2 + 3.0 * rng.random_sample())
    rgb += far * (1.0 - 0.55 * dense[..., None])
    rgb += np.stack([gaussian_filter(big[..., c], 1.05) for c in range(3)], axis=-1)

    # the inked layers, drawn large and reduced
    K = 3

    def layer():
        im = Image.new("L", (W * K, H * K), 0)
        return im, ImageDraw.Draw(im)

    def down(im):
        return np.asarray(im, dtype=np.float32).reshape(H, K, W, K).mean(axis=(1, 3)) / 255.0

    def ink(mask, colour, strength):
        a = np.clip(mask * strength, 0, 1)[..., None]
        rgb[:] = rgb * (1 - a) + colour * a

    def line(d, pts, width, fill=255):
        d.line([(x * K, y * K) for x, y in pts], fill=fill, width=max(1, int(round(width * K))), joint="curve")

    # the grid: a line every ten units, every fifth one marked and numbered
    minor, dm = layer()
    major, dj = layer()
    small = dict(font.faces()["body"][1])

    def numeral(text, x, y, k=0.5):
        """Small figures inked at x, y (their middle)."""
        m = font.lettering(text, small, k)
        h, w = m.shape
        x0, y0 = int(round(x - w / 2)), int(round(y - h / 2))
        if x0 < 0 or y0 < 0 or x0 + w > W or y0 + h > H:
            return
        figures[y0:y0 + h, x0:x0 + w] = np.maximum(figures[y0:y0 + h, x0:x0 + w], m)

    figures = np.zeros((H, W), dtype=np.float32)
    x_lo, y_lo = place(0, 0)
    step_x, step_y = place(10, 10)[0] - x_lo, place(10, 10)[1] - y_lo
    for n in range(-10, 60):
        gx = x_lo + n * step_x
        if 0 <= gx < W:
            line(dj if n % 5 == 0 else dm, [(gx, 0), (gx, H)], 1.0)
            for edge, tall in ((0, 1), (H, -1)):  # (the glass's graduated edges)
                line(dj, [(gx, edge), (gx, edge + tall * (14 if n % 5 == 0 else 7))], 1.4)
            if n % 5 == 0 and 40 < gx < W - 40:
                numeral(str(n * 10), gx + 22, 26)
        gy = y_lo + n * step_y
        if 0 <= gy < H:
            line(dj if n % 5 == 0 else dm, [(0, gy), (W, gy)], 1.0)
            for edge, tall in ((0, 1), (W, -1)):
                line(dj, [(edge, gy), (edge + tall * (14 if n % 5 == 0 else 7), gy)], 1.4)
            if n % 5 == 0 and 40 < gy < H - 40:
                numeral(str(n * 10), 34, gy - 14)
    ink(down(minor), col("steel", 9), 0.20)
    ink(down(major), col("steel", 11), 0.42)

    # the range rings about the home system, dashed, each numbered at its right
    rings, dr = layer()
    home = next(s for s in stars if s["kind"] == "home" and s["holder"] == 5)
    hx, hy = home["position"][0], home["position"][1]
    for radius in RINGS:
        count = int(radius * 2.4)
        for i in range(count):
            if i % 2:
                continue
            arc = [place(hx + radius * math.cos(2 * math.pi * (i + t / 4.0) / count),
                         hy + radius * math.sin(2 * math.pi * (i + t / 4.0) / count)) for t in range(5)]
            line(dr, arc, 1.2)
        nx, ny = place(hx + radius * math.cos(-0.95), hy + radius * math.sin(-0.95))
        numeral(str(radius), nx + 20, ny - 4, 0.5)
    ink(down(rings), col("glow", 20), 0.5)
    ink(figures, col("steel", 13), 0.75)

    # the constellation, inked by hand: lines that waver a little and stop short of each star
    inked, di = layer()
    body = font.Font(os.path.join(game, "fonts"), "body", 1)
    rise = C["name_rise"]
    for a_name, b_name in LINKS:
        (x0, y0), (x1, y1) = at[a_name], at[b_name]
        length = math.hypot(x1 - x0, y1 - y0)
        nx, ny = -(y1 - y0) / length, (x1 - x0) / length
        # (a line stops 46 from a star's middle, and further off where it would cross the star's name)
        short = []
        for (sx, sy), (ux, uy), name in (((x0, y0), (x1 - x0, y1 - y0), a_name), ((x1, y1), (x0 - x1, y0 - y1), b_name)):
            clear = 46.0
            half_name = body.width(name) / 2.0 + 14
            while (abs(ux / length * clear) < half_name and
                   -rise - 10 < uy / length * clear < -rise + body.line + 6):
                clear += 4.0
            short.append(clear)
        n = max(8, int(length / 14))
        wob = gaussian_filter(rng.standard_normal(n + 1), 1.6) * 5.0
        pts = []
        for i in range(n + 1):
            t = (short[0] + (length - short[0] - short[1]) * i / n) / length
            ease = math.sin(math.pi * i / n)
            pts.append((x0 + (x1 - x0) * t + nx * wob[i] * ease, y0 + (y1 - y0) * t + ny * wob[i] * ease))
        line(di, pts, 1.7)
        for end in (pts[0], pts[-1]):  # (the pen's dot at each end)
            di.ellipse([(end[0] - 2.2) * K, (end[1] - 2.2) * K, (end[0] + 2.2) * K, (end[1] + 2.2) * K], fill=255)
    ink(gaussian_filter(down(inked), 0.5), col("vellid", 13), 0.62)

    # a compass in the lower right corner and a scale of thirty units beside it
    rose, dc = layer()
    cx, cy, rr = W - 118, H - 112, 58
    dc.ellipse([(cx - rr) * K, (cy - rr) * K, (cx + rr) * K, (cy + rr) * K], outline=255, width=int(1.4 * K))
    dc.ellipse([(cx - rr + 9) * K, (cy - rr + 9) * K, (cx + rr - 9) * K, (cy + rr - 9) * K], outline=150, width=K)
    for i in range(8):
        a = i * math.pi / 4
        reach = rr + 16 if i % 2 == 0 else rr - 14
        tip = (cx + math.sin(a) * reach, cy - math.cos(a) * reach)
        for side in (-1, 1):
            b = a + side * math.pi / 2
            foot = (cx + math.sin(b) * 7, cy - math.cos(b) * 7)
            dc.polygon([(cx * K, cy * K), (foot[0] * K, foot[1] * K), (tip[0] * K, tip[1] * K)],
                       fill=235 if (side == 1) == (i % 2 == 0) else 60, outline=255)
    for i in range(32):
        a = i * math.pi / 16
        r0 = rr - (9 if i % 4 == 0 else 5)
        line(dc, [(cx + math.sin(a) * r0, cy - math.cos(a) * r0), (cx + math.sin(a) * rr, cy - math.cos(a) * rr)], 1.0)
    sx0, sy0 = 980, H - 46
    for lo in range(0, 30, 10):
        x_a, x_b = sx0 + lo * step_x / 10.0, sx0 + (lo + 10) * step_x / 10.0
        if (lo // 10) % 2 == 0:
            dc.rectangle([x_a * K, (sy0 - 5) * K, x_b * K, (sy0 + 5) * K], fill=255)
        dc.rectangle([x_a * K, (sy0 - 5) * K, x_b * K, (sy0 + 5) * K - 1], outline=255, width=K)
    ink(down(rose), col("glow", 22), 0.6)
    scale_figures = np.zeros((H, W), dtype=np.float32)
    figures = scale_figures
    numeral("0", sx0, sy0 - 22, 0.55)
    numeral("30", sx0 + 3 * step_x, sy0 - 22, 0.55)
    ink(scale_figures, col("glow", 24), 0.8)

    # the seven systems: a halo in the holder's colour, a hot core, rays, and the rings of its kind
    marks, dk = {}, {}
    for s in stars:
        halo_ramp, ring_ramp, _ = HOLDERS.get(s["holder"], HOLDERS[None])
        core, halo, ringed = KINDS[s["kind"]]
        sx, sy = s["at"]
        r2 = (xx - sx) ** 2 + (yy - sy) ** 2
        r = np.sqrt(r2)
        dark = np.clip(1.0 - np.exp(-r2 / (2 * (halo * 1.9) ** 2)) * 0.55, 0, 1)
        rgb[:] = rgb * dark[..., None]  # (the dust and the grid fall back behind a star)
        glow = np.exp(-r2 / (2 * halo ** 2))
        rgb += glow[..., None] * col(halo_ramp, tone(halo_ramp, 8)) * (0.85 * shade)
        rgb += np.exp(-r2 / (2 * (halo * 0.45) ** 2))[..., None] * col(halo_ramp, tone(halo_ramp, 12)) * (0.9 * shade)
        reach = halo * (2.6 if s["kind"] == "home" else 1.9)
        ray = (np.exp(-np.abs(yy - sy) / 0.9) * np.exp(-np.abs(xx - sx) / reach) +
               np.exp(-np.abs(xx - sx) / 0.9) * np.exp(-np.abs(yy - sy) / reach))
        rgb += ray[..., None] * col(halo_ramp, tone(halo_ramp, 13)) * (0.8 * shade)
        disc = np.clip(core + 0.5 - r, 0, 1)
        rgb[:] = rgb * (1 - disc[..., None]) + col(halo_ramp, tone(halo_ramp, 15)) * shade * disc[..., None]
        hot = np.clip(core * 0.55 + 0.5 - r, 0, 1)
        rgb[:] = rgb * (1 - hot[..., None]) + np.array([1.0, 1.0, 0.97], dtype=np.float32) * shade * hot[..., None]
        if ring_ramp not in marks:
            marks[ring_ramp] = layer()
        d = marks[ring_ramp][1]
        for radius, dashed in ringed:
            if dashed:
                for i in range(0, 16, 2):
                    a0, a1 = 360.0 * i / 16 + 6, 360.0 * (i + 1) / 16 + 6
                    d.arc([(sx - radius) * K, (sy - radius) * K, (sx + radius) * K, (sy + radius) * K], a0, a1,
                          fill=255, width=int(1.5 * K))
            else:
                d.ellipse([(sx - radius) * K, (sy - radius) * K, (sx + radius) * K, (sy + radius) * K], outline=255,
                          width=int(1.5 * K))
    for ring_ramp, (im, _) in marks.items():
        ink(down(im), col(ring_ramp, tone(ring_ramp, 12)) * shade, 0.9)

    # the glass: darker towards its edges, and the rim's shadow along the top and the left
    edge = np.minimum(np.minimum(xx, W - 1 - xx), np.minimum(yy, H - 1 - yy))
    rgb *= (0.55 + 0.45 * np.clip(edge / 26.0, 0, 1) ** 0.6)[..., None]
    rgb *= (1.0 - 0.22 * ((u - 0.5) ** 2 + (v - 0.5) ** 2) * 2.0)[..., None]
    shade = np.clip(1.0 - np.minimum(yy / 18.0, xx / 18.0), 0, 1)
    rgb *= (1.0 - 0.5 * shade)[..., None]
    return np.clip(rgb, 0, 1)


def _legend(idx, P, game, np, font, Image, ImageDraw):
    """The legend's card, written into its well: the holders' stars and the three kinds of place, in the
    game's own words and its body font."""
    x0, y0, w, h = places.CHART["legend"]
    with open(os.path.join(game, "content", "screen_words.json")) as f:
        words = json.load(f)
    page = words["system_page"]
    owners = list(words["species_names"]) + [page["nobody"]]
    holders = (2, 3, 4, 5, None)
    kinds = ("home", "colony", "empty")
    body = font.Font(os.path.join(game, "fonts"), "body", 1)

    def entry(name, step):
        first, count = P["ramps"][name]
        return first + max(0, min(count - 1, step))

    card = idx[y0:y0 + h, x0:x0 + w]
    card[:] = entry("dust", 0)
    card[6:8, 8:w - 8] = card[h - 8:h - 6, 8:w - 8] = entry("glow", 14)
    card[6:h - 6, 8:10] = card[6:h - 6, w - 10:w - 8] = entry("glow", 14)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    row, top = 44, 22
    K = 4

    def rings(cx, cy, which, value):
        im = Image.new("L", (w * K, h * K), 0)
        d = ImageDraw.Draw(im)
        for radius, dashed in which:
            radius *= 0.62
            box = [(cx - radius) * K, (cy - radius) * K, (cx + radius) * K, (cy + radius) * K]
            if dashed:
                for i in range(0, 16, 2):
                    d.arc(box, 360.0 * i / 16 + 6, 360.0 * (i + 1) / 16 + 6, fill=255, width=int(1.5 * K))
            else:
                d.ellipse(box, outline=255, width=int(1.5 * K))
        m = np.asarray(im, dtype=np.float32).reshape(h, K, w, K).mean(axis=(1, 3)) / 255.0
        card[m > 0.45] = value

    for i, (holder, name) in enumerate(zip(holders, owners)):
        ramp_name = HOLDERS[holder][0]
        cx, cy = 44, top + i * row + 17
        r = np.hypot(xx - cx, yy - cy)
        card[(np.abs(yy - cy) < 1) & (np.abs(xx - cx) < 20)] = entry(ramp_name, tone(ramp_name, 9))
        card[(np.abs(xx - cx) < 1) & (np.abs(yy - cy) < 20)] = entry(ramp_name, tone(ramp_name, 9))
        for radius, step in ((13, 5), (10, 8), (7.5, 11), (5, 14)):
            card[r <= radius] = entry(ramp_name, tone(ramp_name, step))
        card[r <= 3] = entry("grey", 15)
        body.draw(card, 84, top + i * row, name, entry("ice", 13))
    rule = top + len(owners) * row + 4
    card[rule:rule + 2, 24:w - 24] = entry("glow", 14)
    for i, (kind, name) in enumerate(zip(kinds, page["kinds"])):
        cy = rule + 18 + i * row + 17
        rings(44, cy, KINDS[kind][2], entry("ice", 12))
        card[np.hypot(xx - 44, yy - cy) <= 3] = entry("ice", 14)
        body.draw(card, 84, rule + 18 + i * row, name, entry("ice", 13))
    assert rule + 18 + len(kinds) * row <= h - 8, "the legend's rows end inside its card"


# How much of its light a drowned system keeps on the chart (its name is the steady entry 26 beside the
# live names' 205: the same hue at 0.42 of the strength).
DIM = 0.42


def dim_picture(idx, P, game):
    """pictures/chart_table_dim.png: the picture `idx` with every star drawn dim by the same map code (the
    view's field again, with `shade`), the rest of the picture as it is. The game draws a square of it over a
    drowned system's place."""
    import numpy as np
    from PIL import Image, ImageDraw
    from scipy.ndimage import gaussian_filter

    import font
    import quantise as Q

    x, y, w, h = places.CHART["view"]
    dim = idx.copy()
    dim[y:y + h, x:x + w] = Q.quantise(_field(P, game, np, gaussian_filter, Image, ImageDraw, font, DIM),
                                       dither=0.03, p=P)
    Q.write_indexed(os.path.join(game, "pictures", "chart_table_dim.png"), dim, P, clear=False)


def picture(src, game):
    """pictures/chart_table.png from the render: the map under the glass, the legend, the plain wells; and
    pictures/chart_table_dim.png beside it (dim_picture)."""
    import numpy as np
    from PIL import Image, ImageDraw
    from scipy.ndimage import gaussian_filter

    import chart_dial
    import font
    import quantise as Q

    P = Q.pal()
    black = P["ramps"]["grey"][0]
    C = places.CHART
    rgba = Q.read_rgba(os.path.join(src, "chart_table.png"), (1920, 1080))
    idx = Q.quantise(rgba[..., :3], dither=0.03, p=P)
    x, y, w, h = C["view"]
    field = _field(P, game, np, gaussian_filter, Image, ImageDraw, font)
    idx[y:y + h, x:x + w] = Q.quantise(field, dither=0.03, p=P)
    for key in ("title", "bar", "help"):
        wx, wy, ww, wh = C[key]
        idx[wy:wy + wh, wx:wx + ww] = black
    for wx, wy, ww, wh in C["fuel"]:
        idx[wy:wy + wh, wx:wx + ww] = black
    _legend(idx, P, game, np, font, Image, ImageDraw)
    chart_dial.paint_face(idx)   # (the navigator's dial's face, clean: the day's needle is chart_dial.png's)
    Q.write_indexed(os.path.join(game, "pictures", "chart_table.png"), idx, P, clear=False)
    dim_picture(idx, P, game)


def main(game):
    """Writes only pictures/chart_table_dim.png, from the pictures/chart_table.png that is there."""
    import numpy as np
    from PIL import Image

    import quantise as Q

    P = Q.pal()
    idx = np.asarray(Image.open(os.path.join(game, "pictures", "chart_table.png")))
    dim_picture(idx, P, game)


if __name__ == "__main__":
    main(sys.argv[1])
