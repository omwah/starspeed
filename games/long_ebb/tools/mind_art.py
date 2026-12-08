"""The pictures of the two minds that work a station of the tug: `gun_mind` (a crosshair) and
`wing_mind` (the Hornet's silhouette). These are placeholders, drawn flat in the palette until the art is
painted: each mind's emblem is one function below (`gun_emblem`, `wing_emblem`), and every picture of it
is made from that.

    mind_art.py <game dir>           # lays them into the sheets and names them in sheets.cuts.json
    mind_art.py <game dir> --check   # exits 1 if the sheets and their cuts do not hold what this would draw

For each of the two: the trade page's picture (`trade_sheet`, 96 x 96, `<item>`), the part on its seat in
the eyes' socket (`room_parts`, 80 x 80, `<item>`), the loose spare in the engine room's rack
(`spare.<item>`, 80 x 64), the part wrecked (`broken.<item>`, 80 x 80, as broken_art.py wrecks the others)
and the faint shape an empty socket shows (`room_marks`, `ghost.<item>`). They take rows of their own under
every other cut (the ghosts a column beside them), so no cut moves. tools/sheets.py lays the same when it packs the sheets anew. The Hornet's
shape is its model (models/hornet.glb) seen from above. Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import binary_dilation, binary_erosion

import glb_read
import quantise as Q

P = Q.pal()
ITEMS = ("gun_mind", "wing_mind")
NAMES = ("Gunner", "Wingman")
SIDE = 80
# Where each picture lies: on the trade sheet after the other items' icons, and in rows of their own at
# the foot of the engine room's two sheets.
TRADE = {"gun_mind": (480, 192, 96, 96), "wing_mind": (576, 192, 96, 96)}
PARTS_TOP = 480
PARTS_HEIGHT = PARTS_TOP + SIDE
ROOM = {"gun_mind": (0, PARTS_TOP, SIDE, SIDE), "wing_mind": (80, PARTS_TOP, SIDE, SIDE),
        "broken.gun_mind": (160, PARTS_TOP, SIDE, SIDE), "broken.wing_mind": (240, PARTS_TOP, SIDE, SIDE),
        "spare.gun_mind": (320, PARTS_TOP, SIDE, 64), "spare.wing_mind": (400, PARTS_TOP, SIDE, 64)}
MARKS_HEIGHT = 2 * SIDE
MARKS = {"ghost.gun_mind": (480, 0, SIDE, SIDE), "ghost.wing_mind": (480, SIDE, SIDE, SIDE)}
# Where each breaks (see broken_art.WRECKS).
WRECKS = {
    "gun_mind": {
        "pieces": [{"of": [(42, 8), (72, 10), (72, 38), (54, 38), (46, 24)], "turn": 26, "about": (62, 40),
                    "shift": (4, 4)}],
        "holes": [{"of": [(18, 42), (31, 45), (34, 56), (25, 62), (17, 54)], "lies": (-6, 10), "turn": -40}],
        "cracks": [[(30, 26), (38, 36), (34, 45), (42, 54), (40, 64)], [(38, 36), (50, 40)], [(42, 54), (54, 52)]],
        "soot": [(40, 40, 10)],
    },
    "wing_mind": {
        "pieces": [{"of": [(44, 14), (74, 18), (74, 66), (50, 64), (46, 40)], "turn": 20, "about": (46, 40),
                    "shift": (3, 5)}],
        "holes": [{"of": [(20, 36), (32, 34), (36, 46), (28, 52), (19, 46)], "lies": (-4, 16), "turn": 35}],
        "cracks": [[(38, 24), (42, 36), (37, 44), (41, 56)], [(42, 36), (30, 34)]],
        "soot": [(40, 40, 10)],
    },
}


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


def shaded(mask, name, mid, spread):
    """Palette entries of one ramp over `mask`, brighter to the upper left."""
    n = mask.shape[0]
    y, x = np.mgrid[0:n, 0:n]
    c = (n - 1) / 2
    lit = ((c - x) + (c - y)) / (2 * c)
    step = np.clip(np.round(mid + lit * spread), 0, P["ramps"][name][1] - 1).astype(np.int32)
    return np.where(mask, P["ramps"][name][0] + step, 0).astype(np.uint8)


def laid_over(under, piece):
    under[piece != 0] = piece[piece != 0]
    return under


def shadowed(shape):
    """The dark a raised shape casts, two pixels down and to the right."""
    cast = np.roll(np.roll(shape, 2, axis=0), 2, axis=1)
    return np.where(cast & ~shape, ramp("grey", 1), 0).astype(np.uint8)


def gun_emblem(hornet=None):
    """The Gunner's emblem, 80 x 80, clear round it: a crosshair (a ring, four arms and a dot)."""
    y, x = np.mgrid[0:SIDE, 0:SIDE]
    c = (SIDE - 1) / 2
    r = np.hypot(x - c, y - c)
    ring = (r >= 17) & (r <= 22)
    arms = ((np.abs(x - c) <= 2) | (np.abs(y - c) <= 2)) & (r >= 9) & (r <= 29)
    dot = r <= 4.5
    shape = ring | arms | dot
    out = shadowed(shape)
    laid_over(out, shaded(ring, "signal", 10, 4))
    laid_over(out, shaded(arms, "ice", 12, 3))
    laid_over(out, shaded(dot, "stop", 5, 2))
    return out


def hornet_outline(game, across=60, grow=6):
    """The Hornet's silhouette seen from above, nose up, `across` pixels at its widest or longest: the
    triangles of models/hornet.glb laid flat, drawn `grow` times as large and brought down."""
    parts = glb_read.read(os.path.join(game, "models", "hornet.glb"))
    points = [p for part in parts for p in part["points"]]
    low = [min(p[i] for p in points) for i in (0, 2)]
    high = [max(p[i] for p in points) for i in (0, 2)]
    scale = across * grow / max(high[0] - low[0], high[1] - low[1])
    wide, tall = round((high[0] - low[0]) * scale / grow), round((high[1] - low[1]) * scale / grow)
    image = Image.new("L", (wide * grow, tall * grow), 0)
    draw = ImageDraw.Draw(image)
    for part in parts:
        for triangle in part["triangles"]:
            draw.polygon([((part["points"][i][0] - low[0]) * scale, (high[1] - part["points"][i][2]) * scale)
                          for i in triangle], fill=255)
    return np.asarray(image.resize((wide, tall), Image.BOX)) >= 100


def wing_emblem(outline):
    """The Wingman's emblem, 80 x 80, clear round it: the Hornet's silhouette (`hornet_outline`)."""
    th, tw = outline.shape
    shape = np.zeros((SIDE, SIDE), dtype=bool)
    shape[(SIDE - th) // 2:(SIDE - th) // 2 + th, (SIDE - tw) // 2:(SIDE - tw) // 2 + tw] = outline
    out = shadowed(shape)
    laid_over(out, shaded(shape, "signal", 10, 4))
    laid_over(out, np.where(shape & ~binary_erosion(shape), ramp("ice", 13), 0).astype(np.uint8))
    return out


EMBLEMS = {"gun_mind": gun_emblem, "wing_mind": wing_emblem}


def scaled(piece, w, h, inside):
    """What is drawn in `piece`, brought to fit `inside` pixels across or down, in the middle of w x h."""
    ys, xs = np.nonzero(piece)
    cut = piece[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    ph, pw = cut.shape
    scale = inside / float(max(ph, pw))
    tw, th = max(1, round(pw * scale)), max(1, round(ph * scale))
    small = np.asarray(Image.fromarray(cut, "L").resize((tw, th), Image.NEAREST))
    out = np.zeros((h, w), dtype=np.uint8)
    out[(h - th) // 2:(h - th) // 2 + th, (w - tw) // 2:(w - tw) // 2 + tw] = small
    return out


def trade_pieces(hornet):
    """The trade page's pictures by item."""
    return {item: scaled(EMBLEMS[item](hornet), 96, 96, 74) for item in ITEMS}


def room_pieces(hornet):
    """The engine room's pictures (`room_parts`) by cut name."""
    import broken_art
    import sheets
    made = {}
    for item in ITEMS:
        emblem = EMBLEMS[item](hornet)
        seat = sheets.seat("gimbal")
        whole = laid_over(seat.copy(), emblem)
        made[item] = whole
        made["broken." + item] = broken_art.wreck(item, whole, seat, WRECKS[item], 2000 + ITEMS.index(item))
        made["spare." + item] = scaled(emblem, SIDE, 64, 56)
    return {name: made[name] for name in ROOM}


def mark_pieces(hornet):
    """The faint shapes of the empty sockets (`room_marks`) by cut name."""
    import sheets
    out = {}
    for item in ITEMS:
        emblem = EMBLEMS[item](hornet)
        body = binary_dilation(emblem != 0) & (emblem != ramp("grey", 1))
        out["ghost." + item] = sheets.ghost(body)
    return out


def _lay(sheet, record, places, pieces, height):
    """`pieces` laid into the sheet at `places`, the sheet made taller if it was not, and named in the
    record."""
    width = max([sheet.shape[1]] + [x + w for x, _, w, _ in places.values()])
    grown = np.zeros((max(height, sheet.shape[0]), width), dtype=np.uint8)
    grown[:sheet.shape[0], :sheet.shape[1]] = sheet
    record["size"] = [grown.shape[1], grown.shape[0]]
    for name, (x, y, w, h) in places.items():
        had = record["cuts"].get(name)
        assert had in (None, [x, y, w, h]), name + " is somewhere else on the sheet"
        assert had is not None or not grown[y:y + h, x:x + w].any(), "something else lies at " + name
        assert pieces[name].shape == (h, w) and pieces[name].any(), name
        grown[y:y + h, x:x + w] = pieces[name]
        record["cuts"][name] = [x, y, w, h]
        if "order" in record and name not in record["order"]:
            record["order"].append(name)
    return grown


def laid(sheets_by_name, doc, game):
    """The three sheets (`trade_sheet`, `room_parts`, `room_marks`, by name) and the cuts' document with
    the minds' pictures laid in: new copies of both."""
    doc = json.loads(json.dumps(doc))
    records = doc["sheets"]
    hornet = hornet_outline(game)
    out = {}
    out["trade_sheet"] = _lay(sheets_by_name["trade_sheet"], records["trade_sheet"], TRADE,
                              trade_pieces(hornet), sheets_by_name["trade_sheet"].shape[0])
    for item, name in zip(ITEMS, NAMES):
        if item not in records["trade_sheet"]["items"]:
            records["trade_sheet"]["items"].append(item)
            records["trade_sheet"]["item_names"].append(name)
    parts = records["room_parts"]
    out["room_parts"] = _lay(sheets_by_name["room_parts"], parts, ROOM, room_pieces(hornet), PARTS_HEIGHT)
    for item in ITEMS:
        parts["fixed"][item] = item
        parts["broken"][item] = "broken." + item
        if "spare." + item not in parts["spares"]:
            parts["spares"].append("spare." + item)
    out["room_marks"] = _lay(sheets_by_name["room_marks"], records["room_marks"], MARKS,
                             mark_pieces(hornet), MARKS_HEIGHT)
    return out, doc


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        game = args[0]
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    old = {name: Q.read_indexed(os.path.join(game, "pictures", name + ".png"))
           for name in ("trade_sheet", "room_parts", "room_marks")}
    new, doc = laid(old, json.loads(was), game)
    text = json.dumps(doc, indent=1) + "\n"
    if "--check" in sys.argv:
        bad = False
        for name, sheet in new.items():
            if not np.array_equal(sheet, old[name]):
                print("pictures/%s.png does not hold what mind_art.py draws" % name)
                bad = True
        if text != was:
            print("pictures/sheets.cuts.json does not name what mind_art.py draws")
            bad = True
        sys.exit(1 if bad else 0)
    for name, sheet in new.items():
        Q.write_indexed(os.path.join(game, "pictures", name + ".png"), sheet, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
