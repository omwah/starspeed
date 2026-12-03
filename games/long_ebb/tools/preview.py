"""Draws each model from three angles and twice close up, flat-shaded in its base colours, as PNG
contact sheets.

    python3 tools/preview.py OUT_DIR [name ...]

Writes OUT_DIR/<name>.png (three-quarter, side and top views and two larger close views, each model filling its cells),
OUT_DIR/sheet.png (all of them) and OUT_DIR/lineup.png (all from above at one scale). With the tug and the hornet
among them it also writes OUT_DIR/tug_cradle.png (the tug from three angles with the hornet seated in its cradle,
at the place content/ships.json marks) and OUT_DIR/tug_panel.png (the tug from above beside the engine room's
panel, pictures/room_back.png, both with the stern to the left and the port side up).
Needs numpy and Pillow. The base colours are used as display values, as the game's own flat
painter uses them.
"""

import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb_read  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ["hammer", "spark", "skiff", "kite", "gnat", "hornet", "maul", "hail_buoy", "bolt", "tug"]
BACK = (54, 56, 60)
CELL = (420, 320)


def rotation(yaw, pitch):
    """Turns the model by `yaw` about its up axis, then tips it by `pitch`, for a camera that looks
    along -z of the result with +x to the right and +y up."""
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    return rx @ ry


# Three-quarter from astern and above; from the side (nose to the right); from above (nose up).
VIEWS = [("three-quarter", rotation(145, 25)), ("side", rotation(90, 0)),
         ("top", np.array([[-1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]]))]


def draw(parts, turn, size, scale=None, centre=None):
    width, height = size
    light = np.array([0.35, 0.6, 0.72])
    light /= np.linalg.norm(light)
    turned = [np.array(p["points"]) @ turn.T for p in parts]
    every = np.concatenate(turned)
    lo, hi = every.min(axis=0), every.max(axis=0)
    if scale is None:
        scale = 0.86 * min(width / max(hi[0] - lo[0], 1e-6), height / max(hi[1] - lo[1], 1e-6))
    if centre is None:
        centre = (lo + hi) / 2
    picture = np.zeros((height, width, 3), dtype=np.uint8)
    picture[:] = BACK
    depth = np.full((height, width), -np.inf)
    for part, points in zip(parts, turned):
        sx = (points[:, 0] - centre[0]) * scale + width / 2
        sy = height / 2 - (points[:, 1] - centre[1]) * scale
        sz = points[:, 2]
        for a, b, c in part["triangles"]:
            normal = np.cross(points[b] - points[a], points[c] - points[a])
            length = np.linalg.norm(normal)
            if length < 1e-12 or normal[2] <= 0:
                continue
            shade = 0.35 + 0.65 * max(0.0, float(normal @ light) / length)
            colour = [min(255, round(v * shade * 255)) for v in part["colour"]]
            x0, x1 = max(int(min(sx[a], sx[b], sx[c])), 0), min(int(max(sx[a], sx[b], sx[c])) + 1, width - 1)
            y0, y1 = max(int(min(sy[a], sy[b], sy[c])), 0), min(int(max(sy[a], sy[b], sy[c])) + 1, height - 1)
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            area = (sx[b] - sx[a]) * (sy[c] - sy[a]) - (sx[c] - sx[a]) * (sy[b] - sy[a])
            if abs(area) < 1e-9:
                continue
            w0 = ((sx[b] - gx) * (sy[c] - gy) - (sx[c] - gx) * (sy[b] - gy)) / area
            w1 = ((sx[c] - gx) * (sy[a] - gy) - (sx[a] - gx) * (sy[c] - gy)) / area
            w2 = 1 - w0 - w1
            z = w0 * sz[a] + w1 * sz[b] + w2 * sz[c]
            window = depth[y0:y1 + 1, x0:x1 + 1]
            inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0) & (z > window)
            window[inside] = z[inside]
            picture[y0:y1 + 1, x0:x1 + 1][inside] = colour
    return Image.fromarray(picture)


# Close views, drawn larger under the three: from ahead and above, and from astern and below.
CLOSE = [("close, from ahead", rotation(-35, 20)), ("close, from below astern", rotation(150, -28))]
CLOSE_CELL = (CELL[0] * len(VIEWS) // len(CLOSE), 440)


def sheet_of(name, parts):
    sheet = Image.new("RGB", (CELL[0] * len(VIEWS), CELL[1] + CLOSE_CELL[1]), BACK)
    for i, (_, turn) in enumerate(VIEWS):
        sheet.paste(draw(parts, turn, CELL), (CELL[0] * i, 0))
    for i, (_, turn) in enumerate(CLOSE):
        sheet.paste(draw(parts, turn, CLOSE_CELL), (CLOSE_CELL[0] * i, CELL[1]))
    pen = ImageDraw.Draw(sheet)
    count = sum(len(p["triangles"]) for p in parts)
    pen.text((6, 4), "%s  %d triangles" % (name, count), fill=(230, 230, 230))
    for i, (label, _) in enumerate(VIEWS):
        pen.text((CELL[0] * i + 6, CELL[1] - 16), label, fill=(150, 150, 160))
    for i, (label, _) in enumerate(CLOSE):
        pen.text((CLOSE_CELL[0] * i + 6, sheet.height - 16), label, fill=(150, 150, 160))
    return sheet


def row(models, width, height, note):
    """The models from above at one scale, nose up, side by side, with their names and lengths."""
    top = VIEWS[2][1]  # it shows +x to the left, so the row is laid out towards -x
    gap = 0.04 * sum(max(p[0] for part in parts for p in part["points"]) * 2 for parts in models.values())
    moved, middles, x = [], [], 0.0
    for parts in models.values():
        xs = [p[0] for part in parts for p in part["points"]]
        shift = x - max(xs)
        for part in parts:
            moved.append(dict(part, points=[(p[0] + shift, p[1], p[2]) for p in part["points"]]))
        middles.append(shift + (max(xs) + min(xs)) / 2)
        x -= max(xs) - min(xs) + gap
    every = np.array([p for part in moved for p in part["points"]])
    lo, hi = every.min(axis=0), every.max(axis=0)
    scale = min(0.94 * width / (hi[0] - lo[0]), 0.80 * height / (hi[2] - lo[2]))
    centre = np.array([-(lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2 - 0.06 * height / scale, 0.0])
    picture = draw(moved, top, (width, height), scale, centre)
    pen = ImageDraw.Draw(picture)
    ends = [0.0, 0.0, 0.0]  # where the last label on each of three lines ends
    for (name, parts), middle in zip(models.items(), middles):
        zs = [p[2] for part in parts for p in part["points"]]
        label = "%s  %.1f m" % (name, max(zs) - min(zs))
        left = width / 2 + (-middle - centre[0]) * scale - pen.textlength(label) / 2
        line = next((i for i in range(3) if ends[i] + 12 < left), 0)
        ends[line] = left + pen.textlength(label)
        pen.text((left, height - 54 + 16 * line), label, fill=(235, 235, 235))
    bar = 10.0 if scale * 10 < width / 4 else 1.0
    pen.line([(16, 30), (16 + bar * scale, 30)], fill=(235, 235, 235), width=3)
    pen.text((16, 8), "%s   bar: %d m" % (note, bar), fill=(235, 235, 235))
    return picture


def lineup(models, width, height):
    """All of them at one scale, and below them the small ones again, larger."""
    small = {n: p for n, p in models.items()
             if max(q[2] for part in p for q in part["points"]) - min(q[2] for part in p for q in part["points"]) < 8}
    rows = [row(models, width, height, "all, at one scale")]
    if small and len(small) < len(models):
        rows.append(row(small, width, height // 2, "the tug's own craft and the shot, at one larger scale"))
    sheet = Image.new("RGB", (width, sum(r.height for r in rows)), BACK)
    y = 0
    for r in rows:
        sheet.paste(r, (0, y))
        y += r.height
    return sheet


def seated(models):
    """The tug's parts with the hornet's added where the tug's cradle is marked."""
    with open(os.path.join(ROOT, "content", "ships.json"), encoding="utf-8") as f:
        at = json.load(f)["ships"]["tug"]["marks"]["cradle"]
    craft = [dict(part, points=[(p[0] + at[0], p[1] + at[1], p[2] + at[2]) for p in part["points"]])
             for part in models["hornet"]]
    return list(models["tug"]) + craft


def cradle_sheet(models):
    """The tug with the hornet in its cradle: from ahead and below, from the side and below, and from below."""
    parts = seated(models)
    views = [("from ahead and below, the hornet in its cradle", rotation(-28, -24)),
             ("from the port side and below", rotation(-80, -16)),
             ("from below, the bow to the right", np.array([[0, 0, 1.0], [-1.0, 0, 0], [0, -1.0, 0]]))]
    cell = (840, 560)
    sheet = Image.new("RGB", (cell[0] * len(views), cell[1]), BACK)
    pen = ImageDraw.Draw(sheet)
    for i, (label, turn) in enumerate(views):
        sheet.paste(draw(parts, turn, cell), (cell[0] * i, 0))
        pen.text((cell[0] * i + 6, cell[1] - 16), label, fill=(200, 200, 210))
    return sheet


def panel_sheet(models):
    """The tug from above, the stern to the left and the port side up, over the engine room's panel laid the
    same way: each bay of the panel is the fitting above it."""
    above = np.array([[0, 0, 1.0], [1.0, 0, 0], [0, 1.0, 0]])
    width = 1400
    top = draw(models["tug"], above, (width, 620))
    panel = Image.open(os.path.join(ROOT, "pictures", "room_back.png")).convert("RGB")
    # (The room is the upper 437 of the panel's 540 units: the rest is the console under it.)
    panel = panel.crop((0, 0, panel.width, panel.height * 437 // 540))
    panel = panel.resize((width, panel.height * width // panel.width))
    sheet = Image.new("RGB", (width, top.height + panel.height), BACK)
    sheet.paste(top, (0, 0))
    sheet.paste(panel, (0, top.height))
    pen = ImageDraw.Draw(sheet)
    pen.text((6, 4), "the tug from above: stern left, port side up", fill=(235, 235, 235))
    pen.text((6, top.height + 4), "the engine room's panel: DRIVE, POWER, LANCE (top), SCREENS, EYES", fill=(235, 235, 235))
    return sheet


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    names = sys.argv[2:] or NAMES
    os.makedirs(out, exist_ok=True)
    models = {n: glb_read.read(os.path.join(ROOT, "models", n + ".glb")) for n in names}
    sheets = []
    for name, parts in models.items():
        sheet = sheet_of(name, parts)
        sheet.save(os.path.join(out, name + ".png"))
        sheets.append(sheet)
    whole = Image.new("RGB", (sheets[0].width, sum(s.height for s in sheets)), BACK)
    for i, s in enumerate(sheets):
        whole.paste(s, (0, i * sheets[0].height))
    whole.save(os.path.join(out, "sheet.png"))

    lineup(models, 2400, 760).save(os.path.join(out, "lineup.png"))
    extra = 0
    if "tug" in models and "hornet" in models:
        cradle_sheet(models).save(os.path.join(out, "tug_cradle.png"))
        panel_sheet(models).save(os.path.join(out, "tug_panel.png"))
        extra = 2
    print("wrote", len(sheets) + 2 + extra, "pictures to", out)


main()
