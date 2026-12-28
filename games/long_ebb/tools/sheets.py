"""Packs the game's sheets and writes where every piece is cut from.

    sheets.py <renders dir> <game dir>

From the icons and bodies Blender rendered (tools/icons.py) and from pieces drawn here, writes
<game dir>/pictures/{trade_sheet,room_parts,room_marks,talk_buttons,cockpit_sheet,stars_sheet,
planets_sheet}.png and pictures/sheets.cuts.json: each sheet's size and its cuts by name as
[x, y, width, height], the orders the layouts number them in, the panels' wells (tools/places.py)
and the palette entries the pieces were drawn with. Sheets for the screens laid out in 1920 x 1080
(trade, engine room, conversation) are in that screen's pixels; the others in 960 x 540 units.
Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy.ndimage import binary_dilation, binary_erosion

import broken_art
import held_art
import mind_art
import outline_art
import keepsake_art
import places
import quantise as Q
import unpictured_art

P = Q.pal()

ITEMS = ["spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "fore_screen", "aft_screen", "cell_stack",
         "star_compass", "range_eye", "gnat", "hornet", "maul", "scoop_pod", "hail_buoy", "plating", "seed_case",
         "fuel", "tide_chart", "keel_weld", "wake_line", "ballast_ice"]
NAMES = ["Spin coil", "Thrust bell", "Lance emitter", "Lance lens", "Fore screen", "Aft screen", "Cell stack",
         "Ebb clock", "Range eye", "Gnat", "Hornet", "Maul", "Scoop pod", "Hail buoy", "Plating", "Seed case",
         "Fuel", "Tide chart", "Keel weld", "Wake line", "Ballast ice"]
PARTS = ITEMS[:9]
# (The two minds, after these in rules/items.json, are mind_art.py's to lay.)
MOVING = ("spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "cell_stack")
SPARES = PARTS + ["plating"]
STARS = ["Harbour", "Margin", "Lectern", "Anvil", "Slag", "Shepherd", "Lowwater"]


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


class Sheet:
    def __init__(self, w, h):
        self.a = np.zeros((h, w), dtype=np.uint8)
        self.cuts = {}

    def put(self, name, x, y, piece):
        h, w = piece.shape
        assert y + h <= self.a.shape[0] and x + w <= self.a.shape[1], name
        assert not self.a[y:y + h, x:x + w].any(), "pieces overlap at " + name
        self.a[y:y + h, x:x + w] = piece
        self.cuts[name] = [x, y, w, h]

    def record(self):
        return {"size": [self.a.shape[1], self.a.shape[0]], "cuts": self.cuts}


def icon(src, name, w, h, folder="icons", dither=0.02):
    """A rendered thing reduced to fit w x h, clear around it."""
    side = min(w, h)
    rgba = Q.read_rgba(os.path.join(src, folder, name + ".png"), (side, side))
    idx = Q.quantise(rgba[..., :3], dither=dither, p=P)
    idx[rgba[..., 3] < 0.5] = 0
    out = np.zeros((h, w), dtype=np.uint8)
    out[(h - side) // 2:(h - side) // 2 + side, (w - side) // 2:(w - side) // 2 + side] = idx
    return out


def plate(w, h, name, face, edge=2, light=4, dark=4, flat=None, cut=3):
    """A raised plate: a face of one ramp, lit along its top and left, dark along its bottom and
    right, its corners cut. `flat` gives the face one entry instead of a soft fall of shades."""
    out = np.zeros((h, w), dtype=np.uint8)
    for y in range(h):
        out[y, :] = flat if flat is not None else ramp(name, face + (1 if y < h * 0.45 else 0) - (1 if y > h * 0.8 else 0))
    out[:edge, :] = ramp(name, face + light)
    out[:, :edge] = ramp(name, face + light - 1)
    out[h - edge:, :] = ramp(name, face - dark)
    out[:, w - edge:] = ramp(name, face - dark + 1)
    for i in range(cut):
        out[i, :cut - i] = 0
        out[i, w - cut + i:] = 0
        out[h - 1 - i, :cut - i] = 0
        out[h - 1 - i, w - cut + i:] = 0
    return out


def border(piece, value, inset=4, thick=2):
    h, w = piece.shape
    out = piece.copy()
    out[inset:inset + thick, inset:w - inset] = value
    out[h - inset - thick:h - inset, inset:w - inset] = value
    out[inset:h - inset, inset:inset + thick] = value
    out[inset:h - inset, w - inset - thick:w - inset] = value
    return out


def arrow(piece, up, value, size=None):
    h, w = piece.shape
    out = piece.copy()
    size = size or h // 3
    cx, cy = w // 2, h // 2
    for i in range(size):
        y = cy - size // 2 + (i if up else size - 1 - i)
        out[y, cx - i - 1:cx + i + 1] = value
    return out


def disc(size, name, lo, hi, off_x=-0.25, off_y=-0.3):
    """A small dome: brightest up and to the left of its middle."""
    y, x = np.mgrid[0:size, 0:size]
    c = (size - 1) / 2
    r = np.hypot(x - c, y - c) / (size / 2)
    d = np.hypot(x - c - off_x * size / 2, y - c - off_y * size / 2) / (size / 2)
    step = np.clip(np.round(hi - (hi - lo) * d / 1.3), 0, 15).astype(np.int32)
    out = (P["ramps"][name][0] + np.minimum(step, P["ramps"][name][1] - 1)).astype(np.uint8)
    out[r > 1.0] = 0
    return out


def ghost(mask):
    """The outline an empty socket shows: the part's shape, dark, with a brighter rim."""
    out = np.zeros(mask.shape, dtype=np.uint8)
    y, x = np.mgrid[0:mask.shape[0], 0:mask.shape[1]]
    inner = binary_erosion(mask, iterations=2)
    out[mask & ((x + y) % 4 == 0)] = ramp("steel", 3)
    out[mask & ~inner] = ramp("steel", 6)
    return out


def flash(size, name, cross):
    """A socket lit up (a bright rim that falls off inwards) or hit (the same with a cross)."""
    y, x = np.mgrid[0:size, 0:size]
    edge = np.minimum(np.minimum(x, y), np.minimum(size - 1 - x, size - 1 - y))
    out = np.zeros((size, size), dtype=np.uint8)
    for d in range(8):
        sel = edge == d
        if d >= 4:
            sel &= (x + y) % 2 == 0
        out[sel] = ramp(name, 7 - d // 2 if P["ramps"][name][1] == 8 else 14 - d)
    if cross:
        for t in range(-3, 4):
            sel = (np.abs(x - y - t) == 0) | (np.abs(x + y - (size - 1) - t) == 0)
            out[sel & (edge > 10)] = ramp(name, 6 - abs(t))
    return out


def scorch(size):
    """What a part leaves when it is knocked out: a burnt blot with hot cracks."""
    rng = np.random.default_rng(7)
    y, x = np.mgrid[0:size, 0:size]
    c = (size - 1) / 2
    ang = np.arctan2(y - c, x - c)
    edge = 0.62 + 0.12 * np.sin(ang * 5 + 1.0) + 0.08 * np.sin(ang * 9 + 2.0)
    r = np.hypot(x - c, y - c) / (size / 2)
    out = np.zeros((size, size), dtype=np.uint8)
    out[r < edge] = ramp("grey", 1)
    out[(r < edge) & (r > edge - 0.12)] = ramp("grey", 3)
    out[(r < edge * 0.8) & (rng.random((size, size)) < 0.12)] = ramp("grey", 2)
    for a in (0.4, 1.9, 3.3, 4.6, 5.5):
        for t in np.linspace(0.05, 0.55, 60):
            wob = a + 0.25 * np.sin(t * 14 + a)
            px, py = int(c + np.cos(wob) * t * size / 2), int(c + np.sin(wob) * t * size / 2)
            out[py, px] = ramp("stop", 5 - int(t * 6))
            out[py, px + 1] = ramp("stop", 3)
    return out


def seat(kind):
    """What a fitted part stands on in its socket, 80 x 80 and clear round it: the drive's `cradle`
    (a cast plate in a brass ring), the lance's `rack` (a saddle on two rails), the screens' `pad`
    (six-sided), the cell bank's `tray` (between two contacts) and the eyes' `gimbal` (a brass ring
    with its four marks). An empty socket shows none of it, only its well."""
    n = 80
    y, x = np.mgrid[0:n, 0:n]
    c = (n - 1) / 2
    r = np.hypot(x - c, y - c)
    lit = ((c - x) + (c - y)) / (2 * c)  # 1 at the top left, -1 at the bottom right
    out = np.zeros((n, n), dtype=np.uint8)

    def shade(mask, name, mid, spread):
        step = np.clip(np.round(mid + lit * spread), 0, P["ramps"][name][1] - 1).astype(np.int32)
        out[mask] = (P["ramps"][name][0] + step)[mask]

    if kind == "cradle":
        shade(r <= 34, "steel", 5, 1)
        out[(r > 24) & (r <= 25.5)] = ramp("steel", 2)
        shade((r > 33) & (r <= 37.5), "glow", 19, 5)
        for k in range(6):
            a = np.pi * (k + 0.5) / 3
            out[np.hypot(x - c - 29.5 * np.cos(a), y - c - 29.5 * np.sin(a)) <= 1.6] = ramp("steel", 12)
    elif kind == "gimbal":
        shade(r <= 31, "steel", 4, 1)
        shade((r > 30) & (r <= 37.5), "glow", 19, 5)
        out[(r > 30) & (r <= 37.5) & ((np.abs(x - c) < 1.5) | (np.abs(y - c) < 1.5))] = ramp("glow", 6)
        out[(r > 20.5) & (r <= 21.5)] = ramp("steel", 8)
    elif kind == "pad":
        # a six-sided pad, a corner up
        d = np.maximum(np.abs(x - c), np.abs(x - c) * 0.5 + np.abs(y - c) * 0.8660254)
        shade(d <= 34, "ice", 3, 1)
        shade((d > 30) & (d <= 34), "ice", 7, 3)
        out[(r > 24.5) & (r <= 26)] = ramp("signal", 6)
    elif kind == "rack":
        for top in (12, 63):
            for i, step in enumerate((12, 9, 6, 3)):
                out[top + i, 2:78] = ramp("steel", step)
        saddle = (x >= 6) & (x <= 73) & (y >= 21) & (y <= 58)
        shade(saddle, "steel", 5, 1)
        out[21:23, 6:74] = ramp("steel", 9)
        out[57:59, 6:74] = ramp("steel", 2)
        for x0 in (6, 67):
            shade(saddle & (x >= x0) & (x <= x0 + 6), "glow", 19, 4)
    elif kind == "tray":
        tray = (x >= 6) & (x <= 73) & (y >= 6) & (y <= 73)
        shade(tray, "grey", 4, 1)
        out[6:8, 6:74] = out[6:74, 6:8] = ramp("grey", 8)
        out[72:74, 6:74] = out[6:74, 72:74] = ramp("grey", 0)
        for x0 in (8, 66):
            shade(tray & (x >= x0) & (x <= x0 + 5) & (y >= 22) & (y <= 57), "glow", 19, 4)
    return out


SEATS = {"spin_coil": "cradle", "thrust_bell": "cradle", "lance_emitter": "rack", "lance_lens": "rack",
         "fore_screen": "pad", "aft_screen": "pad", "cell_stack": "tray", "star_compass": "gimbal",
         "range_eye": "gimbal"}


def seated(part, piece):
    """A part's picture on the seat of its kind of socket."""
    out = seat(SEATS[part])
    out[piece != 0] = piece[piece != 0]
    return out


def trade_sheet(src):
    s = Sheet(1024, 640)
    for i, name in enumerate(ITEMS):
        s.put(name, (i % 8) * 96, (i // 8) * 96, icon(src, name, 96, 96))
    base = plate(192, 72, "steel", 6)
    s.put("button", 0, 288, base)
    s.put("marked_button", 192, 288, border(plate(192, 72, "steel", 8), ramp("mark", 0)))
    s.put("blinked_button", 384, 288, border(plate(192, 72, "steel", 8), ramp("signal", 11)))
    small = plate(56, 40, "steel", 6)
    s.put("arrow_up", 576, 288, arrow(small, True, ramp("steel", 14)))
    s.put("arrow_down", 632, 288, arrow(small, False, ramp("steel", 14)))
    hot = plate(56, 40, "steel", 8)
    s.put("arrow_up_marked", 688, 288, arrow(border(hot, ramp("mark", 0), 2), True, ramp("mark", 0)))
    s.put("arrow_down_marked", 744, 288, arrow(border(hot, ramp("mark", 0), 2), False, ramp("mark", 0)))
    marker = np.zeros((40, 24), dtype=np.uint8)
    for y in range(40):
        half = 12 - max(0, y - 26) if y >= 26 else 12
        if y < 26:
            marker[y, 4:20] = ramp("glow", 20 - y // 4)
        else:
            marker[y, 12 - half + 4 + (y - 26) // 2:12 + half - 4 - (y - 26) // 2] = ramp("glow", 24)
    marker[0, 4:20] = ramp("glow", 28)
    s.put("marker", 808, 288, marker)
    bar = np.zeros((612, 16), dtype=np.uint8)
    bar[:, :] = ramp("steel", 3)
    bar[:, 0] = ramp("steel", 1)
    bar[:, 15] = ramp("steel", 6)
    bar[::12, 2:14] = ramp("steel", 5)
    s.put("bar", 1004, 0, bar)
    rec = s.record()
    rec["items"] = ITEMS
    rec["item_names"] = NAMES
    rec["blink_area"] = [4, 4, 184, 64]
    rec["bar_inside"] = [2, 2, 12, 608]
    return s, rec


def room_parts(src):
    s = Sheet(800, unpictured_art.HEIGHT)
    n = 0
    lists = {}
    board = {}
    for name in PARTS:
        states = ["still", "f0", "f1", "f2"] if name in MOVING else [None]
        for st in states:
            key = name if st is None else "%s.%s" % (name, st)
            s.put(key, (n % 10) * 80, (n // 10) * 80, seated(name, icon(src, key, 80, 80)))
            n += 1
        if name in MOVING:
            lists[name] = {"still": name + ".still", "frames": [name + ".f0", name + ".f1", name + ".f2"]}
        else:
            board[name] = name
    for i, name in enumerate(SPARES):
        s.put("spare." + name, i * 80, 240, icon(src, name, 80, 64))
    # the two minds, fitted and loose, where the third row has room (mind_art.py)
    for name, piece in mind_art.pieces(src)[0].items():
        s.put(name, mind_art.PARTS_PLACES[name][0], mind_art.PARTS_PLACES[name][1], piece)
    board.update({mind: mind for mind in mind_art.MINDS})
    s.put("light_off", 0, 304, disc(32, "steel", 2, 8))
    s.put("light_on", 32, 304, disc(32, "go", 3, 7))
    # the three loans as the room shows them while they are aboard: drawn by keepsake_art.py, last of all
    for name, piece in keepsake_art.pieces().items():
        s.put(name, keepsake_art.PLACES[name][0], keepsake_art.PLACES[name][1], piece)
    # what is held that has no socket and no spare part's picture, from the trade page's pictures
    # (held_art.py), after them
    trade, traded = trade_sheet(src)
    for name, piece in held_art.pieces(trade.a, traded["cuts"]).items():
        s.put(name, held_art.PLACES[name][0], held_art.PLACES[name][1], piece)
    # what stands for a part or goods without a picture of their own (unpictured_art.py)
    for name, piece in unpictured_art.pieces(src).items():
        s.put(name, unpictured_art.PARTS_PLACES[name][0], unpictured_art.PARTS_PLACES[name][1], piece)
    board[unpictured_art.NAME] = unpictured_art.NAME
    # the wreck of each part, for a socket whose part was knocked out (broken_art.py), last of all
    for name, piece in broken_art.pieces(s.a, s.cuts, lists).items():
        s.put(name, broken_art.PLACES[name][0], broken_art.PLACES[name][1], piece)
    rec = s.record()
    rec["order"] = list(s.cuts)
    rec["lists"] = lists
    rec["fixed"] = board
    rec["spares"] = ["spare." + n_ for n_ in SPARES + list(mind_art.MINDS) + [unpictured_art.NAME]]
    rec["broken"] = {part: "broken." + part for part in broken_art.PARTS}
    return s, rec


def room_marks(src):
    s = Sheet(mind_art.MARKS_WIDTH, 160)
    for i, name in enumerate(PARTS):
        key = name + ".still" if name in MOVING else name
        s.put("ghost." + name, (i % 6) * 80, (i // 6) * 80, ghost(icon(src, key, 80, 80) != 0))
    s.put("knocked_out", 240, 80, scorch(80))
    s.put("lit", 320, 80, flash(80, "signal", False))
    s.put("hit", 400, 80, flash(80, "stop", True))
    # the two minds' (mind_art.py), in a column of their own
    for name, piece in mind_art.pieces(src)[1].items():
        s.put(name, mind_art.MARKS_PLACES[name][0], mind_art.MARKS_PLACES[name][1], piece)
    rec = s.record()
    rec["order"] = list(s.cuts)
    # the sockets' coloured outlines, in rows of their own under all of it (outline_art.py), last of all
    s.a, rec = outline_art.laid(s.a, rec)
    return s, rec


def talk_buttons():
    s = Sheet(640, 320)
    face, lit = ramp("steel", 5), ramp("signal", 5)
    s.put("button", 0, 0, plate(600, 48, "steel", 5, flat=face))
    s.put("button_lit", 0, 48, border(plate(600, 48, "signal", 5, flat=lit), ramp("signal", 12), 3))
    s.put("small_button", 0, 96, plate(288, 48, "steel", 5, flat=face))
    s.put("small_button_lit", 288, 96, border(plate(288, 48, "signal", 5, flat=lit), ramp("signal", 12), 3))
    arrow_colour = ramp("steel", 13)
    for i, (name, up) in enumerate((("scroll_up", True), ("scroll_down", False))):
        s.put(name, i * 112, 144, arrow(plate(56, 64, "steel", 5, flat=face), up, arrow_colour, 18))
        s.put(name + "_lit", i * 112 + 56, 144, arrow(border(plate(56, 64, "signal", 5, flat=lit), ramp("signal", 12), 3),
                                                       up, ramp("signal", 15), 18))
    rec = s.record()
    rec["colours"] = {"choice_colour": int(lit), "choice_flash": int(ramp("signal", 8)), "arrow_colour": int(arrow_colour),
                      "arrow_flash": int(ramp("mark", 0)), "face": int(face)}
    return s, rec


def cockpit_sheet():
    s = Sheet(128, 64)
    b = np.zeros((32, 32), dtype=np.uint8)
    c = ramp("go", 6)
    for i in range(2):
        b[i, :9] = b[i, 23:] = b[31 - i, :9] = b[31 - i, 23:] = c
        b[:9, i] = b[23:, i] = b[:9, 31 - i] = b[23:, 31 - i] = c
    s.put("bracket", 0, 0, b)
    on = np.zeros((60, 36), dtype=np.uint8)
    off = np.zeros((60, 36), dtype=np.uint8)
    # (a lens behind its bars: brightest a third of the way down and left of the middle, shaded to its rim)
    for y in range(60):
        for x in range(36):
            away = abs(x - 13) // 8
            on[y, x] = ramp("stop", max(3, 7 - abs(y - 20) // 8 - away))
            off[y, x] = ramp("stop", max(0, 2 - abs(y - 20) // 20 - away // 2))
    on[::6, :] = ramp("stop", 3)
    off[::6, :] = ramp("stop", 0)
    s.put("lance_ready", 32, 0, on)
    s.put("lance_charging", 68, 0, off)
    s.put("lamp_on", 104, 0, disc(8, "go", 3, 7))
    s.put("lamp_off", 112, 0, disc(8, "steel", 2, 6))
    s.put("lamp_warn", 104, 8, disc(8, "stop", 3, 7))
    s.put("lamp_note", 112, 8, disc(8, "signal", 8, 15))
    cross = np.zeros((4, 4), dtype=np.uint8)
    cross[1:3, :] = cross[:, 1:3] = ramp("signal", 12)
    s.put("cross", 104, 16, cross)
    return s, s.record()


def bodies(src):
    stars = Sheet(160 * 7, 160)
    for i, name in enumerate(STARS):
        stars.put(name.lower(), i * 160, 0, icon(src, "star%d" % i, 160, 160, "bodies", 0.03))
    planets = Sheet(160 * 6, 320)
    for i in range(12):
        planets.put("planet%d" % i, (i % 6) * 160, (i // 6) * 160, icon(src, "planet%d" % i, 160, 160, "bodies", 0.03))
    a, b = stars.record(), planets.record()
    a["order"] = list(stars.cuts)
    b["order"] = list(planets.cuts)
    return stars, a, planets, b


def main():
    src, game = sys.argv[1], sys.argv[2]
    out = os.path.join(game, "pictures")
    made, packed = {}, {}
    for name, (sheet, rec) in (("trade_sheet", trade_sheet(src)), ("room_parts", room_parts(src)),
                               ("room_marks", room_marks(src)), ("talk_buttons", talk_buttons()),
                               ("cockpit_sheet", cockpit_sheet())):
        packed[name], made[name] = sheet.a, rec
    # the two minds' pictures on the trade page's sheet, after the other items' (mind_art.py)
    packed["trade_sheet"], made["trade_sheet"] = mind_art.laid_trade(
        packed["trade_sheet"], made["trade_sheet"], {mind: mind_art.trade(src, mind) for mind in mind_art.MINDS})
    # and the one of an item without a picture (unpictured_art.py), which is no item's
    packed["trade_sheet"], made["trade_sheet"] = unpictured_art.laid_trade(
        packed["trade_sheet"], made["trade_sheet"], unpictured_art.trade(src))
    for name, a in packed.items():
        Q.write_indexed(os.path.join(out, name + ".png"), a, P)
    stars, srec, planets, prec = bodies(src)
    Q.write_indexed(os.path.join(out, "stars_sheet.png"), stars.a, P)
    Q.write_indexed(os.path.join(out, "planets_sheet.png"), planets.a, P)
    made["stars_sheet"], made["planets_sheet"] = srec, prec
    for name, units in (("trade_sheet", "pixels of a 1920 x 1080 screen"), ("room_parts", "pixels of a 1920 x 1080 screen"),
                        ("room_marks", "pixels of a 1920 x 1080 screen"), ("talk_buttons", "pixels of a 1920 x 1080 screen"),
                        ("cockpit_sheet", "units of a 960 x 540 screen"), ("stars_sheet", "units of a 960 x 540 screen"),
                        ("planets_sheet", "units of a 960 x 540 screen")):
        made[name]["drawn_in"] = units
    doc = {"about": "Cuts are [x, y, width, height] in each sheet's own pixels. 'places' are the panels' wells in "
                    "units of a 960 x 540 screen: double them for the screens laid out in 1920 x 1080.",
           "sheets": made, "places": places.as_dict(),
           "palette": {"clear": 0, "black": P["ramps"]["grey"][0], "ramps": P["ramps"],
                       "text": ramp("grey", 13), "text_dim": ramp("grey", 8), "highlight": ramp("mark", 0),
                       "mark": ramp("mark", 0), "mark_alternate": ramp("signal", 11), "shadow": ramp("grey", 0),
                       "glow": [P["ramps"]["glow"][0], P["ramps"]["glow"][0] + 31]}}
    with open(os.path.join(out, "sheets.cuts.json"), "w") as f:
        json.dump(doc, f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    main()
