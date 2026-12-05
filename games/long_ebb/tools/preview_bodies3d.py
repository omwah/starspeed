"""Pictures of the far-off bodies' models, to look at: a contact sheet and a turning strip.

    preview_bodies3d.py <game dir> <out dir>

Writes <out dir>/bodies3d_sheet.png (the seven places: the disc the cockpit draws today, the model
lit from the left at the disc's resting size, the model as the pack would turn and light it at
twice that, and the model as the game's painter shades a mesh today) and
<out dir>/bodies3d_turn.png (two places through one turn). Neither is shipped.

The game does not draw these models yet, so this draws them itself, the way the game's software
painter draws a mesh (flat triangles, a depth for every pixel, a pixel drawn where its middle is
covered, no smoothing), from the distance the body rests at. A face's colour is the palette entry
its material's `ramp` has for how far it faces the light (bodies3d.md says how); the last row
instead multiplies the material's base colour by 0.35 + 0.65 x how far it faces the light, as the
painter does today. Needs numpy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import bodies as B
import bodies3d as M
import glb_read
import quantise as Q

P = M.P
REST = 83                 # the disc's radius at rest, in the cockpit's units
FAR = 10.0                # how many of its own radii off the body rests (`resting` over `body_radius`)
SKY = (5, 5, 14)
LEFT = (-0.85, 0.3, 0.42)  # the sheet's light: from the left, a little above and before


def read(game, name):
    """A model's triangles (T x 3 x 3), each one's colour run and each one's base colour."""
    tris, runs, base = [], [], []
    for part in glb_read.read(os.path.join(game, "models", name + ".glb")):
        points = np.array(part["points"], dtype=np.float64)
        for t in part["triangles"]:
            tris.append(points[list(t)])
            runs.append(part["extras"]["ramp"])
            base.append(part["colour"])
    return np.array(tris), runs, np.array(base)


def turned(tris, angle):
    """Triangles turned about the model's +y: what faces the ship goes to its right."""
    c, s = np.cos(angle), np.sin(angle)
    x, y, z = tris[..., 0], tris[..., 1], tris[..., 2]
    return np.stack([c * x + s * z, y, -s * x + c * z], -1)


def step(run, towards):
    """The entry of a colour run a face shows: its first turned from the light, then the others in
    equal steps as it turns to face it."""
    if len(run) == 1 or towards <= 0:
        return run[0]
    return run[1 + min(len(run) - 2, int(towards * (len(run) - 1)))]


def draw(picture, depth, game, place, radius, cx, cy, angle=0.0, light=None, plain=False):
    """Draws a place's models into `picture` (H x W x 3), its middle at (cx, cy), the picture's
    circle `radius` pixels: turned by `angle`, lit from `light` (as the ship sees it; None: the
    pack's own), in the colour runs or, `plain`, as the painter shades a mesh today."""
    look = M.LOOKS[place]
    frame = M.Frame(look["axis"])
    if light is None or look["light"] == "eye":
        light = look["light"]
    to_light = np.array([0.0, 0.0, 1.0]) if isinstance(light, str) else M.unit(light)
    high, wide = depth.shape
    for name, turns in ((place, True), (look.get("still"), False)):
        if not name:
            continue
        tris, runs, base = read(game, name)
        seen = frame.seen(turned(tris, angle) if turns else tris)
        normal = M.unit(np.cross(seen[:, 1] - seen[:, 0], seen[:, 2] - seen[:, 0]))
        towards = (normal * to_light).sum(-1)
        far = FAR - seen[..., 2]
        sx = cx + radius * FAR * seen[..., 0] / far
        sy = cy - radius * FAR * seen[..., 1] / far
        for k in range(len(seen)):
            if plain:
                colour = np.clip(base[k] * min(1.0, 0.35 + 0.65 * max(0.0, towards[k])), 0, 1) * 255
            else:
                colour = P["colours"][step(runs[k], towards[k])]
            x, y, d = sx[k], sy[k], far[k]
            x0, x1 = max(0, int(np.floor(x.min()))), min(wide - 1, int(np.ceil(x.max())))
            y0, y1 = max(0, int(np.floor(y.min()))), min(high - 1, int(np.ceil(y.max())))
            if x0 > x1 or y0 > y1:
                continue
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(area) < 1e-9:
                continue
            px, py = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            wa = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area
            wb = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area
            wc = 1 - wa - wb
            deep = wa * d[0] + wb * d[1] + wc * d[2]
            part = depth[y0:y1 + 1, x0:x1 + 1]
            on = (wa >= 0) & (wb >= 0) & (wc >= 0) & (deep < part)
            part[on] = deep[on]
            picture[y0:y1 + 1, x0:x1 + 1][on] = colour


def sky(high, wide, seed):
    out = np.zeros((high, wide, 3), dtype=np.uint8)
    out[:] = SKY
    for u, v, w, _ in B.numbers(seed, wide * high // 2600):
        out[int(v * (high - 1)), int(u * (wide - 1))] = (60 + int(150 * w),) * 3
    return out


def sheet(game, path):
    cell, head = 2 * (2 * REST + 1) + 12, 26
    rows = [("the disc today", 2 * REST + 13), ("the model, lit from the left, at the disc's size", 2 * REST + 13),
            ("the model as the pack turns and lights it, at two pixels to a unit", cell),
            ("the model as the painter shades a mesh today (no colour runs), lit from the left", 2 * REST + 13)]
    high = sum(head + h for _, h in rows) + 22
    picture = sky(high, cell * len(M.PLACES), 5)
    depth = np.full(picture.shape[:2], np.inf)
    tops, y = [], 22
    for _, h in rows:
        tops.append(y + head)
        y += head + h
    for at, place in enumerate(M.PLACES):
        cx = at * cell + cell // 2
        disc = B.disc(Q.read_indexed(os.path.join(game, "pictures", "bodies", place + ".png")), REST, 16)
        part = picture[tops[0] + 6:tops[0] + 6 + disc.shape[0], cx - REST:cx - REST + disc.shape[1]]
        part[disc != 0] = Q.to_rgb(disc)[disc != 0]
        draw(picture, depth, game, place, REST, cx + 0.5, tops[1] + 6 + REST + 0.5, light=LEFT)
        draw(picture, depth, game, place, 2 * REST + 1, cx + 0.5, tops[2] + cell // 2 + 0.5)
        draw(picture, depth, game, place, REST, cx + 0.5, tops[3] + 6 + REST + 0.5, light=LEFT, plain=True)
    out = Image.fromarray(picture)
    pen = ImageDraw.Draw(out)
    for at, place in enumerate(M.PLACES):
        pen.text((at * cell + cell // 2 - 3 * len(place), 5), place, fill=(230, 230, 220))
    for (words, _), top in zip(rows, tops):
        pen.text((8, top - head + 8), words, fill=(150, 160, 190))
    out.save(path)


def strip(game, path, places=("lectern", "shepherd"), frames=8):
    cell = 2 * (2 * REST + 1) + 12
    picture = sky(cell * len(places), cell * frames, 9)
    depth = np.full(picture.shape[:2], np.inf)
    for row, place in enumerate(places):
        for k in range(frames):
            draw(picture, depth, game, place, 2 * REST + 1, k * cell + cell // 2 + 0.5, row * cell + cell // 2 + 0.5,
                 angle=2 * np.pi * k / frames)
    out = Image.fromarray(picture)
    pen = ImageDraw.Draw(out)
    for row, place in enumerate(places):
        for k in range(frames):
            pen.text((k * cell + 8, row * cell + 6), "%s, %d/%d of a turn" % (place, k, frames), fill=(150, 160, 190))
    out.save(path)


def main():
    game, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    sheet(game, os.path.join(out, "bodies3d_sheet.png"))
    strip(game, os.path.join(out, "bodies3d_turn.png"))
    print(os.path.join(out, "bodies3d_sheet.png"))
    print(os.path.join(out, "bodies3d_turn.png"))


if __name__ == "__main__":
    main()
