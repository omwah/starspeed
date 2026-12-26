"""Draws the backdrop of the depot's berth, the room behind Haven's airlock (rooms/berth.json), on the pack's
palette (tools/palette.py): flat shapes with the Python standard library alone.

    python3 tools/berth.py        # writes pictures/berth.png, 640 x 360

The room's three hotspots are over the hatch, the log board and the window: their boxes in rooms/berth.json are
the ones drawn here.
"""
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio
from cockpit import fill, frame

E = palette.ENTRY
HATCH = (44, 96, 112, 196)      # x, y, width, height
LOG = (262, 116, 116, 84)
WINDOW = (454, 84, 144, 112)


def picture():
    rows = [[E["navy_2"]] * 640 for _ in range(360)]
    fill(rows, 0, 0, 640, 56, E["ink"])                      # the overhead
    fill(rows, 0, 292, 640, 68, E["grey_1"])                 # the deck
    fill(rows, 0, 292, 640, 3, E["grey_3"])
    for x in range(40, 640, 80):                             # the bulkhead's seams and the deck's plates
        fill(rows, x, 56, 2, 236, E["navy_1"])
        fill(rows, x, 295, 2, 65, E["ink"])
    for x in (96, 320, 544):                                 # lamps
        fill(rows, x - 28, 52, 56, 6, E["amber_light"])

    x, y, w, h = HATCH
    fill(rows, x, y, w, h, E["grey_2"])
    frame(rows, x, y, w, h, E["grey_4"])
    fill(rows, x + 12, y + 14, w - 24, h - 26, E["grey_1"])
    frame(rows, x + 12, y + 14, w - 24, h - 26, E["ink"])
    fill(rows, x + w // 2 - 18, y + h // 2 - 4, 36, 8, E["amber"])   # its handle
    for stripe in range(x, x + w, 16):
        fill(rows, stripe, y + h - 8, 8, 8, E["amber_dark"])

    x, y, w, h = LOG
    fill(rows, x, y, w, h, E["ink"])
    frame(rows, x, y, w, h, E["grey_3"])
    for line in range(y + 14, y + h - 8, 12):
        fill(rows, x + 12, line, w - 24 - (line * 7) % 40, 3, E["teal_dark"])

    x, y, w, h = WINDOW
    fill(rows, x, y, w, h, 0)
    for star in range(40):
        rows[y + 4 + (star * 37) % (h - 8)][x + 4 + (star * 61) % (w - 8)] = E["star_%d" % (1 + star % 5)]
    for yy in range(y, y + h):                               # the limb of the moon
        for xx in range(x, x + w):
            d = (xx - (x + w)) ** 2 + (yy - (y + h + 20)) ** 2
            if d <= 96 ** 2:
                rows[yy][xx] = E["grey_4"] if d > 88 ** 2 else E["grey_3"]
    frame(rows, x, y, w, h, E["grey_3"])
    frame(rows, x - 4, y - 4, w + 8, h + 8, E["grey_2"])
    return rows


if __name__ == "__main__":
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    pngio.write_indexed(os.path.join(root, "pictures", "berth.png"), 640, 360, picture(), palette.table())
    print("wrote pictures/berth.png")
