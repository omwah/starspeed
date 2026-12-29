"""Makes the pack's files from the renders of tools/render/render.py. Needs numpy and Pillow.

    python3 tools/sheets.py <renders>            (the folder render.py was given)

    rooms/tiles/quay.png, .tsj          the tile sheets, 64 by 48 pixels a tile, in full colour with their soft shadows,
    ... chandlery, workshop             and the tilesets by which the Tiled editor and the import know them. Each piece
                                        (a door, a barrel, a counter's end) is whole in the sheet, one stamp in Tiled
    tools/pieces.json                   where each piece is, and what of it a thing covers: tools/tiled_rooms.py's
    sprites/captain, maren, tide_clock, key, fire (.png, .json) and sprites/lantern.ase

The sprites are in full colour, as the rooms are: their edges and their shadows are soft. Then run backdrops.py and
tiled_rooms.py, and import the maps.
"""
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(os.path.dirname(os.path.abspath(__file__)), "render")]

import numpy as np
from PIL import Image

import aseio
from view import ANGLE, DEPTH, TILE, UNIT, WALL

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RENDERS = sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__)
TW, TH = TILE
COLUMNS = 20
FLOOR = UNIT * DEPTH                 # a unit of floor depth, in pixels
FOOT = WALL * TH                     # where the wall meets the floor
FRONT_ROW = 15 if WALL > 7 else 14   # the row under the furniture in the middle of the floor

SHOP = ["floor_by_wall", "floor_pool", "wall_plain", "wall_brace", "door_quay", "door_workshop", "window_harbour",
        "lamp_wall", "shelf_jars", "shelf_rope", "shelf_ship", "counter_left", "counter_middle", "counter_right", "table",
        "chair", "stool", "drawers", "rug", "barrel", "barrels", "crates", "paddles", "bucket", "rope_coil", "lantern",
        "bell", "books"] + ["loft_stores", "loft_goods"] * (WALL > 7) + ["ship_hung"] * (WALL > 8)
WORK = ["sfloor", "sfloor_fire", "swall_plain", "swall_door", "swall_window", "swall_lamp", "pegboard", "wall_shelf",
        "stove", "bench", "anvil", "grindstone", "logs", "shavings"]
QUAY = ["quay", "cart", "landing"]
# The things that stand on the floor or the counter: a map's hotspots, holes and walk-behinds follow their shapes.
STANDING = ["barrels", "barrel", "crates", "table", "chair", "stool", "rope_coil", "bucket", "bell", "bench", "anvil",
            "grindstone", "cart", "landing"]


def load(name):
    return np.asarray(Image.open(os.path.join(RENDERS, name + ".png")).convert("RGBA")).astype("f4") / 255


def is_shadow(a):
    return (a[..., :3].max(-1) < .06) & (a[..., 3] < .97)


# ---- the pieces and their sheets ----------------------------------------------------------------------------------

def soft(a):
    """A soft shadow faded out before the piece's sides, where it would be cut off."""
    a, x, dark = a.copy(), np.arange(a.shape[1]), is_shadow(a)
    fade = np.clip(np.minimum(x, a.shape[1] - 1 - x) / 24, 0, 1)[None].repeat(a.shape[0], 0)
    a[..., 3][dark] *= fade[dark]
    a[..., 3][a[..., 3] < 1.5 / 255] = 0
    a[..., :3][a[..., 3] == 0] = 0
    return a


def glow(name, across, deep, colour, reach):
    """Light on the floor: three strips of it side by side, brighter round a place `deep` units from the wall."""
    a = np.concatenate([load(name)] * 3, 1)
    h, w = a.shape[:2]
    y, x = np.mgrid[:h, :w]
    r = np.hypot((x - w * across) / (w * min(across, 1 - across)), (y - deep * FLOOR) / (reach * FLOOR))
    g = np.clip(1 - r * r, 0, 1) ** 1.5
    a[..., :3] = np.clip(a[..., :3] * (1 + g[..., None] * np.array(colour)), 0, 1)
    return a


def lamp(name):
    """A wall with its lamp lit, the light faded out at the sides so that a plain wall may stand beside it."""
    lit, out = load(name + "_1"), load(name + "_0")
    x = np.arange(out.shape[1])
    fade = np.clip(np.minimum(x, len(x) - 1 - x) / 40, 0, 1)[None, :, None]
    out[..., :3] = np.clip(out[..., :3] + (lit[..., :3] - out[..., :3]) * fade, 0, 1)
    return out


def piece(name):
    if name == "floor_pool":         # the light of the lamp on the table
        return glow("floor_by_wall", .5, ((FRONT_ROW - 1.5) * TH - FOOT) / FLOOR, (.42, .24, .06), 4.2)
    if name == "sfloor_fire":        # the light of the stove's fire
        return glow("sfloor", .42, 2.7, (.55, .24, .03), 3.2)
    return soft(lamp(name) if name in ("lamp_wall", "swall_lamp") else load(name))


def extent(a):
    """The box about a thing, its shadow left out: x, y, width and height."""
    there = (a[..., 3] > .9) & ~is_shadow(a)
    ys = np.flatnonzero(there.sum(1) > 3)
    xs = np.flatnonzero(there[ys[0]:ys[-1] + 1].any(0))
    return [int(v) for v in (xs[0], ys[0], xs[-1] + 1 - xs[0], ys[-1] + 1 - ys[0])]


def runs(row, gap=3):
    """The stretches of a row that are there, as (first, past the last); gaps and stretches under `gap` left out."""
    edges = np.flatnonzero(np.diff(np.concatenate([[0], row.astype(int), [0]])))
    out = []
    for a, b in edges.reshape(-1, 2).tolist():
        if out and a - out[-1][1] < gap:
            out[-1] = (out[-1][0], b)
        else:
            out.append((a, b))
    return [r for r in out if r[1] - r[0] >= gap]


def simpler(line, off=1.2):
    """A side of a shape, (y, x) from the top down, without the corners that are less than `off` pixels from it."""
    if len(line) < 3:
        return line
    (y0, x0), (y1, x1) = line[0], line[-1]
    far, k = max((abs(x - x0 - (x1 - x0) * (y - y0) / max(1, y1 - y0)), i) for i, (y, x) in enumerate(line))
    return [line[0], line[-1]] if far < off else simpler(line[:k + 1], off)[:-1] + simpler(line[k:], off)


def shapes(a):
    """What a thing covers, its shadow left out, as polygons that leave open what one sees through: under a table,
    between a stool's legs. Each goes down the rows until the thing parts in two there, or two parts of it meet."""
    there = (a[..., 3] >= .5) & ~is_shadow(a)
    open_, done = [], []
    for y in range(there.shape[0] + 1):
        now = runs(there[y]) if y < there.shape[0] else []
        meets = lambda r, s: r[0] < s[1] and s[0] < r[1]
        going, fresh = [], []
        for r in now:
            over = [p for p in open_ if meets(p[-1][1], r)]
            on = over[0] if len(over) == 1 and sum(meets(over[0][-1][1], q) for q in now) == 1 else None
            # (A jump of a side, a table's top over its leg, begins another shape too: sides stay simple.)
            if on and max(abs(on[-1][1][0] - r[0]), abs(on[-1][1][1] - r[1])) <= 6:
                on.append((y, r))
                going.append(on)
            else:
                fresh.append([(y, r)])
        done += [p for p in open_ if not any(p is q for q in going)]
        open_ = going + fresh
    out = []
    for p in done:
        if sum(r[1] - r[0] for _, r in p) < 24:
            continue
        end = p[-1][0] + 1
        left = simpler([(y, r[0]) for y, r in p] + [(end, p[-1][1][0])])
        right = simpler([(y, r[1]) for y, r in p] + [(end, p[-1][1][1])])
        out.append([(x, y) for y, x in left] + [(x, y) for y, x in right[::-1]])
    return out


def write_json(path, doc, **how):
    with open(os.path.join(ROOT, path), "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(doc, **how) + "\n")
    print("wrote", path)


def write_sheet(sheet, names, found):
    """The tallest piece first, each in the first place it fits, and each piece's place put in `found`."""
    art = {n: piece(n) for n in names}
    taken, where = set(), {}
    for n in sorted(names, key=lambda n: (-art[n].shape[0], names.index(n))):
        h, w = art[n].shape[0] // TH, art[n].shape[1] // TW
        row = 0
        while n not in where:
            for c in range(COLUMNS - w + 1):
                cells = {(row + j, c + i) for j in range(h) for i in range(w)}
                if not cells & taken:
                    where[n] = (c, row, w, h)
                    taken |= cells
                    break
            row += 1
    rows = max(r + h for _, r, _, h in where.values())
    out = np.zeros((rows * TH, COLUMNS * TW, 4), "f4")
    for n, (c, r, w, h) in where.items():
        out[r * TH:(r + h) * TH, c * TW:(c + w) * TW] = art[n]
        used = [[int(art[n][j * TH:(j + 1) * TH, i * TW:(i + 1) * TW, 3].any()) for i in range(w)] for j in range(h)]
        found[n] = {"sheet": sheet, "at": [c, r], "size": [w, h], "cells": ["".join(map(str, u)) for u in used]}
        if n in STANDING:
            found[n]["box"], found[n]["shapes"] = extent(art[n]), shapes(art[n])
    os.makedirs(os.path.join(ROOT, "rooms/tiles"), exist_ok=True)
    Image.fromarray((out * 255 + .5).astype("u1")).save(os.path.join(ROOT, "rooms/tiles", sheet + ".png"), optimize=True)
    print("wrote rooms/tiles/%s.png: %d by %d" % (sheet, COLUMNS * TW, rows * TH))
    write_json("rooms/tiles/%s.tsj" % sheet, {
        "columns": COLUMNS, "image": sheet + ".png", "imageheight": rows * TH, "imagewidth": COLUMNS * TW, "margin": 0,
        "name": sheet, "spacing": 0, "tilecount": rows * COLUMNS, "tiledversion": "1.12.2", "tileheight": TH,
        "tilewidth": TW, "type": "tileset", "version": "1.10"}, indent=1)
    return rows * COLUMNS


# ---- the sprites --------------------------------------------------------------------------------------------------

def figure(a):
    """A frame as it is drawn: a soft shadow faded out before the frame's sides and its foot."""
    a = soft(a)
    y, dark = np.arange(a.shape[0]), is_shadow(a)
    fade = np.clip((a.shape[0] - 1 - y) / 14, 0, 1)[:, None].repeat(a.shape[1], 1)
    a[..., 3][dark] *= fade[dark]
    out = (a * 255 + .5).astype("u1")
    out[out[..., 3] < 2] = 0
    return out


def write_sprite(name, frames, origin, ticks, tags, hit="pixels", **more):
    h, w = frames[0].shape[:2]
    across = min(len(frames), 15)
    sheet = np.zeros((-(-len(frames) // across) * h, across * w, 4), "u1")
    listed = []
    for i, a in enumerate(frames):
        x, y = i % across * w, i // across * h
        sheet[y:y + h, x:x + w] = a
        listed.append({"cut": [x, y, w, h], "origin": list(origin), "ticks": ticks[i]})
    Image.fromarray(sheet).save(os.path.join(ROOT, "sprites", name + ".png"), optimize=True)
    rest = {"tags": tags, **more, "hit": hit}
    text = '{\n  "format": 1,\n  "sheet": "%s.png",\n  "frames": [\n' % name
    text += ",\n".join("    " + json.dumps(f) for f in listed) + "\n  ],\n"
    text += ",\n".join('  "%s": %s' % (key, "{\n" + ",\n".join("    %s: %s" % (json.dumps(k), json.dumps(v))
                                                               for k, v in value.items()) + "\n  }"
                                       if isinstance(value, dict) else json.dumps(value)) for key, value in rest.items())
    json.loads(text + "\n}\n")
    with open(os.path.join(ROOT, "sprites", name + ".json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text + "\n}\n")
    print("wrote sprites/%s.json and its sheet" % name)


def run(first, last, **more):
    return {"from": first, "to": last, **more}


BREATH = [26] * 8                                             # three seconds: the arms barely move
TALK = [10, 8, 8, 8, 9, 12, 40, 30, 10, 9, 9, 60]             # one small turn of the hand, held, and a rest


def write_sprites(shots):
    tags, ticks = {}, []
    for at, facing in ((0, "s"), (32, "n"), (64, "e")):
        for tag, a, b in (("stand", 0, 7), ("walk", 8, 19), ("talk", 20, 31)):
            tags["%s_%s" % (tag, facing)] = run(at + a, at + b, **({"mirror_as": tag + "_w"} if facing == "e" else {}))
        ticks += BREATH + [6] * 12 + TALK
    head = {"head": {"at": [64, 34]}}
    write_sprite("captain", shots["captain"], (64, 228), ticks, tags, points=head)
    write_sprite("maren", shots["maren"], (64, 228), BREATH + TALK + [8] * 7 + [9] * 6 + [16] * 10 + [7] * 10,
                 {"idle": run(0, 7), "talk": run(8, 19), "turn": run(20, 32, repeat=1), "shelf": run(33, 42),
                  "back": run(20, 32, direction="reverse", repeat=1), "nod": run(43, 52, repeat=1)},
                 events={"nod": {"52": "pleased"}}, points=head)
    write_sprite("tide_clock", shots["clock"], (44, 226), [70] + [9] * 4 + [6] * 8 + [12, 10, 12, 10],
                 {"stopped": run(0, 0), "winding": run(1, 4, repeat=2), "running": run(5, 12),
                  "chime": run(13, 16, repeat=3)}, events={"chime": {"13": "chime"}}, points={"head": {"at": [44, 4]}})
    write_sprite("key", shots["key"], (16, 5), [70], {"idle": run(0, 0)})
    write_sprite("fire", shots["fire"], (40, 54), [8] * 4 + [6] * 4, {"low": run(0, 3), "high": run(4, 7)}, hit="box")
    lantern = shots["siglantern"]
    h, w = lantern[0].shape[:2]
    aseio.write_rgba(os.path.join(ROOT, "sprites/lantern.ase"), w, h, [(1000, [r.tobytes() for r in a]) for a in lantern],
                     tags=[(n, i, i, 0, 0) for i, n in enumerate(("dark", "red", "green", "white"))],
                     slices=[("origin", [(0, 28, 72, 1, 1, None)]), ("head", [(0, 28, 4, 1, 1, None)])])
    print("wrote sprites/lantern.ase")


def main():
    found = {}
    tiles = {sheet: write_sheet(sheet, names, found) for sheet, names in (("quay", QUAY), ("chandlery", SHOP), ("workshop", WORK))}
    with open(os.path.join(HERE, "pieces.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write('{\n "angle": %s, "floor": %s, "wall": %d, "front_row": %d,\n "columns": %d, "tile": [%d, %d], "tiles": %s,\n'
                % (json.dumps(ANGLE), json.dumps(round(FLOOR, 4)), WALL, FRONT_ROW, COLUMNS, TW, TH, json.dumps(tiles)))
        f.write(' "pieces": {\n%s\n }\n}\n' % ",\n".join("  %s: %s" % (json.dumps(n), json.dumps(p)) for n, p in found.items()))
    print("wrote tools/pieces.json")
    write_sprites({name: [figure(load(form % i)) for i in range(count)] for name, form, count in (
        ("captain", "captain_%03d", 96), ("maren", "maren_%03d", 53), ("clock", "clock_%02d", 17), ("key", "key_%03d", 1),
        ("fire", "fire_%03d", 8), ("siglantern", "siglantern_%03d", 4))})


if __name__ == "__main__":
    main()
