"""Lays the picture that stands for whatever has none of its own (`unpictured`: a sealed module with a blank label)
into the engine room's first sheet and the trade page's: a part or goods added to the game are shown by it until
they are drawn.

    unpictured_art.py <game dir> <renders dir>    # lays it into pictures/room_parts.png and trade_sheet.png and names it in sheets.cuts.json
    unpictured_art.py <game dir> --check          # exits 1 if the sheets and their cuts do not hold and name it

It is rendered as every other part is, by tools/icons.py (its `unpictured`; `--only unpictured` renders it alone into
<renders dir>/icons), and made into pictures by the same steps of tools/sheets.py:

    unpictured          80 x 80, on the plain tray: fitted in a socket (it has one picture: nothing on it moves)
    spare.unpictured    80 x 64, no tray: in the rack, for a part and for goods in the hold
    broken.unpictured   80 x 80: knocked out by a hit, made from the fitted picture by tools/broken_art.py (its WRECKS)

and, on the trade page's sheet, 96 x 96, after the items' own pictures (it is no item, so `items` does not name it).
The fitted picture has the place after the wrecks, and the others a row the first sheet is made taller for, so no
other picture moves; in the order the first two come before the wrecks. tools/sheets.py lays the same when it packs the
sheets anew. Laying again from the same render gives the same bytes; `--check` has no render, so it looks that every
cut is named where it belongs and is not empty (tools/broken_art.py --check looks at the wreck). Needs numpy, scipy
and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import mind_art
import quantise as Q

P = Q.pal()
NAME = "unpictured"
SEAT = "tray"  # (the plainest of the five: it goes in sockets of every kind)
PARTS_PLACES = {NAME: (720, 400, 80, 80), "spare." + NAME: (0, 480, 80, 64)}
HEIGHT = 560
TRADE_PLACE = (672, 192, 96, 96)


def pieces(src):
    """What goes on the first sheet, by the cuts' names."""
    import sheets
    whole = sheets.seat(SEAT)
    piece = sheets.icon(src, NAME, 80, 80)
    whole[piece != 0] = piece[piece != 0]
    return {NAME: whole, "spare." + NAME: sheets.icon(src, NAME, 80, 64)}


def trade(src):
    import sheets
    return sheets.icon(src, NAME, 96, 96)


def laid_parts(sheet, record, parts=None):
    """The first sheet, made taller for it, and its record with the picture laid in (`parts` None: named only)."""
    grown = np.zeros((max(HEIGHT, sheet.shape[0]), sheet.shape[1]), dtype=np.uint8)
    grown[:sheet.shape[0]] = sheet
    was = dict(record["cuts"])
    record, units = mind_art._named(record, PARTS_PLACES, "broken.")
    record["size"] = [grown.shape[1], grown.shape[0]]
    for name, (x, y, w, h) in PARTS_PLACES.items():
        if parts is not None:
            assert name in was or not grown[y:y + h, x:x + w].any(), "something else lies at " + name
            grown[y:y + h, x:x + w] = parts[name]
    record["fixed"][NAME] = NAME
    if "spare." + NAME not in record["spares"]:
        record["spares"].append("spare." + NAME)
    if units is not None:
        record["drawn_in"] = units
    return grown, record


def laid_trade(sheet, record, picture=None):
    """The trade page's sheet and its record with the picture laid in (`picture` None: named only)."""
    sheet = sheet.copy()
    record = json.loads(json.dumps(record))
    x, y, w, h = TRADE_PLACE
    had = record["cuts"].get(NAME)
    assert had in (None, list(TRADE_PLACE)), NAME + " is somewhere else on the sheet"
    record["cuts"][NAME] = list(TRADE_PLACE)
    if picture is not None:
        assert had is not None or not sheet[y:y + h, x:x + w].any(), "something else lies at " + NAME
        sheet[y:y + h, x:x + w] = picture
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
            print("pictures/sheets.cuts.json does not name the picture as unpictured_art.py lays it")
            bad = True
        for sheet, places, name in ((old_a, PARTS_PLACES, "room_parts"), (old_c, {NAME: TRADE_PLACE}, "trade_sheet")):
            for cut, (x, y, w, h) in places.items():
                if y + h > sheet.shape[0] or np.count_nonzero(sheet[y:y + h, x:x + w]) < w * h // 8:
                    print("pictures/%s.png has no %s" % (name, cut))
                    bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(a_path, sheet_a, P)
    Q.write_indexed(c_path, sheet_c, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
