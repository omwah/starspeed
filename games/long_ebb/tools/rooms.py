"""Builds and renders the game's rooms and backdrops in Blender, all in code.

    blender --background --factory-startup --python tools/rooms.py -- <name|all> <out dir> [--quick N]

Each room is written as <out dir>/<name>.png (colour, with alpha where the room is clear); the
terrains also as <name>.shimmer.png (where their cycled colours go) and the speakers as
<name>.<frame>.png. tools/pictures.py turns these into the game's indexed pictures.
The panels (cockpit, hornet_panel, trade_back, room_back, frame) are reliefs seen square on, laid
out in the units of the screens they lie under, so the wells are where the layouts put things.
"""
import math
import os
import random
import sys

sys.dont_write_bytecode = True

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blend as B  # noqa: E402
from blend import pal  # noqa: E402
import places  # noqa: E402

R = math.radians


def common_mats():
    return {
        "paint": B.mat("paint", pal("paint", 8), 0.55, 0.0, wear=pal("steel", 6), wscale=5.0, wamount=0.56, bump=0.25,
                       bscale=40, grain=0.35),
        "paint_dark": B.mat("paint_dark", pal("paint", 5), 0.6, wear=pal("steel", 4), wscale=7.0, wamount=0.55,
                            bump=0.2, grain=0.3),
        "steel": B.mat("steel", pal("steel", 9), 0.45, 0.45, bump=0.12, bscale=60, grain=0.25),
        "steel_dark": B.mat("steel_dark", pal("steel", 6), 0.55, 0.35, bump=0.15, bscale=50, grain=0.3),
        "steel_light": B.mat("steel_light", pal("steel", 12), 0.35, 0.5, grain=0.15),
        "black": B.mat("black", (8, 9, 12), 0.8),
        "rubber": B.mat("rubber", pal("grey", 3), 0.9, bump=0.3, bscale=80),
        "brass": B.mat("brass", pal("glow", 19), 0.4, 0.6, grain=0.2),
        "stripe": B.mat("stripe", pal("mark", 0), 0.6, wear=pal("grey", 2), wscale=9.0, wamount=0.6),
    }


def rivets(P, m, pts, z, r=2.2):
    for x, y in pts:
        P.stud(x, y, z, r, m)


def stripes(P, x, y, w, h, z, m_a, m_b, step=8):
    """A hazard band: slanted bars over a dark plate."""
    P.box(x, y, w, h, z, 2, m_b, 0.3)
    n = int(w // step)
    for i in range(n):
        if i % 2 == 0:
            cx, cy, _ = P.at(x + i * step + step / 2, y + h / 2)
            B.box((cx, cy, (z + 0.3) * P.s), (step * 0.55 * P.s, h * 1.25 * P.s, 0.6 * P.s), m_a, rot=(0, 0, R(-35)))


# ---------------------------------------------------------------------------------------------
# The panels


def cockpit():
    L = places.COCKPIT
    P = B.Panel(960, 540)
    M = common_mats()
    slab = P.box(0, 0, 960, 540, 10, 20, M["paint"], 2.0, name="frame")
    x, y, w, h = L["window"]
    P.well(slab, x, y, w, h, 10, 40)
    for key in ("message", "hull_bar", "display", "radar", "meter", "crosses", "slider", "fuel", "pieces"):
        wx, wy, ww, wh = L[key]
        P.well(slab, wx - 2, wy - 2, ww + 4, wh + 4, 10, 9 if key in ("display", "radar") else 5)
        P.box(wx - 3, wy - 3, ww + 6, wh + 6, 2, 3, M["black"], 0)
    P.box(x - 20, y - 20, w + 40, h + 40, -8, 4, M["black"], 0)
    # the sill of the window and its two struts
    for bx, by, bw, bh in ((x - 8, y - 6, w + 16, 6), (x - 8, y + h, w + 16, 7), (x - 8, y - 6, 8, h + 12),
                           (x + w, y - 6, 8, h + 12)):
        P.box(bx, by, bw, bh, 15, 6, M["steel"], 1.5)
    for sx in (29, 931):
        P.bar(sx, -10, sx, 346, 13, 15, M["steel_dark"])
        for cy_ in (40, 180, 318):
            a = P.at(sx, cy_, 13)
            B.cyl(a, 18 * P.s, 16 * P.s, M["brass"], rot=(R(90), 0, 0), verts=24)
    rivets(P, M["steel_light"], [(x + i * 52 + 26, 349) for i in range(16)], 10)
    rivets(P, M["steel_light"], [(12, 372 + i * 40) for i in range(5)] + [(948, 372 + i * 40) for i in range(1)], 10)
    # bezels round the two screens
    for key in ("display", "radar"):
        wx, wy, ww, wh = L[key]
        bz = P.box(wx - 12, wy - 10, ww + 24, wh + 20, 15, 8, M["steel"], 2.0)
        P.well(bz, wx - 2, wy - 2, ww + 4, wh + 4, 15, 12)
        rivets(P, M["brass"], [(wx - 7, wy - 5), (wx + ww + 7, wy - 5), (wx - 7, wy + wh + 5), (wx + ww + 7, wy + wh + 5)],
               15, 1.8)
    # the middle console between them, the hull bar's lip, the crosses' tray
    P.box(412, 400, 136, 82, 13, 5, M["steel_dark"], 2.0)
    for i in range(5):
        P.box(424, 410 + i * 14, 112, 5, 14, 3, M["rubber"], 0.8)
    wx, wy, ww, wh = L["crosses"]
    tray = P.box(wx - 10, wy - 6, ww + 20, wh + 12, 14, 6, M["steel"], 1.5)
    P.well(tray, wx - 2, wy - 2, ww + 4, wh + 4, 14, 10)
    # the left pillar (throttle and tank) and the right (lance light and the pieces' rack)
    for key, mm in (("slider", "steel"), ("fuel", "steel"), ("meter", "brass"), ("pieces", "steel_dark")):
        wx, wy, ww, wh = L[key]
        bz = P.box(wx - 7, wy - 7, ww + 14, wh + 14, 14, 6, M[mm], 1.5)
        P.well(bz, wx - 2, wy - 2, ww + 4, wh + 4, 14, 10)
    stripes(P, 100, 388, 72, 12, 10.5, M["stripe"], M["black"])
    stripes(P, 788, 388, 72, 12, 10.5, M["stripe"], M["black"])
    # knobs, a grille and cables
    for kx, ky, kr in ((122, 430, 13), (160, 430, 13), (122, 474, 13), (160, 474, 13), (720, 470, 17), (770, 470, 17)):
        a = P.at(kx, ky, 15)
        B.cyl(a, kr * P.s, 10 * P.s, M["rubber"], verts=24, bevel=1.5 * P.s)
        B.box((a[0], a[1] + kr * 0.45 * P.s, a[2] + 5.2 * P.s), (2.5 * P.s, kr * 0.9 * P.s, 1.0 * P.s), M["steel_light"])
    g = P.box(700, 404, 150, 40, 12, 4, M["steel_dark"], 1.5)
    for i in range(11):
        P.well(g, 708 + i * 12.6, 409, 6, 30, 12, 6)
    for i in range(9):
        P.box(200 + i * 9, 500, 5, 26, 12, 3, M["rubber"], 1.0)
    P.box(690, 496, 170, 30, 12.5, 3, M["paint_dark"], 1.5)
    rivets(P, M["steel_light"], [(696, 502), (854, 502), (696, 520), (854, 520)], 12.5, 1.6)
    for i, off in enumerate((0, 9, 18)):
        pts = [P.at(96 + off, 545, 12), P.at(100 + off, 520, 15), P.at(196, 512 + off * 0.4, 14), P.at(204, 512 + off * 0.4, 12)]
        B.tube(pts, 3.2 * P.s, M["rubber"] if i != 1 else M["brass"])
    P.camera()
    P.lights(3.2, 0.8)
    B.lamp(P.at(480, 430, 160), 30, pal("signal", 12), radius=1.0)
    return dict(width=1920, height=1080, samples=48)


def hornet_panel():
    L = places.HORNET
    P = B.Panel(960, 540)
    M = common_mats()
    slab = P.box(0, 0, 960, 540, 10, 20, M["steel_dark"], 2.0)
    P.well(slab, 0, 0, 960, L["view_h"], 10, 40)
    P.box(-10, -10, 980, L["view_h"] + 20, -8, 4, M["black"], 0)
    P.box(-10, L["view_h"], 980, 8, 15, 6, M["paint"], 1.5)
    for key in ("radar", "gauges", "system_name"):
        wx, wy, ww, wh = L[key]
        P.well(slab, wx - 2, wy - 2, ww + 4, wh + 4, 10, 8)
        P.box(wx - 3, wy - 3, ww + 6, wh + 6, 3, 3, M["black"], 0)
        bz = P.box(wx - 10, wy - 10, ww + 20, wh + 20, 15, 7, M["paint"] if key != "system_name" else M["steel"], 2.0)
        P.well(bz, wx - 2, wy - 2, ww + 4, wh + 4, 15, 12)
    # a small craft's panel: ribs, a yoke plate, two hand grips
    for i in range(14):
        P.box(40 + i * 66, 346, 40, 10, 12, 3, M["rubber"], 1.0)
    for gx in (60, 860):
        P.box(gx, 400, 40, 120, 16, 8, M["rubber"], 6.0)
        P.box(gx + 8, 420, 24, 14, 18, 4, M["brass"], 2.0)
    wx, wy, ww, wh = L["radar"]
    rivets(P, M["brass"], [(wx - 5, wy - 5), (wx + ww + 5, wy - 5), (wx - 5, wy + wh + 5), (wx + ww + 5, wy + wh + 5)], 15, 1.8)
    stripes(P, 330, 380, 300, 10, 10.5, M["stripe"], M["black"], 10)
    stripes(P, 330, 522, 300, 10, 10.5, M["stripe"], M["black"], 10)
    for kx in (580, 615, 650):
        a = P.at(kx, 440, 14)
        B.cyl(a, 11 * P.s, 8 * P.s, M["steel_light"], verts=24, bevel=1.5 * P.s)
        a = P.at(kx, 480, 12)
        B.ball(a, 6 * P.s, B.glow("lamp%d" % kx, pal("go", 5), 3.0))
    P.camera()
    P.lights(3.0, 0.8)
    return dict(width=1920, height=1080, samples=48)


def trade_back():
    L = places.TRADE
    P = B.Panel(960, 540)
    M = common_mats()
    deck = B.mat("deck", pal("steel", 5), 0.7, 0.2, bump=0.3, bscale=25, grain=0.4)
    crate = B.mat("crate", pal("paint", 6), 0.7, wear=pal("paint", 3), wscale=4, wamount=0.5, bump=0.3, grain=0.4)
    slab = P.box(0, 0, 960, 540, 0, 10, deck, 0)
    # deck seams
    for i in range(1, 12):
        P.box(i * 80 - 1, 0, 2, 540, 0.2, 1, M["black"], 0)
    # the two docks: raised platforms with a sunk bed where the lists are written
    for key in ("left_list", "right_list"):
        x, y, w, h = L[key]
        dock = P.box(x - 22, y - 26, w + 44, h + 58, 12, 12, M["paint"], 2.5)
        P.well(dock, x - 6, y - 6, w + 12, h + 12, 12, 9)
        P.box(x - 7, y - 7, w + 14, h + 14, 4.5, 2, M["black"], 0)
        rivets(P, M["steel_light"], [(x - 14 + i * (w + 28) / 6, y - 16) for i in range(7)], 12)
        rivets(P, M["steel_light"], [(x - 14 + i * (w + 28) / 6, y + h + 22) for i in range(7)], 12)
        # bollards and crates on the dock's outer edge
        ox = x - 34 if key == "left_list" else x + w + 34
        for by in (y + 20, y + h / 2, y + h - 20):
            a = P.at(ox, by, 6)
            B.cyl(a, 9 * P.s, 14 * P.s, M["steel"], verts=20, bevel=1.5 * P.s)
        stripes(P, x - 22, y + h + 34, w + 44, 9, 0.5, M["stripe"], M["black"], 9)
    # the scale: a post, a beam, two chains each side, two pans (offer and request)
    px = L["table_line_x"]
    P.box(px - 4, 78, 8, 330, 14, 14, M["steel"], 3.0)
    a = P.at(px, 92, 20)
    B.cyl(a, 20 * P.s, 12 * P.s, M["brass"], verts=32, bevel=2 * P.s)
    B.cyl((a[0], a[1], a[2] + 5 * P.s), 7 * P.s, 8 * P.s, M["steel_dark"], verts=20, bevel=1 * P.s)
    P.box(px - 152, 86, 304, 12, 19, 6, M["brass"], 2.5)
    for key in ("offer", "request"):
        x, y, w, h = L[key]
        for cx_ in (x + 12, x + w - 12):
            P.bar(cx_, 96, cx_, y - 4, 16, 1.6, M["steel_light"])
            for ly in range(100, int(y) - 4, 7):
                a = P.at(cx_, ly, 16)
                B.torus(a, 2.6 * P.s, 0.9 * P.s, M["steel_light"], rot=(R(90), 0, R(90) if (ly // 7) % 2 else 0))
        pan = P.box(x - 4, y - 6, w + 8, h + 12, 13, 8, M["brass"], 3.0)
        P.well(pan, x - 2, y - 2, w + 4, h + 4, 13, 7)
        P.box(x - 3, y - 3, w + 6, h + 6, 7, 2, M["black"], 0)
    # the value bar: the scale's own dial, under the pans
    x, y, w, h = L["value_bar"]
    dial = P.box(x - 14, y - 12, w + 28, h + 26, 16, 8, M["steel"], 2.5)
    P.well(dial, x - 2, y - 4, w + 4, h + 8, 16, 6)
    P.box(x - 3, y - 5, w + 6, h + 10, 11, 2, M["black"], 0)
    for i in range(L["marker_places"]):
        P.box(x + 6 + i * L["marker_step"] + 9, y + h + 6, 2, 5, 16.3, 1, M["brass"], 0)
    # the shelf of buttons and the caption's strip
    x, y, w, h = L["button_shelf"]
    shelf = P.box(x, y, w, h, 10, 10, M["steel_dark"], 2.5)
    for bx, by, bw, bh in L["buttons"]:
        P.well(shelf, bx - 3, by - 3, bw + 6, bh + 6, 10, 5)
    x, y, w, h = L["caption"]
    cap = P.box(x - 10, y - 5, w + 20, h + 10, 8, 8, M["paint_dark"], 2.0)
    P.well(cap, x, y, w, h, 8, 5)
    P.box(x - 1, y - 1, w + 2, h + 2, 3.5, 1, M["black"], 0)
    x, y, w, h = L["title"]
    ttl = P.box(x - 12, y - 6, w + 24, h + 12, 9, 9, M["paint_dark"], 2.0)
    P.well(ttl, x, y, w, h, 9, 6)
    P.box(x - 1, y - 1, w + 2, h + 2, 3.5, 1, M["black"], 0)
    P.camera()
    P.lights(3.0, 0.8)
    B.lamp(P.at(480, 250, 200), 60, pal("glow", 22), radius=1.5)
    return dict(width=1920, height=1080, samples=48)


def room_back():
    L = places.ROOM
    P = B.Panel(960, 540)
    M = common_mats()
    hull = B.mat("hull", pal("steel", 5), 0.65, 0.2, bump=0.3, bscale=30, grain=0.4)
    floor = P.box(0, 0, 960, 540, 0, 10, hull, 0)
    # the spine: a long girder with cross ribs, seen from above
    P.box(14, 46, 870, 20, 16, 16, M["steel"], 3.0)
    P.box(14, 418, 870, 14, 14, 14, M["steel"], 3.0)
    bay_mats = [M["paint"], M["paint_dark"], M["paint"], M["paint_dark"], M["paint"]]
    for i, (x, y, w, h) in enumerate(L["zones"]):
        bay = P.box(x + 4, y + 8, w - 8, h - 14, 10, 10, bay_mats[i], 3.0)
        P.well(bay, x + 14, y + 22, w - 28, h - 44, 10, 6)
        P.box(x + 13, y + 21, w - 26, h - 42, 4.5, 2, M["steel_dark"], 0)
        P.box(x - 3, 40, 6, 396, 18, 18, M["steel_dark"], 2.0)
        for sx, sy in L["sockets"][i]:
            sock = P.box(sx - 3, sy - 3, 46, 46, 8.5, 5, M["steel"], 1.5)
            P.well(sock, sx, sy, 40, 40, 8.5, 5)
            P.box(sx - 1, sy - 1, 42, 42, 4.6, 1, M["black"], 0)
        # bus bars from each socket row to the spine
        for sy in sorted(set(s[1] for s in L["sockets"][i])):
            P.bar(x + 22, sy + 20, x + w - 22, sy + 20, 5.5, 2.0, M["brass"])
        last = max(s[1] for s in L["sockets"][i]) + 40
        if last < y + h - 80:
            stripes(P, x + 30, last + 24, w - 60, 10, 5, M["stripe"], M["black"], 9)
            for k in range(3):
                a = P.at(x + 45 + k * 40, min(last + 80, y + h - 50), 5)
                B.cyl(a, 12 * P.s, 6 * P.s, M["rubber"], verts=24, bevel=1.5 * P.s)
    x, y, w, h = L["zones"][4]
    P.box(x + w - 3, 40, 6, 396, 18, 18, M["steel_dark"], 2.0)
    # eight lights along the top of the spine: sockets for them
    for lx, ly in L["lights"]:
        a = P.at(lx + 8, ly + 8, 16)
        B.cyl(a, 11 * P.s, 4 * P.s, M["brass"], verts=24, bevel=1 * P.s)
        B.cyl((a[0], a[1], a[2] + 1 * P.s), 8 * P.s, 4 * P.s, M["black"], verts=24)
    # the spares rack down the right edge
    x, y, w, h = L["spares"]
    rack = P.box(x - 8, y - 10, w + 16, h + 20, 13, 13, M["steel"], 2.5)
    for cx_, cy_ in L["spare_cells"]:
        P.well(rack, cx_, cy_, 40, 32, 13, 7)
        P.box(cx_ - 1, cy_ - 1, 42, 34, 6.5, 1, M["black"], 0)
    # the name plate and the listing's bed
    x, y, w, h = L["text_bed"]
    bed = P.box(x - 8, y - 6, w + 16, h + 12, 9, 9, M["steel_dark"], 2.5)
    P.well(bed, x, y, w, h, 9, 6)
    P.box(x - 1, y - 1, w + 2, h + 2, 3.5, 1, M["black"], 0)
    for i in range(7):
        pts = [P.at(20 + i * 5, 545, 4), P.at(22 + i * 5, 470 - i * 3, 6), P.at(8 + i * 2, 440, 5), P.at(-6, 436 - i * 3, 4)]
        B.tube(pts, 1.8 * P.s, M["rubber"] if i % 3 else M["brass"])
    P.camera()
    P.lights(3.0, 0.8)
    return dict(width=1920, height=1080, samples=48)


def frame():
    L = places.FRAME
    P = B.Panel(960, 540)
    M = common_mats()
    plate = B.mat("plate", pal("steel", 5), 0.65, 0.2, bump=0.3, bscale=22, grain=0.45)
    slab = P.box(0, 0, 960, 540, 6, 14, plate, 0)
    x, y, w, h = L["window"]
    rim = P.box(x - 26, y - 26, w + 52, h + 52, 16, 12, M["paint"], 3.0)
    P.well(rim, x - 8, y - 8, w + 16, h + 16, 16, 12)
    P.box(x - 9, y - 9, w + 18, h + 18, 5, 2, M["black"], 0)
    inner = P.box(x - 12, y - 12, w + 24, h + 24, 12, 8, M["steel"], 1.5)
    P.well(inner, x - 6, y - 6, w + 12, h + 12, 12, 12)
    pts = []
    for i in range(13):
        pts += [(x - 17 + i * (w + 34) / 12, y - 19), (x - 17 + i * (w + 34) / 12, y + h + 19)]
    for i in range(1, 8):
        pts += [(x - 19, y - 17 + i * (h + 34) / 8), (x + w + 19, y - 17 + i * (h + 34) / 8)]
    rivets(P, M["steel_light"], pts, 16, 2.0)
    # plates of the hull round it, a pipe run, two clamps
    for i in range(1, 6):
        P.box(i * 160 - 1, 0, 2, 540, 6.2, 1, M["black"], 0)
    P.box(0, 268, 960, 2, 6.2, 1, M["black"], 0)
    for py in (30, 508):
        P.bar(-10, py, 970, py, 10, 6, M["steel_dark"])
        for cx_ in (90, 330, 630, 870):
            P.box(cx_ - 8, py - 10, 16, 20, 14, 8, M["brass"], 2.0)
    for sx in (60, 900):
        stripes(P, sx - 36, 250, 72, 12, 6.5, M["stripe"], M["black"])
        stripes(P, sx - 36, 290, 72, 12, 6.5, M["stripe"], M["black"])
    P.camera()
    P.lights(2.8, 0.8)
    return dict(width=1920, height=1080, samples=48)


SCENES = {"cockpit": cockpit, "hornet_panel": hornet_panel, "trade_back": trade_back, "room_back": room_back,
          "frame": frame}

try:
    import views  # the scenes seen in perspective
    SCENES.update(views.SCENES)
except ImportError:
    pass


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    name, out = args[0], os.path.abspath(args[1])
    quick = int(args[args.index("--quick") + 1]) if "--quick" in args else 1
    names = list(SCENES) if name == "all" else name.split(",")
    for n in names:
        B.reset(seed=sum(n.encode()))
        made = SCENES[n]()
        if made.get("rendered"):
            made["rendered"](out, quick)
            continue
        B.render(os.path.join(out, n + ".png"), made["width"], made["height"], made["samples"], made.get("clear", False),
                 quick, made.get("border"))
        if made.get("shimmer"):
            B.render_shimmer(os.path.join(out, n + ".shimmer.png"), made["width"], made["height"], quick)


if __name__ == "__main__":
    main()
