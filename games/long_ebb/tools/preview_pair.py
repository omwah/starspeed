"""The seven arrivals as the cockpit's window would show them with a world and a sun, to look at.

    preview_pair.py <game dir> <out.png>

Writes one picture, which is not shipped: for each system the cockpit's window (832 x 330 at one
pixel to a unit) as a level ship at heading 0 would see it at rest, with the world's disc where the
game puts it and the sun's disc where tools/bodies_pair.md asks for it, and at Harbour the ark's
disc, the place's second body, where that contract puts it (the game does not draw it yet); an
eighth window with Harbour nine tenths of the way in on arrival (smaller, and half open under the
ordered fade); and under them the ark's model through one turn.

This draws the discs itself. A disc is drawn as
`cockpit_compositor::disc` draws one (bodies.py's `disc`: the circle of the picture, the nearest
pixel, entry 0 clear, the 4 x 4 ordered fade), the sun first, the world over it and a second body
over the world. A direction is
put on the window as the game's projection puts a point: 416 pixels across and 312 down to a unit
of slope (the layout's focal length of 832, halved, and three quarters of that up and down). The
world's direction is the one the game takes today (one of `directions` in content/cockpit.json by
the FNV-1a sum of the system's name in lower case); the sun's is worked out from it by the rule of
tools/bodies_pair.md. The ark is drawn as preview_bodies3d.py draws a model. Needs numpy and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import bodies as B
import bodies3d as M
import preview_bodies3d as V
import quantise as Q

WINDOW = (832, 330)
FOCAL = 832
SKY = (5, 6, 14)


def fnv(name):
    total = 2166136261
    for ch in name.encode("ascii"):
        total = ((total ^ ch) * 16777619) & 0xFFFFFFFF
    return total


def unit(v):
    n = math.sqrt(sum(k * k for k in v))
    return [k / n for k in v]


def sun_direction(d, degrees):
    """The way to the sun from the way to the world, in the world's axes (x across, y ahead, z up):
    turned `degrees` to the left of a level ship that faces the world."""
    d = unit(d)
    right = [d[1], -d[0], 0.0]                              # (d x up, with up (0, 0, 1))
    right = unit(right) if abs(d[0]) + abs(d[1]) > 1e-9 else [1.0, 0.0, 0.0]
    t = math.radians(degrees)
    return [math.cos(t) * d[k] - math.sin(t) * right[k] for k in range(3)]


def on_window(d):
    """Where a direction falls in the window of a level ship at heading 0, or None behind it."""
    if d[1] <= 0:
        return None
    return ((WINDOW[0] - 1) // 2 + int(FOCAL / 2 * d[0] / d[1]), (WINDOW[1] - 1) // 2 - int(FOCAL * 3 / 8 * d[2] / d[1]))


def paste(view, picture, radius, x, y, fade=16):
    """A disc into a window, cut at the window's edges."""
    d = B.disc(picture, radius, fade)
    high, wide = view.shape[:2]
    for row in range(d.shape[0]):
        py = y - radius + row
        if not 0 <= py < high:
            continue
        for col in np.nonzero(d[row])[0]:
            px = x - radius + col
            if 0 <= px < wide:
                view[py, px] = Q.to_rgb(d[row, col:col + 1])[0]


def window(game, scenery, pair, place, part=1.0, fade=16):
    """One window: `part` is how far the arrival has gone (1: at rest)."""
    view = np.zeros((WINDOW[1], WINDOW[0], 3), dtype=np.uint8)
    view[...] = SKY
    for u, v, w, _ in B.numbers(fnv(place) % 9973, 420):
        view[int(v * (WINDOW[1] - 1)), int(u * (WINDOW[0] - 1))] = (50 + int(150 * w),) * 3
    far = scenery["distances"]
    distance = far["arrival"] + (far["resting"] - far["arrival"]) * part
    d = scenery["directions"][fnv(place) % len(scenery["directions"])]
    degrees = pair["sun"].get("offsets", {}).get(place, pair["sun"]["offset_degrees"])
    spots = []
    for folder, radius, way in ((pair["sun"]["folder"], pair["sun"]["body_radius"], sun_direction(d, degrees)),
                                (pair["world"]["folder"], pair["world"]["body_radius"], unit(d))):
        at = on_window(way)
        size = max(2, int(radius * FOCAL / distance))
        spots.append((at, size))
        if at:
            paste(view, Q.read_indexed(os.path.join(game, "pictures", folder, place + ".png")), size, at[0], at[1], fade)
    # the place's second body, over the world: it lies `place` from the world's middle, so it is
    # nearer than the world, and its way and its distance from the ship are its own
    second = pair.get("second", {}).get("places", {}).get(place)
    if second:
        way, far_off = second_from_ship(d, distance, second["place"])
        at = on_window(way) if far_off > 0 else None
        size = max(2, int(second["body_radius"] * FOCAL / far_off)) if far_off > 0 else 0
        spots.append((at, size))
        if at:
            paste(view, Q.read_indexed(os.path.join(game, "pictures", pair["second"]["folder"], second["picture"] + ".png")),
                  size, at[0], at[1], fade)
    return view, spots, degrees


def second_from_ship(d, distance, place):
    """The way from the ship to a second body and how far off it is, the ship `distance` from the
    world's middle the way `d` (the world's axes): the body lies `place` from the world's middle,
    to the right, upward and towards the ship as a level ship that faces the world has them."""
    d = unit(d)
    right = [d[1], -d[0], 0.0]
    right = unit(right) if abs(d[0]) + abs(d[1]) > 1e-9 else [1.0, 0.0, 0.0]
    above = [right[1] * d[2] - right[2] * d[1], right[2] * d[0] - right[0] * d[2], right[0] * d[1] - right[1] * d[0]]
    v = [(distance - place[2]) * d[k] + place[0] * right[k] + place[1] * above[k] for k in range(3)]
    if distance <= place[2]:
        return v, 0.0
    return unit(v), math.sqrt(sum(k * k for k in v))


def main():
    game, out = sys.argv[1], sys.argv[2]
    with open(os.path.join(game, "content", "cockpit.json"), encoding="utf-8") as f:
        scenery = json.load(f)["scenery"]
    with open(os.path.join(game, "tools", "scenery_next.json"), encoding="utf-8") as f:
        pair = json.load(f)["scenery"]
    gap, head = 12, 20
    turn = 208
    wide = 2 * WINDOW[0] + 3 * gap
    high = 4 * (WINDOW[1] + head + gap) + head + turn + 2 * gap
    sheet = np.zeros((high, wide, 3), dtype=np.uint8)
    sheet[...] = (22, 24, 34)
    words = []
    shows = [(place, 1.0, 16) for place in M.PLACES] + [("harbour", 0.9, 8)]
    for at, (place, part, fade) in enumerate(shows):
        x, y = gap + (at % 2) * (WINDOW[0] + gap), gap + (at // 2) * (WINDOW[1] + head + gap) + head
        view, spots, degrees = window(game, scenery, pair, place, part, fade)
        sheet[y:y + WINDOW[1], x:x + WINDOW[0]] = view
        (sun_at, sun_r), (world_at, world_r) = spots[:2]
        words.append((x, y - head + 3, "%s%s: the world at %s, radius %d; its sun %d degrees to its left at %s, radius %d%s" % (
            place.capitalize(), "" if part == 1.0 else ", nine tenths of the way in, the fade half open",
            world_at, world_r, degrees, sun_at, sun_r,
            "; the ark at %s, radius %d" % spots[2] if len(spots) > 2 else "")))
    # the ark's model through one turn, as the pack lights it
    top = 4 * (WINDOW[1] + head + gap) + gap + head
    strip = np.zeros((turn, wide - 2 * gap, 3), dtype=np.uint8)
    strip[...] = SKY
    depth = np.full(strip.shape[:2], np.inf)
    frames = 8
    for k in range(frames):
        V.draw(strip, depth, game, "harbour", 100, (k + 0.5) * strip.shape[1] / frames, turn / 2, angle=2 * np.pi * k / frames,
               second=True)
    sheet[top:top + turn, gap:gap + strip.shape[1]] = strip
    words.append((gap, top - head + 3, "the model `ark` through one turn about its mast from where the pack sets it, lit from the left "
                  "(the pack lets her lie still: turn_seconds 0)"))
    picture = Image.fromarray(sheet)
    pen = ImageDraw.Draw(picture)
    for x, y, text in words:
        pen.text((x, y), text, fill=(200, 205, 220))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    picture.save(out)
    print(out)


if __name__ == "__main__":
    main()
