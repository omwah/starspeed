"""Draws the engine room's three pictures by hand, on the pack's palette (tools/pictures.py calls write()).

    pictures/room_back.png    640 x 360: the board, a band for each of the ship's five bays and a well for the
                              spare part at the end of it, and the dark strip the words are written on
    pictures/room_parts.png   the first sheet, 36 x 36 pieces in a row: 0 is clear, 1-5 the parts at rest (power
                              cell, screen, range eye, drive coil, lance emitter), 6-10 the same lit, then the two
                              6 x 6 lights, 11 unlit and 12 lit (layouts/engine_room.json, cuts_a)
    pictures/room_marks.png   the second sheet: 0 is clear, 1 the mark a part leaves when it is knocked out,
                              2 the faint outline of an empty socket (cuts_b)

The room is made of these and of nothing else: the sockets, spares and words are put on them by the game from
layouts/engine_room.json. Index 0 of a sheet is clear, so no piece uses it for ink.

write() also writes layouts/engine_room.json, which places the sockets and spares on these pictures: the
numbers it is made from (the rows, the sockets of each bay, the names) are at the head of this file, so the
record and the pictures cannot disagree.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio
from cockpit import fill, frame

E = palette.ENTRY
TILE = 36
BAYS = 5
ROW_Y = [8 + 56 * b for b in range(BAYS)]   # the top of each bay's band
BAND_H = 46


# The ship (rules/ship.json): each bay's name, how many sockets it has, the part it takes (its place among
# the fitted items of rules/items.json is the bay's own number here), and what the part does.
BAY_NAMES = ["CELLS", "SCREENS", "EYES", "DRIVE", "LANCE"]
SOCKETS = [4, 4, 2, 6, 5]
PARTS = [
    ("Power cell", "Power cells",
     "Each working cell feeds the ship's power. More cells keep the screens up and the lance firing longer."),
    ("Screen", "Screens",
     "Turns away raider fire. The first sockets face the front and the next the back, alternately."),
    ("Range eye", "Range eyes",
     "Lets the radar see farther. Two working eyes give the longest range."),
    ("Drive coil", "Drive coils",
     "Each working coil adds to the ship's speed in a fight."),
    ("Lance emitter", "Lance emitters",
     "Each working emitter makes the lance fire faster and hit harder."),
]
SOCKET_X = 24      # the first socket's left edge, and the step to the next
SOCKET_STEP = 44
SPARE_X = 570      # the spare part's picture in its well


def blank(w, h, colour=0):
    return [[colour] * w for _ in range(h)]


def disc(rows, cx, cy, r, colour):
    for y in range(cy - r, cy + r + 1):
        for x in range(cx - r, cx + r + 1):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                rows[y][x] = colour


def ring(rows, cx, cy, r, width, colour):
    for y in range(cy - r, cy + r + 1):
        for x in range(cx - r, cx + r + 1):
            d = (x - cx) ** 2 + (y - cy) ** 2
            if (r - width) ** 2 < d <= r * r:
                rows[y][x] = colour


def part(kind, lit):
    """One 36 x 36 piece. `lit` is the second frame of its animation: the bright accent moves."""
    t = blank(TILE, TILE)
    accent = E["white"] if lit else E["amber_light"]
    if kind == 0:   # power cell: a battery, three bars
        fill(t, 8, 7, 20, 24, E["navy_4"])
        frame(t, 8, 7, 20, 24, E["edge"])
        fill(t, 14, 3, 8, 4, E["grey_3"])
        for i in range(3):
            fill(t, 12, 11 + i * 7, 12, 5, E["amber"] if (i == 2 - (1 if lit else 0)) else E["amber_dark"])
        fill(t, 12, 11, 12, 1, accent)
    elif kind == 1:   # screen: a ring of shield
        disc(t, 18, 18, 14, E["navy_3"])
        ring(t, 18, 18, 14, 3, E["teal"])
        ring(t, 18, 18, 8, 2, E["teal_dark"] if not lit else E["teal"])
        disc(t, 18, 18, 3, accent)
    elif kind == 2:   # range eye: an eye
        disc(t, 18, 18, 13, E["navy_2"])
        ring(t, 18, 18, 13, 2, E["violet"])
        disc(t, 18, 18, 7, E["violet_dark"])
        disc(t, 18 + (2 if lit else -2), 18, 3, accent)
    elif kind == 3:   # drive coil: coils on a core
        fill(t, 16, 3, 4, 30, E["grey_3"])
        for i in range(5):
            y = 6 + i * 6
            fill(t, 7, y, 22, 3, E["red"] if (i % 2 == (1 if lit else 0)) else E["red_dark"])
        fill(t, 16, 3, 4, 2, accent)
    else:             # lance emitter: a tube with a bright mouth
        fill(t, 14, 8, 8, 24, E["grey_2"])
        frame(t, 14, 8, 8, 24, E["grey_4"])
        fill(t, 11, 28, 14, 6, E["navy_4"])
        fill(t, 16, 2, 4, 6, E["green"] if lit else E["green_dark"])
        disc(t, 18, 4, 2, accent)
    return t


def sheet_a():
    width = TILE * 11 + 12
    rows = blank(width, TILE)
    pieces = [part(k, lit) for lit in (False, True) for k in range(5)]
    for i, piece in enumerate(pieces):
        for y in range(TILE):
            rows[y][TILE * (1 + i):TILE * (2 + i)] = piece[y]
    x = TILE * 11
    fill(rows, x + 1, 1, 4, 4, E["grey_1"])
    fill(rows, x + 6 + 1, 1, 4, 4, E["amber_light"])
    return width, TILE, rows


def sheet_b():
    width = TILE * 3
    rows = blank(width, TILE)
    # 1: knocked out: a dark plate with a red cross
    for y in range(4, 32):
        for x in range(36 + 4, 36 + 32):
            rows[y][x] = E["ink"]
    for i in range(28):
        rows[4 + i][36 + 4 + i] = E["red_dark"]
        rows[4 + i][36 + 31 - i] = E["red_dark"]
        rows[5 + i][36 + 4 + i] = E["red"] if i % 2 == 0 else E["red_dark"]
    # 2: an empty socket: the four corners of a square, dim
    ox = 72
    for x0, y0, dx, dy in ((2, 2, 1, 1), (33, 2, -1, 1), (2, 33, 1, -1), (33, 33, -1, -1)):
        for i in range(9):
            for t in range(2):
                rows[y0 + dy * t][ox + x0 + dx * i] = E["navy_5"]
                rows[y0 + dy * i][ox + x0 + dx * t] = E["navy_5"]
    return width, TILE, rows


def back():
    rows = blank(640, 360, E["ink"])
    for b in range(BAYS):
        y = ROW_Y[b]
        fill(rows, 12, y, 616, BAND_H, E["navy_1"])
        frame(rows, 12, y, 616, BAND_H, E["navy_3"])
        # a conduit between the sockets and the spare part
        fill(rows, 300, y + 22, 240, 2, E["navy_2"])
        # the well the spare part sits in
        fill(rows, 552, y + 3, 70, BAND_H - 6, E["ink"])
        frame(rows, 552, y + 3, 70, BAND_H - 6, E["edge_dim"])
    # the strip the words are written on
    fill(rows, 12, 296, 616, 56, E["ink"])
    frame(rows, 12, 296, 616, 56, E["navy_3"])
    return 640, 360, rows


def write(out, table):
    for name, (w, h, rows) in (("room_back", back()), ("room_parts", sheet_a()), ("room_marks", sheet_b())):
        target = os.path.join(out, "pictures", name + ".png")
        pngio.write_indexed(target, w, h, rows, table)
        print("pictures/" + name + ".png", w, "x", h, os.path.getsize(target), "bytes")
    write_layout(out)


def layout():
    """The engine room's record, layouts/engine_room.json."""
    board, picks, columns = [], [], []
    for bay in range(BAYS):
        y = ROW_Y[bay] + 5
        bay_picks = []
        for slot in range(SOCKETS[bay]):
            x = SOCKET_X + SOCKET_STEP * slot
            board.append({"group": bay, "slot": slot, "at": [x, y], "style": "animated", "lists": [bay],
                          "checked": True, "ghost": 1, "empty": 2})
            bay_picks.append({"area": [x, y, x + TILE - 1, y + TILE - 1], "slot": slot, "column": bay})
        picks.append(bay_picks)
        one, many, about = PARTS[bay]
        columns.append({"area": [552, ROW_Y[bay] + 3, 621, ROW_Y[bay] + BAND_H - 4],
                        "cells": [{"at": [SPARE_X, y], "picture": 1 + bay}],
                        "tiers": [{"one": one, "many": many}], "about": about})
    return {
        "space": [640, 360], "shape": "square",
        "pictures": {"backdrop": "room_back", "sheet_a": "room_parts", "sheet_b": "room_marks"},
        "font": {"name": "body", "index": 0},
        "cuts_a": [[0, 0, TILE, TILE]] + [[TILE * i, 0, TILE, TILE] for i in range(1, 11)]
                  + [[TILE * 11, 0, 6, 6], [TILE * 11 + 6, 0, 6, 6]],
        "cuts_b": [[TILE * i, 0, TILE, TILE] for i in range(3)],
        "lists": [{"still": 1 + k, "frames": [1 + k, 6 + k]} for k in range(5)],
        "board": board,
        "flash_pictures": {"lit": 1, "hit": 1},
        "lights": {"places": [[320 + 24 * i, ROW_Y[4] + 12] for i in range(4)],
                   "lit": [[320 + 24 * i, ROW_Y[4] + 12] for i in range(4)], "off": 11, "on": 12, "cycle": 16},
        "columns": columns,
        "picks": picks,
        "zones": [{"area": [12, ROW_Y[b], 540, ROW_Y[b] + BAND_H - 1], "name": BAY_NAMES[b]} for b in range(BAYS)],
        "zone_name": {"x": 20, "width": 600, "y": 300, "colour": E["white"]},
        "listing": {"at": [20, 300], "step": 12, "colour": E["white"], "shown_colour": E["white"],
                    "separator": "  "},
        "tip": {"x": 20, "y": 300, "width": 600, "step": 12, "lines": 3, "name_colour": E["amber"],
                "colour": E["white"], "empty": "Empty socket",
                "empty_about": "Nothing is fitted here. Click to fit a spare part."},
        "spare_count": {"colour": E["white"], "fill": E["navy_3"]},
        "leave_actions": ["flight.engine_room"],
    }


def write_layout(out):
    target = os.path.join(out, "layouts", "engine_room.json")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "w") as written:
        json.dump(layout(), written, indent=1)
        written.write("\n")
    print("layouts/engine_room.json", os.path.getsize(target), "bytes")
