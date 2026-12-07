"""Paints the sprites of a blow: what is shown where a shot, a missile or a ram strikes (the tug's own
hull and screens, and the hulls and screens of what the tug strikes).

    damage_art.py <game dir>           # pictures/hit_effects.png and pictures/hit_effects.cuts.json
    damage_art.py <game dir> --check   # exits 1 if the two files are not what this would write

Everything is drawn here, in code, straight onto the game's palette (no renders, and no chance but numpy's
seeded generator: two runs give the same bytes). A strip is a row of frames of one size, the place of the
blow in the middle of each, entry 0 clear round what is drawn:

  taken.spark    a light blow on the tug's hull: a white-hot core, sparks that cool from gold to red, and
                 the scorch they leave
  taken.breach   a heavy blow on it: the flash, the plating cracked through (the cracks hot, then black),
                 chips of the tug's paint thrown off, smoke
  taken.vent     a loop for a holed part: gas blown out of a split in the plating
  taken.shield   the tug's screen taking a blow: a ring of the interface's cyan running out over the facets
  dealt.spark, dealt.breach, dealt.shield   the same done to another ship, in the ember's golds, bare
                 steel and the cold light of ice
  dealt.glance   a shot turned aside by armour: a grey flash, chips off to one side and the scuff

and the pieces a destroyed ship breaks into, sixteen frames of 32 x 32 each (the game draws a burst's flash,
its shell of gas and its sparks itself, in the colours rules/fight_effects.json names):

  burst.plate.a, .b, .c   a piece of hull plating turning over once about an axis of its own, lit from the
                 upper left: bare steel outside, dark inside, a bright line when it is edge on
  burst.spar     a length of frame turning end over end
  burst.ember    a piece that glows: white hot with a halo, then gold, orange and a dull red (not a loop:
                 its frames are its cooling)

`rules/fight_effects.json` may name a strip as a look's `picture`, or as a burst's pieces;
tools/pictures.md, "The sprites of a blow", says which strip is meant for which look, and what a repaint
must keep. Needs numpy and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import quantise as Q

P = Q.pal()
SHEET_W, SHEET_H = 1024, 672
FRAMES = 8
TURN_FRAMES = 16  # the frames of a piece of a destroyed ship
BAYER = (Q.BAYER8 + 0.5) / 64.0


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, int(step)))


def run(name, steps):
    return [ramp(name, s) for s in steps]


WHITE = ramp("grey", 15)
# From the hottest to the coolest: what a blow on the tug burns in (the warning's reds under the gold, as the
# drawn looks of rules/fight_effects.json are), and what a blow on another ship burns in (the ember's own run).
HOT_TAKEN = [WHITE] + run("glow", (31, 28, 25, 22)) + run("stop", (7, 6, 5, 4, 3, 2, 1))
HOT_DEALT = [WHITE] + run("glow", (31, 29, 27, 24, 21, 18, 15, 13, 11, 9, 7))
SCREEN_TAKEN = run("signal", (15, 14, 13, 12, 11, 10, 9, 8, 6, 4))
SCREEN_DEALT = run("ice", (15, 14, 13, 12, 11, 10, 9, 8, 6, 4))
CHIP = [WHITE] + run("grey", (14, 13, 12, 11, 10, 9, 8, 7, 6))
GAS = run("ice", (15, 14, 13, 12)) + run("grey", (12, 11, 10, 9, 8, 7))
SOOT = run("grey", (0, 1, 2))
SMOKE = run("grey", (9, 8, 7, 6, 5, 4))
PAINT = run("paint", (4, 7, 10, 13))  # a chip of the tug's paint: its shade, its face, its lit edge, its glint
STEEL = run("steel", (3, 7, 11, 14))
# A piece of a destroyed ship: its plating from the darkest it shows to the brightest, the inside of it, the rib
# drawn across it, and a glowing piece from white heat down to a dull red.
PLATE = run("steel", (4, 5, 6, 7, 8, 9, 10, 11, 12))
INSIDE = run("grey", (2, 3, 4, 5, 6))
EDGE = ramp("steel", 14)
EMBER = [WHITE] + run("glow", (31, 29, 27, 25, 23, 21, 19, 17, 15, 13, 11, 9, 8, 7, 6))


def grid(n):
    y, x = np.mgrid[0:n, 0:n]
    c = (n - 1) / 2.0
    return x - c, y - c


def dither(n):
    return np.tile(BAYER, (n // 8 + 1, n // 8 + 1))[:n, :n]


def put_heat(a, heat, colours, soft=0.35, least=0.04):
    """Lays a field of heat (0 to 1) on a frame: the hottest in the first colour, the coolest in the last,
    and below `soft` an ordered pattern of drawn and clear pixels, thinner as it cools."""
    n = a.shape[0]
    sel = (heat > least) & ((heat >= soft) | (heat > dither(n) * soft))
    step = np.clip(((1.0 - heat) * len(colours)).astype(np.int32), 0, len(colours) - 1)
    a[sel] = np.array(colours, dtype=np.uint8)[step][sel]


def put_veil(a, cover, colours, depth=None):
    """Lays something thin (smoke, soot, gas): `cover` (0 to 1) is the share of pixels drawn, by the same
    ordered pattern; `depth` (0 to 1, `cover` if not given) picks the colour, the first for the deepest."""
    n = a.shape[0]
    depth = cover if depth is None else depth
    sel = cover > dither(n)
    step = np.clip(((1.0 - depth) * len(colours)).astype(np.int32), 0, len(colours) - 1)
    a[sel] = np.array(colours, dtype=np.uint8)[step][sel]


def stamp(buf, x, y, value, r=0):
    """The greatest of what is there and `value`, at a point of a frame (0, 0 its middle), `r` pixels round."""
    n = buf.shape[0]
    px, py = int(round(x + (n - 1) / 2.0)), int(round(y + (n - 1) / 2.0))
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if dx * dx + dy * dy <= r * r and 1 <= px + dx < n - 1 and 1 <= py + dy < n - 1:
                buf[py + dy, px + dx] = max(buf[py + dy, px + dx], value)


def stroke(buf, points, v0, v1, r=0):
    """A line through `points`, its value running from v0 at the first to v1 at the last."""
    lengths = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(points, points[1:])]
    total = sum(lengths) or 1.0
    done = 0.0
    for (a, b), length in zip(zip(points, points[1:]), lengths):
        for k in range(int(length * 2) + 1):
            t = k / max(1.0, length * 2)
            stamp(buf, a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t,
                  v0 + (v1 - v0) * (done + length * t) / total, r)
        done += length


def jagged(rng, angle, length, step=5.0, wander=0.45, start=0.0):
    """A crack: a broken line from `start` pixels off the middle, out along `angle`."""
    points = [(math.cos(angle) * start, math.sin(angle) * start)]
    a, at = angle, start
    while at < length:
        a = angle + (rng.random() - 0.5) * 2 * wander
        d = min(step * (0.6 + 0.8 * rng.random()), length - at + 0.01)
        points.append((points[-1][0] + math.cos(a) * d, points[-1][1] + math.sin(a) * d))
        at += d
    return points


def blot(n, rng, radius, lobes=(5, 9)):
    """A ragged round patch: for each pixel how deep it is inside (1 at the middle, 0 at the edge and beyond)."""
    x, y = grid(n)
    ang = np.arctan2(y, x)
    p1, p2 = rng.random() * 6.28, rng.random() * 6.28
    edge = radius * (1.0 + 0.16 * np.sin(ang * lobes[0] + p1) + 0.10 * np.sin(ang * lobes[1] + p2))
    return np.clip(1.0 - np.hypot(x, y) / edge, 0, 1)


def shard(a, cx, cy, size, turn, colours):
    """A chip of plating: a four-sided flake, lit along its upper left, dark along its lower right."""
    n = a.shape[0]
    c = (n - 1) / 2.0
    corners = []
    for k, (r, w) in enumerate(((1.0, 0.0), (0.55, 1.45), (0.9, 3.0), (0.6, 4.5))):
        corners.append((c + cx + math.cos(turn + w) * size * r, c + cy + math.sin(turn + w) * size * r))
    img = Image.new("L", (n, n), 0)
    ImageDraw.Draw(img).polygon(corners, fill=255)
    m = np.array(img) > 0
    m[0, :] = m[-1, :] = m[:, 0] = m[:, -1] = False
    up = np.zeros_like(m)
    up[1:, 1:] = m[:-1, :-1]
    down = np.zeros_like(m)
    down[:-1, :-1] = m[1:, 1:]
    a[m] = colours[1]
    a[m & ~down] = colours[0]
    a[m & ~up] = colours[2]
    if size >= 5:
        a[m & ~up & ((np.indices(m.shape).sum(axis=0) % 5) == 0)] = colours[3]


def sparks(n, rng, count, reach, t, fan=None, tail=0.45):
    """The heat of `count` sparks at frame t: each a streak flying out, slowing and cooling as it goes."""
    buf = np.zeros((n, n))
    u = (t + 1) / float(FRAMES)
    for _ in range(count):
        ang = rng.random() * 6.2832 if fan is None else fan[0] + (rng.random() - 0.5) * fan[1]
        far = reach * (0.45 + 0.55 * rng.random())
        dies = 0.55 + 0.45 * rng.random()
        bend = (rng.random() - 0.5) * 0.5
        if u > dies:
            continue
        at = far * (1.0 - (1.0 - u) ** 2)
        back = max(0.0, at - far * tail * (1.0 - u) - 1.5)
        head = 1.0 - 0.75 * (u / dies) ** 1.5
        a0, a1 = ang + bend * back / reach, ang + bend * at / reach
        stroke(buf, [(math.cos(a0) * back, math.sin(a0) * back), (math.cos(a1) * at, math.sin(a1) * at)],
               head * 0.45, head)
    return buf


def flash(n, radius, spikes, turn):
    """A burst: a hot disc with rays, 1 at its middle."""
    x, y = grid(n)
    ang = np.arctan2(y, x)
    r = np.hypot(x, y)
    edge = radius * (1.0 + 0.35 * np.maximum(0, np.cos(ang * spikes + turn)) ** 6)
    return np.clip(1.15 - r / np.maximum(edge, 0.01), 0, 1) * (edge > 0.5)


def frame_clear(a):
    a[0, :] = a[-1, :] = a[:, 0] = a[:, -1] = 0
    return a


def spark_strip(hot, seed):
    """A light blow on a hull, 64 x 64: flash, sparks, and the scorch with its hot pits cooling."""
    n, out = 64, []
    soot = blot(n, np.random.default_rng(seed + 1), 9.5)
    pits = np.random.default_rng(seed + 2)
    pit_at = [(math.cos(w) * d, math.sin(w) * d) for w, d in
              ((pits.random() * 6.28, 1.5 + pits.random() * 5.0) for _ in range(7))]
    for t in range(FRAMES):
        u = t / float(FRAMES - 1)
        a = np.zeros((n, n), dtype=np.uint8)
        if t >= 1:  # the scorch spreads under the flash and stays
            grown = np.clip(soot * (1.6 if t < 3 else 1.0) - (0.35 if t == 1 else 0.0), 0, 1)
            put_veil(a, np.clip(grown * 3.2, 0, 1) * (1.0 - 0.25 * max(0.0, u - 0.6) / 0.4), SOOT,
                     np.clip(grown * 1.6, 0, 1))
            glow = np.zeros((n, n))
            for x, y in pit_at:
                stamp(glow, x, y, 0.95 - 0.95 * u, 1 if t < 4 else 0)
            put_heat(a, glow, hot, soft=0.0, least=0.12)
        put_heat(a, sparks(n, np.random.default_rng(seed), 11, 27.0, t), hot, soft=0.0, least=0.1)
        if t < 4:
            put_heat(a, flash(n, (13.0, 10.0, 6.0, 2.5)[t], 6, seed) * (1.0, 0.92, 0.8, 0.7)[t], hot)
        out.append(frame_clear(a))
    return out


def breach_strip(hot, chips, seed):
    """A heavy blow on a hull, 128 x 128: the flash, the plating cracked through, chips thrown off, smoke."""
    n, out = 128, []
    rng = np.random.default_rng(seed)
    turn0 = rng.random() * 6.28
    cracks = [jagged(rng, turn0 + k * 6.2832 / 7 + (rng.random() - 0.5) * 0.5, 22.0 + rng.random() * 22.0, 6.0, 0.5, 3.0)
              for k in range(7)]
    twigs = []
    for c in cracks[::2]:
        at = c[len(c) // 2]
        twigs.append([at] + [(at[0] + p[0], at[1] + p[1]) for p in
                             jagged(rng, math.atan2(at[1], at[0]) + (0.9 if rng.random() < 0.5 else -0.9),
                                    9.0 + rng.random() * 7.0, 4.0, 0.4)[1:]])
    soot = blot(n, rng, 24.0, (6, 11))
    flakes = [(rng.random() * 6.2832, 26.0 + rng.random() * 30.0, 3.0 + rng.random() * 4.5, rng.random() * 6.28,
               (rng.random() - 0.5) * 2.4) for _ in range(9)]
    puffs = [(rng.random() - 0.5, rng.random(), 5.0 + rng.random() * 5.0) for _ in range(10)]
    for t in range(FRAMES):
        u = t / float(FRAMES - 1)
        a = np.zeros((n, n), dtype=np.uint8)
        x, y = grid(n)
        if t >= 3:  # smoke, rising off the hole and thinning
            v = (t - 3) / 4.0
            cover = np.zeros((n, n))
            for side, lag, size in puffs:
                rise = (v + lag * 0.5) * 34.0
                px, py = side * (10.0 + rise * 0.7) + rise * 0.25, -6.0 - rise
                cover = np.maximum(cover, np.clip(1.0 - np.hypot(x - px, y - py) / (size + rise * 0.22), 0, 1))
            put_veil(a, cover * (0.85 - 0.5 * v), SMOKE, cover * (1.0 - 0.6 * v))
        if t >= 1:  # the scorch, then the cracks through it
            grown = np.clip(soot * (0.55 + 0.45 * min(1.0, t / 3.0)) * 1.4, 0, 1)
            put_veil(a, np.clip(grown * 3.0, 0, 1), SOOT, np.clip(grown * 1.5, 0, 1))
            reach = min(1.0, t / 2.5)
            dark, glow = np.zeros((n, n)), np.zeros((n, n))
            for c in cracks + twigs:
                part = c[:max(2, int(round(len(c) * reach)))]
                stroke(dark, part, 1.0, 1.0, 1 if c in cracks and t >= 2 else 0)
                stroke(glow, part, max(0.0, 1.0 - 1.15 * u), max(0.0, 0.7 - 1.3 * u), 1 if t < 5 else 0)
            core = np.zeros((n, n))
            for c in cracks:
                stroke(core, c[:max(2, int(round(len(c) * reach)))], 1.0, 1.0, 0)
            put_heat(a, glow, hot, soft=0.0, least=0.1)
            a[(core > 0) & (t >= 3)] = SOOT[0]
            a[(dark > 0) & (glow <= 0.1)] = SOOT[0]
            hole = np.hypot(x, y) < 4.5
            a[hole] = SOOT[0]
            if t < 6:
                put_heat(a, np.where(hole & (np.hypot(x, y) > 2.8), 0.9 - 0.9 * u, 0.0), hot, soft=0.0, least=0.1)
        for ang, far, size, turn, spin in flakes:  # the chips, tumbling out
            v = (t + 0.5) / FRAMES
            at = far * (1.0 - (1.0 - v) ** 1.7)
            if t >= 1 and size * (1.0 - 0.45 * v) >= 1.6 and at < 58:
                shard(a, math.cos(ang) * at, math.sin(ang) * at, size * (1.0 - 0.45 * v), turn + spin * t, chips)
        put_heat(a, sparks(n, np.random.default_rng(seed + 5), 22, 58.0, t, tail=0.35), hot, soft=0.0, least=0.1)
        if t < 4:
            put_heat(a, flash(n, (30.0, 24.0, 14.0, 6.0)[t], 8, seed) * (1.0, 0.95, 0.85, 0.7)[t], hot)
        out.append(frame_clear(a))
    return out


def vent_strip(hot, seed):
    """A holed part venting, 64 x 64, a loop: a split in the plating and the gas blown out of it."""
    n, out = 64, []
    rng = np.random.default_rng(seed)
    split = jagged(rng, 0.35, 9.0, 3.0, 0.5) [::-1][:-1] + jagged(rng, 0.35 + math.pi, 9.0, 3.0, 0.5)
    way = -1.15  # the gas goes up and a little to the right
    puffs = [(k / 9.0 + rng.random() * 0.05, (rng.random() - 0.5) * 0.5, 0.8 + 0.4 * rng.random()) for k in range(9)]
    for t in range(FRAMES):
        a = np.zeros((n, n), dtype=np.uint8)
        x, y = grid(n)
        cover, depth = np.zeros((n, n)), np.zeros((n, n))
        for lag, off, size in puffs:
            ph = (t / float(FRAMES) + lag) % 1.0
            d = 3.0 + ph * 24.0
            px, py = math.cos(way + off * ph) * d, math.sin(way + off * ph) * d
            near = np.clip(1.0 - np.hypot(x - px, y - py) / ((2.2 + ph * 9.5) * size), 0, 1)
            cover = np.maximum(cover, near * (1.0 - ph) ** 0.8)
            depth = np.maximum(depth, near * (1.0 - ph))
        put_veil(a, np.clip(cover * 1.5, 0, 1), GAS, np.clip(depth * 1.3, 0, 1))
        dark, glow = np.zeros((n, n)), np.zeros((n, n))
        stroke(dark, split, 1.0, 1.0, 1)
        stroke(glow, split, 0.5, 0.5, 0)
        rim = (dark > 0)
        edge = rim.copy()
        edge[1:-1, 1:-1] = rim[1:-1, 1:-1] & ~(rim[:-2, 1:-1] & rim[2:, 1:-1] & rim[1:-1, :-2] & rim[1:-1, 2:])
        a[rim] = SOOT[0]
        a[edge & (dither(n) < 0.55 + 0.25 * math.sin(t * 6.2832 / FRAMES))] = hot[len(hot) * 2 // 3]
        a[(glow > 0) & (np.hypot(x, y) < 3.0)] = GAS[0]  # the gas is brightest where it leaves
        out.append(frame_clear(a))
    return out


def shield_strip(colours, seed):
    """A screen taking a blow, 96 x 96: a ring running out from the place, the screen's facets lit as it passes."""
    n, out = 96, []
    x, y = grid(n)
    r = np.hypot(x, y)
    # (the facets: three families of lines 60 degrees apart, a honeycomb where two of them meet)
    lines = np.zeros((n, n), dtype=bool)
    for k in range(3):
        w = seed * 0.1 + k * math.pi / 3
        lines |= np.abs(((x * math.cos(w) + y * math.sin(w)) + 600.0) % 12.0 - 6.0) < 0.7
    for t in range(FRAMES):
        u = t / float(FRAMES - 1)
        a = np.zeros((n, n), dtype=np.uint8)
        at = 7.0 + 36.0 * (1.0 - (1.0 - u) ** 1.6)
        ring = np.clip(1.0 - np.abs(r - at) / (3.2 - 1.6 * u), 0, 1) * (1.0 - 0.55 * u)
        wake = np.clip(1.0 - np.abs(r - at + 6.0) / 9.0, 0, 1) * (r < at) * (0.55 - 0.45 * u)
        put_heat(a, np.where(lines, wake, 0.0), colours, soft=0.6, least=0.05)
        put_heat(a, ring, colours, soft=0.3, least=0.08)
        if t < 3:
            put_heat(a, flash(n, (9.0, 6.0, 3.0)[t], 4, seed), colours)
        out.append(frame_clear(a))
    return out


def glance_strip(seed):
    """A shot turned aside, 64 x 64: a grey flash, chips off to one side, and the bright scuff it leaves."""
    n, out = 64, []
    way = -0.7
    for t in range(FRAMES):
        u = t / float(FRAMES - 1)
        a = np.zeros((n, n), dtype=np.uint8)
        scuff = np.zeros((n, n))
        stroke(scuff, [(-math.cos(way) * 3, -math.sin(way) * 3), (math.cos(way) * 9, math.sin(way) * 9)],
               0.9 - 0.45 * u, 0.55 - 0.4 * u, 0)
        put_heat(a, scuff, CHIP, soft=0.0, least=0.1)
        put_heat(a, sparks(n, np.random.default_rng(seed), 8, 28.0, t, fan=(way, 1.3), tail=0.3), CHIP, soft=0.0,
                 least=0.1)
        if t < 3:
            put_heat(a, flash(n, (8.0, 5.5, 2.5)[t], 4, 0.6) * (1.0, 0.85, 0.7)[t], CHIP)
        out.append(frame_clear(a))
    return out


def turned(axis, angle):
    """The rotation by `angle` about `axis` (a matrix; Rodrigues' formula)."""
    u = np.array(axis, dtype=float)
    u /= np.linalg.norm(u)
    k = np.array([[0, -u[2], u[1]], [u[2], 0, -u[0]], [-u[1], u[0], 0]])
    return np.eye(3) + math.sin(angle) * k + (1 - math.cos(angle)) * (k @ k)


LIGHT = np.array([-0.55, -0.6, 0.58])  # from the upper left, in front


def plate_strip(outline, rib, axis, lean):
    """A flat piece turning over once about `axis`, 32 x 32, a loop: `outline` is its corners and `rib` a line
    across it, in pixels from its middle; `lean` is how it lies before it turns (an angle about x)."""
    n, out = 32, []
    c = (n - 1) / 2.0
    lie = turned((1, 0, 0), lean)
    for t in range(TURN_FRAMES):
        m = turned(axis, t * 2 * math.pi / TURN_FRAMES) @ lie
        at = [m @ np.array([x, y, 0.0]) for x, y in outline]
        normal = m @ np.array([0.0, 0.0, 1.0])
        img = Image.new("L", (n, n), 0)
        ImageDraw.Draw(img).polygon([(c + p[0], c + p[1]) for p in at], fill=255)
        face = np.array(img) > 0
        a = np.zeros((n, n), dtype=np.uint8)
        lit = float(np.dot(normal, LIGHT)) * (1 if normal[2] >= 0 else -1)
        outside = normal[2] >= 0
        shades = PLATE if outside else INSIDE
        a[face] = shades[max(0, min(len(shades) - 1, int((0.25 + 0.75 * max(0.0, lit)) * len(shades))))]
        if abs(normal[2]) > 0.3:  # the rib across it, and the edge the light catches
            line = Image.new("L", (n, n), 0)
            ends = [m @ np.array([x, y, 0.0]) for x, y in rib]
            ImageDraw.Draw(line).line([(c + p[0], c + p[1]) for p in ends], fill=255)
            a[face & (np.array(line) > 0)] = shades[0]
            up = np.zeros_like(face)
            up[1:, 1:] = face[:-1, :-1]
            if outside:
                a[face & ~up] = EDGE
        if face.sum() < 14:  # edge on: the thickness of it, a bright line
            line = Image.new("L", (n, n), 0)
            far = sorted(at, key=lambda p: p[0] * p[0] + p[1] * p[1])[-1]
            other = sorted(at, key=lambda p: (p[0] - far[0]) ** 2 + (p[1] - far[1]) ** 2)[-1]
            ImageDraw.Draw(line).line([(c + far[0], c + far[1]), (c + other[0], c + other[1])], fill=255)
            a[np.array(line) > 0] = EDGE
        out.append(frame_clear(a))
    return out


def ember_strip(seed):
    """A glowing piece cooling, 32 x 32: a ragged lump, white hot with a halo at first, a dull red at the last."""
    n, out = 32, []
    x, y = grid(n)
    r = np.hypot(x, y)
    lump = blot(n, np.random.default_rng(seed), 5.2, (3, 5))
    for t in range(TURN_FRAMES):
        heat = 1.0 - 0.9 * (t / float(TURN_FRAMES - 1)) ** 0.75
        a = np.zeros((n, n), dtype=np.uint8)
        if heat > 0.45:  # the light round it while it is hot enough to give any
            halo = np.clip(1.0 - r / (5.0 + 9.0 * heat), 0, 1) * heat * heat * 0.8
            put_heat(a, halo, EMBER, soft=1.0, least=0.06)
        put_heat(a, np.where(lump > 0, heat * (0.72 + 0.28 * np.clip(lump * 2.5, 0, 1)), 0.0), EMBER, soft=0.0,
                 least=0.01)
        out.append(frame_clear(a))
    return out


# name, the frames' side, where the strip starts on the sheet, how it is made, whether it turns round
STRIPS = (
    ("taken.spark", 64, (0, 0), lambda: spark_strip(HOT_TAKEN, 11), False),
    ("dealt.spark", 64, (512, 0), lambda: spark_strip(HOT_DEALT, 23), False),
    ("taken.vent", 64, (0, 64), lambda: vent_strip(HOT_TAKEN, 31), True),
    ("dealt.glance", 64, (512, 64), lambda: glance_strip(41), False),
    ("taken.shield", 96, (0, 128), lambda: shield_strip(SCREEN_TAKEN, 3), False),
    ("dealt.shield", 96, (0, 224), lambda: shield_strip(SCREEN_DEALT, 8), False),
    ("taken.breach", 128, (0, 320), lambda: breach_strip(HOT_TAKEN, PAINT, 57), False),
    ("dealt.breach", 128, (0, 448), lambda: breach_strip(HOT_DEALT, STEEL, 71), False),
    ("burst.plate.a", 32, (0, 576), lambda: plate_strip(
        ((-11, -6), (2, -10), (12, -3), (9, 8), (-4, 10), (-12, 3)), ((-8, 1), (9, 2)), (0.8, 0.35, 0.5), 0.3), True),
    ("burst.plate.b", 32, (512, 576), lambda: plate_strip(
        ((-10, 8), (-3, -11), (11, 5), (2, 4)), ((-4, -2), (5, 4)), (0.3, 0.85, 0.42), -0.5), True),
    ("burst.plate.c", 32, (0, 608), lambda: plate_strip(
        ((-12, -9), (4, -11), (6, -2), (12, 0), (11, 9), (-2, 7), (-5, -1), (-11, 0)), ((-9, -5), (3, -6)),
        (0.55, -0.6, 0.58), 0.9), True),
    ("burst.spar", 32, (512, 608), lambda: plate_strip(
        ((-13, -2), (13, -3), (13, 1), (3, 2), (-13, 2)), ((-10, 0), (10, -1)), (0.25, 0.3, 0.92), 0.7), True),
    ("burst.ember", 32, (0, 640), lambda: ember_strip(83), False),
)
# Which strip is meant for which look of rules/fight_effects.json (side.weapon.result), for the game to take up.
LOOKS = {
    "taken": {"bolt": {"hull": "taken.spark", "shield": "taken.shield"},
              "ray": {"hull": "taken.spark", "shield": "taken.shield"},
              "beam": {"hull": "taken.spark", "shield": "taken.shield"},
              "missile": {"hull": "taken.breach", "shield": "taken.shield"},
              "ram": {"hull": "taken.breach", "shield": "taken.shield"}},
    "dealt": {"bolt": {"hull": "dealt.spark", "shield": "dealt.shield", "turned": "dealt.glance"},
              "ray": {"hull": "dealt.spark"},
              "missile": {"hull": "dealt.breach", "shield": "dealt.shield", "turned": "dealt.glance"},
              "ram": {"hull": "dealt.breach", "shield": "dealt.shield"}},
}


def make():
    sheet = np.zeros((SHEET_H, SHEET_W), dtype=np.uint8)
    cuts, strips = {}, {}

    def put(name, x, y, piece):
        h, w = piece.shape
        assert y + h <= SHEET_H and x + w <= SHEET_W, name
        assert not sheet[y:y + h, x:x + w].any(), "pieces overlap at " + name
        assert not piece[0, :].any() and not piece[-1, :].any() and not piece[:, 0].any() and not piece[:, -1].any(), name
        sheet[y:y + h, x:x + w] = piece
        cuts[name] = [x, y, w, h]

    for name, side, (x, y), maker, loops in STRIPS:
        frames = maker()
        count = TURN_FRAMES if name.startswith("burst.") else FRAMES
        assert len(frames) == count and all(f.shape == (side, side) for f in frames), name
        for k, f in enumerate(frames):
            assert f.any(), "%s.%d is empty" % (name, k)
            put("%s.%d" % (name, k), x + k * side, y, f)
        strips[name] = {"frames": ["%s.%d" % (name, k) for k in range(count)], "frame": [side, side],
                        "centre": [side // 2, side // 2], "loops": loops}
    cycled = [e for n in P["cycled"] for e in range(P["ramps"][n][0], P["ramps"][n][0] + P["ramps"][n][1])]
    assert not np.isin(sheet, cycled).any(), "a cycled entry is named"
    assert sheet.max() <= P["last"], "an entry past the game's colours is named"
    doc = {"about": "The sprites of a blow (tools/damage_art.py). Cuts are [x, y, width, height] in the sheet's own "
                    "pixels; a strip is its frames in order, the place of the blow at 'centre' of each; entry 0 is clear.",
           "sheet": "hit_effects", "size": [SHEET_W, SHEET_H], "cuts": cuts, "order": list(cuts), "strips": strips,
           "looks": LOOKS, "entries": sorted(int(e) for e in np.unique(sheet) if e)}
    return sheet, json.dumps(doc, indent=1) + "\n"


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        game = args[0]
    sheet, text = make()
    picture = os.path.join(game, "pictures", "hit_effects.png")
    record = os.path.join(game, "pictures", "hit_effects.cuts.json")
    if "--check" in sys.argv:
        import tempfile
        bad = False
        with tempfile.TemporaryDirectory() as tmp:
            other = os.path.join(tmp, "hit_effects.png")
            Q.write_indexed(other, sheet, P)
            if not os.path.exists(picture) or open(picture, "rb").read() != open(other, "rb").read():
                print("pictures/hit_effects.png is not what damage_art.py writes")
                bad = True
        if not os.path.exists(record) or open(record).read() != text:
            print("pictures/hit_effects.cuts.json is not what damage_art.py writes")
            bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(picture, sheet, P)
    with open(record, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
