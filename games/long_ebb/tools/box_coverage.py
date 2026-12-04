"""Measures how closely the boxes of content/hit_boxes.json hug the models they stand for.

    python3 tools/box_coverage.py            # prints the table
    python3 tools/box_coverage.py --check    # exits 1 if a model has under 90 % of its surface inside its boxes, over its
                                             # share of boxes' volume empty, a box side under 20 units, or over 64 boxes

For each model that the fights give boxes (the craft and tug of the player's side, the missile, the launched craft and
each enemy fleet's ships), the boxes are read as the fights read them (game units, the fight's axes, rounded to whole
units) and the model's mesh is brought to the same size and axes. Two numbers follow:

    points   the share of points sampled over the mesh's triangles (a point every 0.4 of a voxel, not only the corners)
             that lie inside a box (a box counts a point on its face);
    empty    the share of the boxes' volume (their union) that holds none of the solid mesh.

The solid mesh is a 64 x 64 x 64 voxel fill: the triangles are sampled finely enough to mark every cell that they
touch, the cells that the outside cannot reach through unmarked cells are filled, and a cell of a box counts as solid
if it is marked or filled. Thin parts (a fin, a keel) count whole in any cell they touch, so a box around only a fin
is nearly full. A box on a flat plate that is wider than the plate is thick has empty space above and below it, and
that is what the second number sees.

Needs numpy (a run without it exits 77, which ctest reads as skipped).
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

try:
    import numpy as np
except ImportError:
    print("numpy is not installed: the coverage is not measured")
    sys.exit(77)

import fight_tables as F  # noqa: E402
import glb_read  # noqa: E402

GRID = 64
MIN_POINTS = 0.90
MAX_EMPTY = 0.40
# The least a box side may be (game units) and the most boxes a model may have (the fight file's own limit is 64).
MIN_SIDE = 20
MAX_BOXES = 64
# Models whose boxes cannot reach MAX_EMPTY: what they are made of is thin plates (sails, wings, fins) set slanted, and
# a box that is axis-aligned has air about a slanted plate however it is cut (a model with 40 boxes still has half its
# box volume empty). Each holds the most air its boxes now have, so that they cannot get looser; a model that gets
# under MAX_EMPTY is dropped from here.  (The values are what was measured, rounded up, and a point over.)
LOOSE = {"hornet": 0.74, "missile": 0.79, "maul": 0.43, "kite": 0.81, "spark": 0.44, "skiff": 0.80}


def uses():
    """The models that have boxes, as (label, model, fraction of the model's own size in game units, boxes)."""
    with open(os.path.join(ROOT, "content", "hit_boxes.json"), encoding="utf-8") as f:
        record = json.load(f)
    out = []
    seen = set()
    for number, (name, model, fraction) in enumerate(F.PLAYER_SIDE):
        boxes = record["player"][number]
        if boxes and (model, fraction) not in seen:
            seen.add((model, fraction))
            out.append((name, model, fraction, boxes))
    for number, fleet in F.SPECIES.items():
        for model, boxes in zip(F.FLEETS[fleet], record["species"][number]):
            out.append((model, model, F.ENEMY, boxes))
    return out


def mesh_of(model, fraction):
    """The points and triangles of a model in game units and the fight's axes (x across, y ahead, z up)."""
    scale = F.SCALE * fraction
    points, triangles = [], []
    for part in glb_read.read(os.path.join(ROOT, "models", model + ".glb")):
        base = len(points)
        points += [(p[0] * scale, p[2] * scale, p[1] * scale) for p in part["points"]]
        triangles += [tuple(base + i for i in t) for t in part["triangles"]]
    return np.array(points, dtype=float), np.array(triangles, dtype=int)


def surface_samples(points, triangles, step):
    """Points over every triangle of a mesh, one about every 0.4 of a voxel (`step`), corners and edges included."""
    out = []
    for tri in triangles:
        a, b, c = points[tri]
        n = int(np.ceil(max(np.linalg.norm(b - a), np.linalg.norm(c - b), np.linalg.norm(a - c)) / (step * 0.4))) + 1
        u, v = np.meshgrid(np.linspace(0, 1, n + 1), np.linspace(0, 1, n + 1))
        keep = u + v <= 1 + 1e-9
        u, v = u[keep][:, None], v[keep][:, None]
        out.append(a + u * (b - a) + v * (c - a))
    return np.concatenate(out)


def solid_cells(samples, low, step):
    """The 64-cube voxel fill of a mesh: a boolean grid of the cells that a sampled surface point lies in or that the
    surface encloses."""
    marked = np.zeros((GRID,) * 3, dtype=bool)
    cell = np.clip(np.floor((samples - low) / step).astype(int), 0, GRID - 1)
    marked[cell[:, 0], cell[:, 1], cell[:, 2]] = True
    # Whatever the outside cannot reach through unmarked cells is inside.
    outside = np.zeros_like(marked)
    for axis in range(3):
        for index in (0, GRID - 1):
            sl = [slice(None)] * 3
            sl[axis] = index
            outside[tuple(sl)] = True
    outside &= ~marked
    while True:
        grown = outside.copy()
        grown[1:, :, :] |= outside[:-1, :, :]
        grown[:-1, :, :] |= outside[1:, :, :]
        grown[:, 1:, :] |= outside[:, :-1, :]
        grown[:, :-1, :] |= outside[:, 1:, :]
        grown[:, :, 1:] |= outside[:, :, :-1]
        grown[:, :, :-1] |= outside[:, :, 1:]
        grown &= ~marked
        if (grown == outside).all():
            break
        outside = grown
    return ~outside


def measure(model, fraction, boxes):
    """(share of surface points inside the boxes, share of the boxes' volume that is empty, box count, thinnest side)."""
    points, triangles = mesh_of(model, fraction)
    lows = np.array([b["from"] for b in boxes], dtype=float)
    highs = lows + np.array([b["size"] for b in boxes], dtype=float)
    low = np.minimum(points.min(axis=0), lows.min(axis=0))
    high = np.maximum(points.max(axis=0), highs.max(axis=0))
    step = float((high - low).max()) / GRID
    low = low - 0.5 * (step * GRID - (high - low))  # centre the cube on the model
    eps = 1e-6
    samples = surface_samples(points, triangles, step)
    inside = np.zeros(len(samples), dtype=bool)
    for lo, hi in zip(lows, highs):
        inside |= ((samples >= lo - eps) & (samples <= hi + eps)).all(axis=1)
    solid = solid_cells(samples, low, step)
    axes = [low[i] + step * (np.arange(GRID) + 0.5) for i in range(3)]
    centres = np.stack(np.meshgrid(*axes, indexing="ij"), axis=-1)
    boxed = np.zeros((GRID,) * 3, dtype=bool)
    for lo, hi in zip(lows, highs):
        boxed |= ((centres >= lo) & (centres <= hi)).all(axis=-1)
    volume = int(boxed.sum())
    empty = float((boxed & ~solid).sum()) / volume if volume else 1.0
    thinnest = int(min(min(b["size"]) for b in boxes))
    return float(inside.mean()), empty, len(boxes), thinnest


def main():
    check = "--check" in sys.argv
    bad = []
    print("%-14s %-10s %5s %8s %8s %5s" % ("use", "model", "boxes", "points", "empty", "side"))
    for label, model, fraction, boxes in uses():
        points, empty, count, side = measure(model, fraction, boxes)
        print("%-14s %-10s %5d %7.1f%% %7.1f%% %5d" % (label, model, count, 100 * points, 100 * empty, side))
        if points < MIN_POINTS or empty > LOOSE.get(label, MAX_EMPTY) or side < MIN_SIDE or count > MAX_BOXES:
            bad.append(label)
    if bad:
        print("fails: boxes too far from the mesh, too thin or too many: " + ", ".join(bad))
    elif check:
        print("every model is within its bounds (%.0f %% of points inside, at most %.0f %% empty; %s looser, see LOOSE)"
              % (100 * MIN_POINTS, 100 * MAX_EMPTY, ", ".join(LOOSE)))
    sys.exit(1 if check and bad else 0)


if __name__ == "__main__":
    main()
