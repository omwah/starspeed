"""Draws what the engine room shows for the things held that have no socket and no spare part's picture:
`held.<item>`, 64 x 64 each, one for each item of ITEMS, for the cells of the rack down its right.

    held_art.py <game dir>           # lays them into pictures/room_parts.png and names them in sheets.cuts.json
    held_art.py <game dir> --check   # exits 1 if the sheet and its cuts do not hold what this would draw

No picture is new. A thing that is traded has the trade page's own picture of it (`pictures/trade_sheet.png`),
cut to what is drawn in it, brought to fit 60 x 60 and mapped back onto the palette with no dither; the three
loans have the drawings of keepsake_art.py, made at twice its size. tools/sheets.py lays the same when it
packs the sheets anew. They come after every other cut of `room_parts` but the wrecks of broken_art.py, so no
cut's number changes. Needs
numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image

import keepsake_art
import quantise as Q

P = Q.pal()
SIDE, INSIDE = 64, 60
LOANS = {"tide_chart": keepsake_art.tide_chart, "keel_weld": keepsake_art.keel_weld,
         "wake_line": keepsake_art.wake_line}
# In the order of rules/items.json, which is the order they stand in the room's rack.
ITEMS = ("gnat", "hornet", "maul", "scoop_pod", "hail_buoy", "seed_case", "fuel", "tide_chart", "keel_weld",
         "wake_line", "ballast_ice")
# A row of its own under the lamps' row, eleven squares of 64.
TOP = 336
HEIGHT = TOP + SIDE
PLACES = {"held." + item: (k * SIDE, TOP) for k, item in enumerate(ITEMS)}


def fitted(piece):
    """What is drawn in `piece` (palette entries, 0 clear) brought to fit INSIDE x INSIDE in the middle of
    a SIDE x SIDE square: scaled in colour with the clear pixels weighing nothing, then mapped onto the
    palette; a pixel is clear where less than half of it was drawn."""
    ys, xs = np.nonzero(piece)
    cut = piece[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    h, w = cut.shape
    scale = min(1.0, INSIDE / float(max(h, w)))
    tw, th = max(1, round(w * scale)), max(1, round(h * scale))
    colours = np.array(P["colours"], dtype=np.float32) / 255.0
    alpha = (cut != 0).astype(np.float32)
    bands = [colours[cut][..., c] * alpha for c in range(3)] + [alpha]
    small = [np.asarray(Image.fromarray(b.astype(np.float32), "F").resize((tw, th), Image.BOX)) for b in bands]
    cover = small[3]
    rgb = np.stack([b / np.maximum(cover, 1e-6) for b in small[:3]], axis=-1)
    idx = Q.quantise(rgb, dither=0.0, p=P)
    idx[cover < 0.5] = 0
    out = np.zeros((SIDE, SIDE), dtype=np.uint8)
    out[(SIDE - th) // 2:(SIDE - th) // 2 + th, (SIDE - tw) // 2:(SIDE - tw) // 2 + tw] = idx
    return out


def pieces(trade, trade_cuts):
    """The pictures by their cuts' names, from the trade sheet's entries and its cuts."""
    made = {}
    for item in ITEMS:
        if item in LOANS:
            drawn = LOANS[item](grow=2)
            piece = np.zeros((SIDE, SIDE), dtype=np.uint8)
            h, w = drawn.shape
            piece[(SIDE - h) // 2:(SIDE - h) // 2 + h, (SIDE - w) // 2:(SIDE - w) // 2 + w] = drawn
        else:
            x, y, w, h = trade_cuts[item]
            piece = fitted(trade[y:y + h, x:x + w])
        assert np.count_nonzero(piece) > SIDE * SIDE // 16, item + " is too slight to read"
        made["held." + item] = piece
    return made


def laid(sheet, record, trade, trade_cuts):
    """The sheet's entries and its record (`sheets.room_parts` of sheets.cuts.json) with these laid in,
    the sheet made taller for their row if it was not."""
    grown = np.zeros((max(HEIGHT, sheet.shape[0]), sheet.shape[1]), dtype=np.uint8)
    grown[:sheet.shape[0]] = sheet
    record = json.loads(json.dumps(record))
    record["size"] = [grown.shape[1], grown.shape[0]]
    for name, piece in pieces(trade, trade_cuts).items():
        x, y = PLACES[name]
        had = record["cuts"].get(name)
        assert had in (None, [x, y, SIDE, SIDE]), name + " is somewhere else on the sheet"
        assert had is not None or not grown[y:y + SIDE, x:x + SIDE].any(), "something else lies at " + name
        grown[y:y + SIDE, x:x + SIDE] = piece
        record["cuts"][name] = [x, y, SIDE, SIDE]
        if name not in record["order"]:
            record["order"].append(name)
    # (broken_art.py's pictures, "broken.*", come after them)
    own = [n for n in record["order"] if not n.startswith("broken.") and not n.endswith("_mind")
           and "unpictured" not in n]
    assert own[-len(PLACES):] == list(PLACES), "these come last but for the wrecks, in their order"
    return grown, record


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        game = args[0]
    picture = os.path.join(game, "pictures", "room_parts.png")
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    old = Q.read_indexed(picture)
    trade = Q.read_indexed(os.path.join(game, "pictures", "trade_sheet.png"))
    sheet, doc["sheets"]["room_parts"] = laid(old, doc["sheets"]["room_parts"], trade,
                                              doc["sheets"]["trade_sheet"]["cuts"])
    text = json.dumps(doc, indent=1) + "\n"
    if "--check" in sys.argv:
        bad = False
        if not np.array_equal(sheet, old):
            print("pictures/room_parts.png does not hold what held_art.py draws")
            bad = True
        if text != was:
            print("pictures/sheets.cuts.json does not name what held_art.py draws")
            bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(picture, sheet, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
