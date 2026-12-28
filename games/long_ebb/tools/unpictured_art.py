"""Lays the pictures that stand for whatever has none of its own (`unpictured`: a sealed module with a blank label, in
four outlines) into the engine room's first sheet and the trade page's: a part or goods added to the game are shown by
one of them until they are drawn. Which one an item has is its `outline` in rules/items.json.

    unpictured_art.py <game dir> <renders dir>    # lays them into pictures/room_parts.png and trade_sheet.png and names them in sheets.cuts.json
    unpictured_art.py <game dir> --check          # exits 1 if the sheets and their cuts do not hold and name them

They are rendered as every other part is, by tools/icons.py (its OUTLINES; `--only unpictured` renders them alone into
<renders dir>/icons), and made into pictures by the same steps of tools/sheets.py. For each outline (round, square,
octagon and hexagon):

    unpictured.<outline>          80 x 80: fitted in a socket (it has one picture: nothing on it moves)
    spare.unpictured.<outline>    80 x 64: in the rack, for a part and for goods in the hold
    broken.unpictured.<outline>   80 x 80: knocked out by a hit, made from the fitted picture by tools/broken_art.py (its WRECKS)

and, on the trade page's sheet, 96 x 96, in what the items' own pictures leave free (they are no items, so `items`
does not name them). A part of the ship's own stands on the seat of its kind of socket; these go in sockets of every
kind, so they have none: all round the module is clear, and the socket's own well and ring are seen. The module is small
enough for the smallest well (REACH). They have rows of their own that the first sheet is made taller for, so no
other picture moves; in the order the first eight come before the wrecks. tools/sheets.py lays the same when it packs the
sheets anew. Laying again from the same renders gives the same bytes; `--check` has no render, so it looks that every
cut is named where it belongs, is not empty and is clear where the socket is to be seen (tools/broken_art.py --check
looks at the wrecks). Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import mind_art
import places
import quantise as Q

P = Q.pal()
OUTLINES = places.PLAIN_OUTLINES
NAMES = tuple("unpictured." + o for o in OUTLINES)
PARTS_PLACES = {name: (k * 80, 480, 80, 80) for k, name in enumerate(NAMES)}
PARTS_PLACES.update({"spare." + name: (k * 80, 560, 80, 64) for k, name in enumerate(NAMES)})
HEIGHT = 640
TRADE_PLACES = dict(zip(NAMES, ((672, 192, 96, 96), (768, 192, 96, 96), (864, 192, 96, 96), (768, 96, 96, 96))))
# How far from its middle anything of a fitted one may be drawn: a round part of the ship's own reaches as far.
REACH = 38


def clear_round(piece):
    """Whether a fitted picture leaves the socket round it to be seen."""
    y, x = np.mgrid[0:80, 0:80]
    return not piece[np.hypot(x - 39.5, y - 39.5) > REACH].any()


def pieces(src):
    """What goes on the first sheet, by the cuts' names."""
    import sheets
    out = {name: sheets.icon(src, name, 80, 80) for name in NAMES}
    for name, piece in out.items():
        assert clear_round(piece), name + " covers the socket it stands in"
    out.update({"spare." + name: sheets.icon(src, name, 80, 64) for name in NAMES})
    return out


def trade(src):
    import sheets
    return {name: sheets.icon(src, name, 96, 96) for name in NAMES}


def laid_parts(sheet, record, parts=None):
    """The first sheet, made taller for them, and its record with the pictures laid in (`parts` None: named only)."""
    grown = np.zeros((max(HEIGHT, sheet.shape[0]), sheet.shape[1]), dtype=np.uint8)
    grown[:sheet.shape[0]] = sheet
    was = dict(record["cuts"])
    record, units = mind_art._named(record, PARTS_PLACES, "broken.")
    record["size"] = [grown.shape[1], grown.shape[0]]
    for name, (x, y, w, h) in PARTS_PLACES.items():
        if parts is not None:
            assert name in was or not grown[y:y + h, x:x + w].any(), "something else lies at " + name
            grown[y:y + h, x:x + w] = parts[name]
    record["spares"] += ["spare." + name for name in NAMES if "spare." + name not in record["spares"]]
    if units is not None:
        record["drawn_in"] = units
    return grown, record


def laid_trade(sheet, record, pictures=None):
    """The trade page's sheet and its record with the pictures laid in (`pictures` None: named only)."""
    sheet = sheet.copy()
    record = json.loads(json.dumps(record))
    for name, place in TRADE_PLACES.items():
        x, y, w, h = place
        had = record["cuts"].get(name)
        assert had in (None, list(place)), name + " is somewhere else on the sheet"
        record["cuts"][name] = list(place)
        if pictures is not None:
            assert had is not None or not sheet[y:y + h, x:x + w].any(), "something else lies at " + name
            sheet[y:y + h, x:x + w] = pictures[name]
    return sheet, record


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    check = "--check" in sys.argv
    game = args[0] if args else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    assert check or len(args) == 2, "unpictured_art.py <game dir> <renders dir>, or --check"
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    a_path, c_path = (os.path.join(game, "pictures", n + ".png") for n in ("room_parts", "trade_sheet"))
    old_a, old_c = Q.read_indexed(a_path), Q.read_indexed(c_path)
    sheet_a, doc["sheets"]["room_parts"] = laid_parts(
        old_a, doc["sheets"]["room_parts"], None if check else pieces(args[1]))
    sheet_c, doc["sheets"]["trade_sheet"] = laid_trade(
        old_c, doc["sheets"]["trade_sheet"], None if check else trade(args[1]))
    text = json.dumps(doc, indent=1) + "\n"
    if check:
        bad = False
        if text != was:
            print("pictures/sheets.cuts.json does not name the pictures as unpictured_art.py lays it")
            bad = True
        for sheet, laid, name in ((old_a, PARTS_PLACES, "room_parts"), (old_c, TRADE_PLACES, "trade_sheet")):
            for cut, (x, y, w, h) in laid.items():
                if y + h > sheet.shape[0] or np.count_nonzero(sheet[y:y + h, x:x + w]) < w * h // 8:
                    print("pictures/%s.png has no %s" % (name, cut))
                    bad = True
        for name in NAMES:
            x, y, w, h = PARTS_PLACES[name]
            if not bad and not clear_round(old_a[y:y + h, x:x + w]):
                print("pictures/room_parts.png has a %s that covers the socket it stands in" % name)
                bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(a_path, sheet_a, P)
    Q.write_indexed(c_path, sheet_c, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
