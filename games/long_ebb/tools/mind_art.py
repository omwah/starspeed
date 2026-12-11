"""Lays the pictures of the two minds, the gunner (`gun_mind`: crosshairs) and the wingman (`wing_mind`: the
hornet's shape), into the engine room's sheets, in every state the room shows a part in.

    mind_art.py <game dir> <renders dir>    # lays them into pictures/room_parts.png, room_marks.png and trade_sheet.png and names them in sheets.cuts.json
    mind_art.py <game dir> --check          # exits 1 if the sheets and their cuts do not hold and name them

The two are rendered as every other part is, by tools/icons.py (its `gun_mind` and `wing_mind`; `--only
gun_mind,wing_mind` renders them alone into <renders dir>/icons), and made into the room's pictures by the same
steps of tools/sheets.py as the other parts of the eyes:

    <mind>          80 x 80, on the gimbal's seat: fitted in its socket (a mind does not move, so it has one picture)
    spare.<mind>    80 x 64, no seat: in the rack
    ghost.<mind>    80 x 80, the dim shape with a brighter rim: an empty socket (`room_marks`). The gunner's is its drum, with the
                    edge of its hairs; the wingman's is the outline of the hornet alone, from models/hornet.glb, posed as it
                    is on the wingman's own picture (laid flat, nose up, and seen by the same camera, so it is tilted
                    like that, 1.45 times as large: about 48 pixels across; no case, no box: it says "a hornet goes
                    here"), as the other parts' ghosts are their own shapes
    broken.<mind>   80 x 80: knocked out by a hit, made from the fitted picture by tools/broken_art.py (its WRECKS)

and the 96 x 96 picture of each on the trade page's sheet (`trade(<renders dir>, <mind>)`), which has them after
the other items'. They go where
the first sheet had room (the third row, after the range eye) and in a column the second sheet is widened for,
so no other picture moves; the first sheet's order has them after the spares, before the lamps. tools/sheets.py
lays the same when it packs the sheets anew. Laying again from the same renders gives the same bytes; `--check`
has no renders, so it looks that every cut is named where it belongs and is not empty, that the wingman's ghost
(`ghost.wing_mind`, which needs no render) is the one made from models/hornet.glb, and (through broken_art.py
--check) that the wrecks are the fitted pictures' own. Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import quantise as Q

P = Q.pal()
MINDS = ("gun_mind", "wing_mind")
SEAT = "gimbal"  # (they go in the eyes' sockets)
LIT = ("go", "stop", "mark")  # the ramps of what is lit on them, with the bright end of `glow`
# Where each goes: the first sheet's third row from its fifth square on, and a column right of the second sheet's
# older cuts.
PARTS_PLACES = {"gun_mind": (320, 160, 80, 80), "wing_mind": (400, 160, 80, 80),
                "spare.gun_mind": (480, 160, 80, 64), "spare.wing_mind": (560, 160, 80, 64)}
MARKS_PLACES = {"ghost.gun_mind": (480, 0, 80, 80), "ghost.wing_mind": (480, 80, 80, 80)}
MARKS_WIDTH = 560
# The trade page's sheet (the hold lists a loose mind there): after the other items' pictures.
TRADE_PLACES = {"gun_mind": (480, 192, 96, 96), "wing_mind": (576, 192, 96, 96)}
TRADE_NAMES = {"gun_mind": "Gunner", "wing_mind": "Wingman"}


def fitted(src, mind):
    """The mind on its seat, as it stands in a socket."""
    import sheets
    out = sheets.seat(SEAT)
    piece = sheets.icon(src, mind, 80, 80)
    out[piece != 0] = piece[piece != 0]
    return out


def spare(src, mind):
    """The mind loose, as it stands in the rack."""
    import sheets
    return sheets.icon(src, mind, 80, 64)


# How tools/icons.py looks at a part: an orthographic camera at VIEW_FROM looking at the middle, VIEW_WIDTH across
# (all of the icon). The wingman's picture lays the hornet flat on the slate, which hangs in the x/z plane, so this
# is the angle the hornet is seen at there; the ghost shows the hornet at it, too.
VIEW_FROM = (3.0, -4.2, 2.8)
VIEW_WIDTH = 2.7
HORNET_ACROSS = 0.6   # (half the wings' span in the icon, as tools/icons.py wing_mind sets it)
HORNET_RELIEF = 0.12  # (its height laid as a low relief towards the eye, as there)
GHOST_SIZE = 1.45     # the ghost's hornet is this many times the one of the fitted picture: about 48 pixels across


def hornet_shape():
    """The hornet's silhouette, 80 x 80: the model (models/hornet.glb) laid and seen as the wingman's own picture
    has it (tools/icons.py wing_mind: flat, nose up, in a vertical plane, seen by VIEW_FROM with its low relief),
    GHOST_SIZE times as large as there, with the middle of its box in the middle."""
    import glb_read
    from PIL import Image, ImageDraw
    parts = glb_read.read(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models", "hornet.glb"))
    points = [p for part in parts for p in part["points"]]
    span = max(abs(p[0]) for p in points)
    fore, aft = max(p[2] for p in points), min(p[2] for p in points)
    size = HORNET_ACROSS / span
    eye = np.array(VIEW_FROM)
    ahead = -eye / np.linalg.norm(eye)
    right = np.cross(ahead, (0.0, 0.0, 1.0))
    right /= np.linalg.norm(right)
    up = np.cross(right, ahead)
    scale = 80 / VIEW_WIDTH * GHOST_SIZE
    flat = []
    for part in parts:
        laid = np.array([(p[0] * size, -0.1 - (p[1] + 1.0) * size * HORNET_RELIEF, (p[2] - (fore + aft) / 2) * size)
                         for p in part["points"]])
        flat.append(np.stack([laid @ right * scale, -(laid @ up) * scale], axis=1))
    every = np.concatenate(flat)
    # (to the pixel: the middle of the shape's box is the middle of the 80 x 80 picture)
    at = 40 - np.round((every.min(axis=0) + every.max(axis=0)) / 2 * 8) / 8
    image = Image.new("L", (80 * 8, 80 * 8), 0)
    draw = ImageDraw.Draw(image)
    for part, xy in zip(parts, flat):
        for tri in part["triangles"]:
            draw.polygon([tuple((xy[i] + at) * 8) for i in tri], fill=255)
    return np.array(image.resize((80, 80), Image.BOX)) > 127


def ghost(src, mind):
    """The mind's dim shape, as an empty socket shows it."""
    import sheets
    from scipy.ndimage import binary_erosion
    if mind == "wing_mind":
        # (the hornet's outline alone: no case round it, which would show as a box)
        return sheets.ghost(hornet_shape())
    piece = sheets.icon(src, mind, 80, 80)
    out = sheets.ghost(piece != 0)
    # (and, in the rim's steel, the edge of what is lit on it: the hairs, which are what tell this mind from
    # another part; the wingman's ghost is made above)
    lit = np.isin(piece, [e for name in LIT for e in range(P["ramps"][name][0], P["ramps"][name][0] + P["ramps"][name][1])])
    lit |= (piece >= P["ramps"]["glow"][0] + 20)
    out[lit & ~binary_erosion(lit)] = sheets.ramp("steel", 6)
    return out


def trade(src, mind):
    """The mind as the trade page's sheet has an item: 96 x 96."""
    import sheets
    return sheets.icon(src, mind, 96, 96)


def laid_trade(sheet, record, pictures=None):
    """The trade page's sheet and its record with the minds laid in (`pictures` None: named only)."""
    sheet = sheet.copy()
    record = json.loads(json.dumps(record))
    for mind, (x, y, w, h) in TRADE_PLACES.items():
        had = record["cuts"].get(mind)
        assert had in (None, [x, y, w, h]), mind + " is somewhere else on the sheet"
        record["cuts"][mind] = [x, y, w, h]
        if mind not in record["items"]:
            record["items"] = record["items"] + [mind]
            record["item_names"] = record["item_names"] + [TRADE_NAMES[mind]]
        if pictures is not None:
            assert had is not None or not sheet[y:y + h, x:x + w].any(), "something else lies at " + mind
            sheet[y:y + h, x:x + w] = pictures[mind]
    return sheet, record


def pieces(src):
    """What goes on the first sheet and on the second, by the cuts' names."""
    parts = {mind: fitted(src, mind) for mind in MINDS}
    parts.update({"spare." + mind: spare(src, mind) for mind in MINDS})
    return parts, {"ghost." + mind: ghost(src, mind) for mind in MINDS}


def _named(record, places, before=None):
    """The record with the cuts named at their places; in its order they come before the first name that starts
    with `before` (at the end without it), if they are not in it yet."""
    record = json.loads(json.dumps(record))
    units = record.pop("drawn_in", None)
    for name, (x, y, w, h) in places.items():
        had = record["cuts"].get(name)
        assert had in (None, [x, y, w, h]), name + " is somewhere else on the sheet"
        record["cuts"][name] = [x, y, w, h]
        if name not in record["order"]:
            at = next((i for i, n in enumerate(record["order"]) if before and n.startswith(before)), len(record["order"]))
            record["order"].insert(at, name)
    # (the cuts in the order's order, as tools/sheets.py writes them when it packs the sheet anew)
    record["cuts"] = {name: record["cuts"][name] for name in record["order"]}
    return record, units


def laid_parts(sheet, record, parts=None):
    """The first sheet and its record with the minds laid in (`parts` None: named only, the sheet as it is)."""
    sheet = sheet.copy()
    was = dict(record["cuts"])
    record, units = _named(record, PARTS_PLACES, "light_off")
    for name, (x, y, w, h) in PARTS_PLACES.items():
        if parts is not None:
            assert name in was or not sheet[y:y + h, x:x + w].any(), "something else lies at " + name
            sheet[y:y + h, x:x + w] = parts[name]
    for mind in MINDS:
        record["fixed"][mind] = mind
        if "spare." + mind not in record["spares"]:
            record["spares"].append("spare." + mind)
    if units is not None:
        record["drawn_in"] = units
    return sheet, record


def laid_marks(sheet, record, marks=None):
    """The second sheet, widened for them, and its record with the minds' ghosts laid in."""
    grown = np.zeros((sheet.shape[0], max(MARKS_WIDTH, sheet.shape[1])), dtype=np.uint8)
    grown[:, :sheet.shape[1]] = sheet
    was = dict(record["cuts"])
    record, units = _named(record, MARKS_PLACES, "outline.")
    for name, (x, y, w, h) in MARKS_PLACES.items():
        if marks is not None:
            assert name in was or not grown[y:y + h, x:x + w].any(), "something else lies at " + name
            grown[y:y + h, x:x + w] = marks[name]
    record["size"] = [grown.shape[1], grown.shape[0]]
    if units is not None:
        record["drawn_in"] = units
    return grown, record


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    check = "--check" in sys.argv
    game = args[0] if args else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    assert check or len(args) == 2, "mind_art.py <game dir> <renders dir>, or --check"
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    parts, marks = (None, None) if check else pieces(args[1])
    a_path, b_path = (os.path.join(game, "pictures", n + ".png") for n in ("room_parts", "room_marks"))
    old_a, old_b = Q.read_indexed(a_path), Q.read_indexed(b_path)
    c_path = os.path.join(game, "pictures", "trade_sheet.png")
    old_c = Q.read_indexed(c_path)
    sheet_c, doc["sheets"]["trade_sheet"] = laid_trade(
        old_c, doc["sheets"]["trade_sheet"], None if check else {mind: trade(args[1], mind) for mind in MINDS})
    sheet_a, doc["sheets"]["room_parts"] = laid_parts(old_a, doc["sheets"]["room_parts"], parts)
    sheet_b, doc["sheets"]["room_marks"] = laid_marks(old_b, doc["sheets"]["room_marks"], marks)
    text = json.dumps(doc, indent=1) + "\n"
    if check:
        bad = False
        if text != was:
            print("pictures/sheets.cuts.json does not name the minds' pictures as mind_art.py lays them")
            bad = True
        for sheet, places, name in ((old_a, PARTS_PLACES, "room_parts"), (old_b, MARKS_PLACES, "room_marks"),
                                    (old_c, TRADE_PLACES, "trade_sheet")):
            for cut, (x, y, w, h) in places.items():
                if y + h > sheet.shape[0] or x + w > sheet.shape[1] or np.count_nonzero(sheet[y:y + h, x:x + w]) < w * h // 16:
                    print("pictures/%s.png has no %s" % (name, cut))
                    bad = True
        # (the wingman's ghost is made from the hornet's model alone, so it is made again and compared)
        x, y, w, h = MARKS_PLACES["ghost.wing_mind"]
        if not np.array_equal(old_b[y:y + h, x:x + w], ghost(None, "wing_mind")):
            print("pictures/room_marks.png has not the ghost.wing_mind that mind_art.py makes from models/hornet.glb")
            bad = True
        # (and it is seen from where tools/icons.py puts its camera, whose numbers are these)
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "icons.py")) as f:
            if "B.camera(%r, look=(0, 0, 0), ortho=%r)" % (VIEW_FROM, VIEW_WIDTH) not in f.read():
                print("tools/icons.py has not the camera that mind_art.py's VIEW_FROM and VIEW_WIDTH are")
                bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(a_path, sheet_a, P)
    Q.write_indexed(b_path, sheet_b, P)
    Q.write_indexed(c_path, sheet_c, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
