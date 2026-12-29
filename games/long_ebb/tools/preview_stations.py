"""Pictures of the three stations' models, to look at.

    preview_stations.py <game dir> <out dir>

Writes for each station (lectern, anvil, shepherd) into <out dir>, which is not shipped:

    station_<name>_views.png   the whole station four ways: from its side, from off its bow, from off its
                               stern and end on, lit by its place's sun and, below, from its night side
    station_<name>_dock.png    its dock from 6,000 units off (six of the tug's lengths), a box of the tug's
                               size lying at the dock's mark, and the same with its hit boxes drawn in outline
    station_<name>_boxes.png   the whole station with its hit boxes drawn in outline, from its side and end on

It reads the shipped files (models/<name>_station.glb, content/stations.json) and draws them itself, as the
game's software painter draws a mesh: flat triangles, a depth for every pixel, no smoothing; a face's colour is
the palette entry its material's run has for how far it faces the light (tools/bodies3d.md). Needs numpy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import bodies3d as M
import preview_bodies3d as V
import stations as T

P = M.P
SKY = (5, 5, 14)
NEAR = 1e-4


def view(eye, at, up=(0.0, 1.0, 0.0)):
    """The axes of an eye at `eye` that looks at `at`: right, up, ahead."""
    ahead = M.unit(np.asarray(at, dtype=np.float64) - eye)
    right = M.unit(np.cross(up, ahead))
    return np.stack([right, np.cross(ahead, right), ahead])


def cut(tri, colour):
    """A triangle of the eye's space, cut to what lies ahead of it."""
    ahead = tri[:, 2] > NEAR
    if ahead.all():
        return [(tri, colour)]
    if not ahead.any():
        return []
    out = []
    for k in range(3):
        a, b = tri[k], tri[(k + 1) % 3]
        if ahead[k]:
            out.append(a)
        if ahead[k] != ahead[(k + 1) % 3]:
            out.append(a + (b - a) * (NEAR - a[2]) / (b[2] - a[2]))
    return [(np.array([out[0], out[k], out[k + 1]]), colour) for k in range(1, len(out) - 1)]


def paint(picture, depth, tris, colours, eye, at, focal, up=(0.0, 1.0, 0.0)):
    """Draws triangles (the model's axes) of the given colours as the eye sees them; `focal` is in pixels."""
    axes = view(np.asarray(eye, dtype=np.float64), at, up)
    high, wide = depth.shape
    seen = (tris - np.asarray(eye, dtype=np.float64)) @ axes.T
    for tri, colour in (piece for k in range(len(seen)) for piece in cut(seen[k], colours[k])):
        d = tri[:, 2]
        x = wide / 2 - focal * tri[:, 0] / d          # (the model's +x is to the left of an eye that looks along +z)
        y = high / 2 - focal * tri[:, 1] / d
        x0, x1 = max(0, int(np.floor(x.min()))), min(wide - 1, int(np.ceil(x.max())))
        y0, y1 = max(0, int(np.floor(y.min()))), min(high - 1, int(np.ceil(y.max())))
        if x0 > x1 or y0 > y1:
            continue
        area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(area) < 1e-9:                          # (both sides of a face are drawn: the game draws both of a
            continue                                  # model that is not closed, as the glass of the Sesh's domes)
        px, py = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        wa = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area
        wb = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area
        wc = 1 - wa - wb
        deep = 1.0 / (wa / d[0] + wb / d[1] + wc / d[2])
        part = depth[y0:y1 + 1, x0:x1 + 1]
        on = (wa >= 0) & (wb >= 0) & (wc >= 0) & (deep < part)
        part[on] = deep[on]
        picture[y0:y1 + 1, x0:x1 + 1][on] = colour


def lit(tris, runs, light):
    """Each triangle's colour, lit from the way `light`."""
    normal = M.unit(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]))
    towards = (normal * M.unit(light)).sum(-1)
    return [P["colours"][V.step(run, t)] for run, t in zip(runs, towards)]


def corners(box, unit):
    """The eight corners of a hit box (content/stations.json) in the model's axes."""
    half = np.array(box["size"], dtype=np.float64) / 2
    middle = np.array(box["from"], dtype=np.float64) + half
    right, ahead, up = T.turn_of(*(np.array(box.get("turn", (0, 0, 0))) / 65536.0 * 2 * np.pi)).T
    out = []
    for n in range(8):
        p = middle + (1 if n & 1 else -1) * half[0] * right + (1 if n & 2 else -1) * half[1] * ahead + \
            (1 if n & 4 else -1) * half[2] * up
        out.append(np.array([-p[0], p[2], p[1]]) * unit)
    return out


def outline(image, boxes, unit, eye, at, focal, colour, up=(0.0, 1.0, 0.0)):
    """Draws the edges of hit boxes over a picture."""
    axes = view(np.asarray(eye, dtype=np.float64), at, up)
    pen = ImageDraw.Draw(image)
    wide, high = image.size
    for box in boxes:
        c = [(q - np.asarray(eye, dtype=np.float64)) @ axes.T for q in corners(box, unit)]
        for a in range(8):
            for bit in (1, 2, 4):
                b = a | bit
                if b == a or c[a][2] < NEAR or c[b][2] < NEAR:
                    continue
                pen.line([(wide / 2 - focal * c[a][0] / c[a][2], high / 2 - focal * c[a][1] / c[a][2]),
                          (wide / 2 - focal * c[b][0] / c[b][2], high / 2 - focal * c[b][1] / c[b][2])], fill=colour)


def block(low, high):
    """The twelve triangles of a box between two corners of the model's axes."""
    c = [np.array([(high if n & 1 else low)[0], (high if n & 2 else low)[1], (high if n & 4 else low)[2]]) for n in range(8)]
    quads = ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3))
    return np.array([[c[q[0]], c[q[i]], c[q[i + 1]]] for q in quads for i in (1, 2)])


def main():
    game, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(game, "content", "stations.json"), encoding="utf-8") as f:
        record = json.load(f)
    for name in T.NAMES:
        body = record[name]
        unit = body["body_radius"]
        tris, runs, _ = V.read(game, body["model"])
        # (the record's light is as a ship sees it: x to its right; the model's +x is its left)
        light = np.array([0.55, 0.45, 0.7])
        day, night = lit(tris, runs, light), lit(tris, runs, -light)
        size, far, focal = 420, 6.0, 210 * 6.0 / 1.08
        eyes = (((far, 0.0, 0.0), (0, 1, 0)), ((far * 0.62, far * 0.3, far * 0.72), (0, 1, 0)),
                ((far * 0.62, far * 0.3, -far * 0.72), (0, 1, 0)), ((0.0, 0.0, far), (0, 1, 0)))
        sheet = np.zeros((2 * size, 4 * size, 3), dtype=np.uint8)
        sheet[:] = SKY
        for row, colours in enumerate((day, night)):
            for col, (eye, up) in enumerate(eyes):
                picture = sheet[row * size:(row + 1) * size, col * size:(col + 1) * size]
                paint(picture, np.full((size, size), np.inf), tris, colours, eye, (0, 0, 0), focal, up)
        Image.fromarray(sheet).save(os.path.join(out, "station_%s_views.png" % name))
        # its hit boxes, in outline over the whole of it
        scale = body["hull_unit"] / unit
        sheet = np.zeros((2 * size, 4 * size, 3), dtype=np.uint8)
        sheet[:] = SKY
        big = 2 * size
        for col, (eye, up) in enumerate((eyes[0], eyes[3])):
            picture = sheet[:, col * big:(col + 1) * big]
            paint(picture, np.full((big, big), np.inf), tris, day, eye, (0, 0, 0), 2 * focal, up)
        image = Image.fromarray(sheet)
        for col, (eye, up) in enumerate((eyes[0], eyes[3])):
            part = image.crop((col * big, 0, (col + 1) * big, big))
            outline(part, body["hull"], scale, eye, (0, 0, 0), 2 * focal, (90, 255, 120), up)
            image.paste(part, (col * big, 0))
        image.save(os.path.join(out, "station_%s_boxes.png" % name))
        # its dock from 6,000 units off the mark: outward of the mouth, a little to one side and above
        at = body["dock"]["at"]
        tug = np.array([[-at[0], at[2], at[1]]], dtype=np.float64) / unit
        # (the tug lies nose inward: 1,040 long along the body's x, 430 wide along its y, 373 high; in a bay at a
        # station's foot its length is along the body's z)
        at_foot = body["dock"]["turn"][1] != 0
        half = np.array([215.0, 520.0, 186.0] if at_foot else [520.0, 186.0, 215.0]) / unit
        hull = block(tug[0] - half, tug[0] + half)
        grey = lit(hull, [[P["ramps"]["paint"][0] + k for k in (2, 5, 8, 10, 12)]] * len(hull), light)
        mark = tug[0]
        eye = mark + np.array([-2200.0, -5400.0, 1500.0] if at_foot else [-5400.0, 1500.0, 2200.0]) / unit
        wide, high = 960, 540
        sheet = np.zeros((high, 2 * wide, 3), dtype=np.uint8)
        sheet[:] = SKY
        both = np.concatenate([tris, hull])
        for col in range(2):
            picture = sheet[:, col * wide:(col + 1) * wide]
            paint(picture, np.full((high, wide), np.inf), both, day + grey, eye, mark, 700.0)
        image = Image.fromarray(sheet)
        part = image.crop((wide, 0, 2 * wide, high))
        outline(part, body["hull"], scale, eye, mark, 700.0, (90, 255, 120))
        image.paste(part, (wide, 0))
        image.save(os.path.join(out, "station_%s_dock.png" % name))
        print(name)


if __name__ == "__main__":
    main()
