"""Draws the star compass of the tug's cockpit: a round dial whose needle points at the system chosen
on the chart, as a sheet of frames to lay over each other, and the plate its words are written on.

    compass.py <game dir>                 # pictures/compass_sheet.png, pictures/compass.cuts.json
    compass.py <game dir> --check         # exits 1 if the two files are not what this would write
    compass.py <game dir> --sheet <png>   # a contact sheet of every frame and state, to look at

Everything is drawn here, from shapes and the palette alone (no renders, no chance: two runs give
the same bytes). A frame is 64 x 64 units of the 960 x 540 screens, clear (entry 0) where it shows
what lies under it; tools/compass.md says how the frames are chosen and laid. Needs numpy, scipy
and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy.ndimage import binary_dilation

import quantise as Q

P = Q.pal()

FRAME = 64                   # a frame's side
FINE = 6                     # each pixel is drawn as FINE x FINE samples and averaged
NEEDLES = 64                 # needle frames in a whole turn, the first straight up, clockwise
ELEVATIONS = 9               # places of the elevation bead: 0 lowest, 4 level, 8 highest
BEAD_STEP = 10.5             # degrees along the slot between two places of the bead
ASTERN = (17, 47)            # the needle frames drawn in the warning colour (more than a quarter turn off)
STOWED_AT = 225.0            # where the needle lies when no destination is chosen, degrees clockwise from up
COLUMNS = 16
SHEET = (COLUMNS * FRAME, 5 * FRAME)
STRIP = (88, 22)             # the plate
WELL = (4, 2, 80, 18)        # its black well, in the plate
MIDDLE = FRAME / 2.0
OUTER, BEZEL_IN, FACE = 31.0, 25.5, 25.5
SLOT = (26.7, 30.6, 47.0)    # the bead's slot in the bezel: from, to (radii) and half its arc in degrees
BEAD_AT, PIP_AT = 28.7, 27.8
LIGHT = (-0.52, -0.62, 0.59)  # from the cabin lamp: up and to the left, towards the eye
RAMPS = ("grey", "steel", "glow", "ice", "go", "stop", "mark")


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, int(step)))


def shade(name, step):
    """A ramp's colour at a step that need not be whole (0 to 1 each of red, green, blue)."""
    first, count = P["ramps"][name]
    step = np.clip(np.asarray(step, dtype=np.float32), 0, count - 1)
    cols = np.array(P["colours"][first:first + count], dtype=np.float32) / 255.0
    low = np.floor(step).astype(np.int32)
    high = np.minimum(low + 1, count - 1)
    part = (step - low)[..., None]
    return cols[low] * (1 - part) + cols[high] * part


class Canvas:
    """A frame being drawn: colour and cover for every sample, with where each sample is from the
    middle (dx, dy), how far (r) and at what angle clockwise from straight up (degrees, -180 to 180)."""

    def __init__(self):
        n = FRAME * FINE
        at = (np.arange(n, dtype=np.float32) + 0.5) / FINE - MIDDLE
        self.dx, self.dy = np.meshgrid(at, at)
        self.r = np.hypot(self.dx, self.dy)
        self.angle = np.degrees(np.arctan2(self.dx, -self.dy))
        self.rgb = np.zeros((n, n, 3), dtype=np.float32)
        self.cover = np.zeros((n, n), dtype=np.float32)

    def paint(self, mask, colour, strength=1.0):
        colour = np.broadcast_to(np.asarray(colour, dtype=np.float32), self.rgb.shape)
        if strength >= 1.0:
            self.rgb[mask] = colour[mask]
            self.cover[mask] = 1.0
        else:
            self.rgb[mask] = self.rgb[mask] * (1 - strength) + colour[mask] * strength

    def along(self, degrees):
        """How far each sample is along a line from the middle at that angle, and to its right."""
        s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
        return self.dx * s - self.dy * c, self.dx * c + self.dy * s

    def disc(self, radius, degrees, size):
        s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
        return np.hypot(self.dx - radius * s, self.dy + radius * c) <= size

    def entries(self, dither=0.0, outline=False):
        """The frame as palette entries: averaged, put on the palette, clear where less than half
        covered, and (for what lies over the face) with a black line round it."""
        n = FRAME
        rgb = self.rgb.reshape(n, FINE, n, FINE, 3).mean(axis=(1, 3))
        cover = self.cover.reshape(n, FINE, n, FINE).mean(axis=(1, 3))
        solid = cover >= 0.5
        rgb = rgb / np.maximum(cover, 1e-6)[..., None]
        idx = Q.quantise(rgb, Q.entries(P, RAMPS), dither, p=P)
        idx[~solid] = 0
        if outline:
            idx[binary_dilation(solid, np.ones((3, 3), dtype=bool)) & ~solid] = ramp("grey", 0)
        return idx


def face(lit):
    """The dial without its needle: a brass bezel round a dark glass, the ticks engraved on it, the
    gate at the top the needle stands in when the destination is ahead, the arc of the half that is
    astern, the lamp's seat and the bead's slot. `lit` False is the dial with no destination."""
    c = Canvas()
    c.paint(c.r <= OUTER + 0.6, shade("grey", 0))
    # the bezel: a rounded band, lit from the lamp
    band = (c.r > BEZEL_IN) & (c.r <= OUTER)
    across = np.clip((c.r - (OUTER + BEZEL_IN) / 2) / ((OUTER - BEZEL_IN) / 2), -1, 1)
    safe = np.maximum(c.r, 1e-3)
    nx, ny, nz = across * c.dx / safe * 0.9, across * c.dy / safe * 0.9, np.sqrt(1 - 0.81 * across * across)
    light = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    gloss = np.clip(light - 0.86, 0, 1) * 30
    c.paint(band, shade("glow", 9 + 15 * light + gloss) if lit else shade("glow", 4 + 8 * light + gloss * 0.3))
    c.paint((c.r > BEZEL_IN) & (c.r <= BEZEL_IN + 0.9), shade("glow", 6 if lit else 3))
    # the glass: darkest under the bezel's lit side, where the bezel's shadow falls
    glass = c.r <= FACE
    shadow = np.clip((c.r - 17) / 8.5, 0, 1) * np.clip((c.dx * LIGHT[0] + c.dy * LIGHT[1]) / safe, 0, 1)
    c.paint(glass, shade("steel", 2.6 - 1.2 * c.r / FACE - 1.4 * shadow) if lit else shade("grey", 1.3 - 0.8 * shadow))
    # the half astern: an arc inside the rim
    c.paint((c.r > 23.6) & (c.r <= 25.0) & (np.abs(c.angle) > 101), shade("stop", 3 if lit else 0))
    for k in range(1, 16):
        degrees = k * 22.5
        u, v = c.along(degrees)
        if k % 4 == 0:
            inner, half, colour = 18.6, 0.8, shade("ice", 14) if lit else shade("grey", 6)
        elif k % 2 == 0:
            inner, half, colour = 20.4, 0.62, shade("ice", 11) if lit else shade("grey", 5)
        else:
            inner, half, colour = 22.0, 0.5, shade("ice", 9) if lit else shade("grey", 4)
        if 6 <= k <= 10:
            colour = shade("stop", 6 if k == 8 else 5) if lit else shade("stop", 1)
        c.paint(glass & (u >= inner) & (u <= 24.4 if not 6 <= k <= 10 else u <= 23.4) & (np.abs(v) <= half), colour)
    for degrees in (-10.0, 10.0):
        u, v = c.along(degrees)
        c.paint(glass & (u >= 18.4) & (u <= 24.6) & (np.abs(v) <= 0.85), shade("go", 5 if lit else 1))
    # the glass's shine
    c.paint(glass & (c.r > 15.5) & (c.r <= 20.5) & (c.angle > -76) & (c.angle < -24),
            shade("ice", 10) if lit else shade("grey", 6), 0.3 if lit else 0.2)
    # the bead's slot, with a notch either side of its middle
    low, high, arc = SLOT
    c.paint((c.r >= low) & (c.r <= high) & (np.abs(c.angle - 90) <= arc), shade("grey", 0))
    u, v = c.along(90.0)
    c.paint((np.abs(v) <= 0.6) & (((u > BEZEL_IN) & (u < low)) | ((u > high) & (u <= OUTER))),
            shade("ice", 15) if lit else shade("grey", 7))
    # the lamp's seat, dark
    c.paint(c.disc(PIP_AT, 0, 3.2), shade("grey", 0))
    c.paint(c.disc(PIP_AT, 0, 2.3), shade("go", 1 if lit else 0))
    if not lit:
        c.paint(c.disc(23.2, STOWED_AT, 1.4), shade("grey", 8))  # the peg the stowed needle lies against
    return c.entries(dither=0.02)


def needle(degrees, kind):
    """The needle at an angle clockwise from straight up, with its hub: `ahead` (pale gold),
    `astern` (the warning red) or `stowed` (grey). Each flank of the blade is lit or not by the lamp."""
    c = Canvas()
    u, v = c.along(degrees)
    blade = (u >= 3) & (u <= 21.6) & (np.abs(v) <= np.maximum(3.1 * (21.6 - u) / 18.6, 0.6))
    tail = (u >= -8.5) & (u < 3) & (np.abs(v) <= 1.9 + (u + 8.5) / 11.5 * 1.2)
    s, co = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
    faces_lamp = (co * LIGHT[0] + s * LIGHT[1]) * np.where(v >= 0, 1.0, -1.0) > 0
    bright, dull, hub = {"ahead": (shade("glow", 31), shade("glow", 22), 21),
                         "astern": (shade("stop", 6), shade("stop", 3), 21),
                         "stowed": (shade("grey", 9), shade("grey", 6), 11)}[kind]
    body = blade | tail
    c.paint(body & faces_lamp, bright)
    c.paint(body & ~faces_lamp, dull)
    c.paint(c.r <= 3.4, shade("glow", hub))
    c.paint(np.hypot(c.dx + 0.8, c.dy + 0.9) <= 1.3, shade("glow", hub + 7))
    c.paint(c.r <= 0.9, shade("glow", 5))
    return c.entries(outline=True)


def pip():
    """The lamp at the top, lit: the destination is in the sight."""
    c = Canvas()
    c.paint(c.disc(PIP_AT, 0, 4.2), shade("go", 3))
    c.paint(c.disc(PIP_AT, 0, 3.1), shade("go", 6))
    s = c.disc(PIP_AT, 0, 3.1) & (np.hypot(c.dx + 0.7, c.dy + PIP_AT + 0.7) <= 1.5)
    c.paint(s, shade("go", 7))
    return c.entries()


def bead(place):
    """The elevation bead in its slot: green when level, yellow off level, red at the slot's ends."""
    c = Canvas()
    step = place - ELEVATIONS // 2
    colour = shade("go", 6) if step == 0 else shade("stop", 6) if abs(step) == ELEVATIONS // 2 else shade("mark", 0)
    c.paint(c.disc(BEAD_AT, 90.0 - step * BEAD_STEP, 2.3), colour)
    return c.entries()


def strip(lit):
    """The plate for the compass's words: a brass rim round a plain black well."""
    w, h = STRIP
    out = np.zeros((h, w), dtype=np.uint8)
    out[:, :] = ramp("grey", 0)
    base = 17 if lit else 9
    out[1:h - 1, 1:w - 1] = ramp("glow", base)
    out[1, 1:w - 1] = out[1:h - 1, 1] = ramp("glow", base + (7 if lit else 3))
    out[h - 2, 1:w - 1] = out[1:h - 1, w - 2] = ramp("glow", base - 6)
    x, y, ww, hh = WELL
    out[y - 1:y + hh + 1, x - 1:x + ww + 1] = ramp("glow", base - 8)
    out[y:y + hh, x:x + ww] = ramp("grey", 0)
    for cx, cy in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        out[cy, cx] = 0
    return out


def needle_kind(k):
    return "astern" if ASTERN[0] <= k <= ASTERN[1] else "ahead"


def build():
    """The sheet's entries and the record of its cuts."""
    sheet = np.zeros((SHEET[1], SHEET[0]), dtype=np.uint8)
    cuts = {}

    def put(name, column, row, piece, dx=0, dy=0):
        x, y = column * FRAME + dx, row * FRAME + dy
        h, w = piece.shape
        assert not sheet[y:y + h, x:x + w].any(), name
        sheet[y:y + h, x:x + w] = piece
        cuts[name] = [x, y, w, h]

    for k in range(NEEDLES):
        put("needle_%d" % k, k % COLUMNS, k // COLUMNS, needle(k * 360.0 / NEEDLES, needle_kind(k)))
    put("face", 0, 4, face(True))
    put("face_dim", 1, 4, face(False))
    put("needle_stowed", 2, 4, needle(STOWED_AT, "stowed"))
    put("pip", 3, 4, pip())
    for e in range(ELEVATIONS):
        put("elevation_%d" % e, 4 + e, 4, bead(e))
    put("strip", 13, 4, strip(True))
    put("strip_dim", 13, 4, strip(False), dy=STRIP[1] + 2)
    used = sorted(int(v) for v in np.unique(sheet))
    record = {
        "about": "The star compass's frames in pictures/compass_sheet.png: cuts are [x, y, width, height] in the "
                 "sheet's pixels, which are units of a 960 x 540 screen. tools/compass.md says how they are chosen.",
        "sheet": "compass_sheet", "size": list(SHEET), "frame": [FRAME, FRAME],
        "needles": NEEDLES, "astern": list(ASTERN), "elevations": ELEVATIONS, "level": ELEVATIONS // 2,
        "strip": {"size": list(STRIP), "well": list(WELL)},
        "entries": used, "cuts": cuts,
    }
    return sheet, record


def record_text(record):
    return json.dumps(record, indent=1) + "\n"


def over(under, piece, x=0, y=0):
    h, w = piece.shape
    part = under[y:y + h, x:x + w]
    part[piece != 0] = piece[piece != 0]


def dial(sheet, cuts, needle_name, lit=True, lamp=False, elevation=None):
    """A dial as the game lays it: the face, the bead, the needle, the lamp."""
    def cut(name):
        x, y, w, h = cuts[name]
        return sheet[y:y + h, x:x + w]
    out = cut("face" if lit else "face_dim").copy()
    if elevation is not None:
        over(out, cut("elevation_%d" % elevation))
    over(out, cut(needle_name))
    if lamp:
        over(out, cut("pip"))
    return out


def contact_sheet(game, sheet, record, path):
    """Every needle frame on the lit face at three times its size, the states, the frames at their
    own size on the dash's paint, and the dial and the plate laid on the cockpit's picture."""
    from PIL import Image
    cuts = record["cuts"]
    pad, big = 4, 3
    cell = FRAME + pad
    rows = NEEDLES // COLUMNS + 1
    width = COLUMNS * cell * big + pad * big
    ground = ramp("paint", 7)
    top = np.full((rows * cell + pad, COLUMNS * cell + pad), ground, dtype=np.uint8)
    for k in range(NEEDLES):
        over(top, dial(sheet, cuts, "needle_%d" % k, lamp=k == 0, elevation=ELEVATIONS // 2),
             pad + (k % COLUMNS) * cell, pad + (k // COLUMNS) * cell)
    y = pad + (NEEDLES // COLUMNS) * cell
    states = [dial(sheet, cuts, "needle_stowed", lit=False), dial(sheet, cuts, "needle_0", lamp=True, elevation=4)]
    states += [dial(sheet, cuts, "needle_%d" % (5 + 6 * e), elevation=e) for e in range(ELEVATIONS)]
    for i, d in enumerate(states):
        over(top, d, pad + i * cell, y)
    for i, name in enumerate(("strip", "strip_dim")):
        x0, y0, w, h = cuts[name]
        over(top, sheet[y0:y0 + h, x0:x0 + w], pad + len(states) * cell, y + i * (h + 4))
    top = np.repeat(np.repeat(top, big, 0), big, 1)
    small = np.full((2 * cell + pad, width), ground, dtype=np.uint8)
    for k in range(NEEDLES):
        over(small, dial(sheet, cuts, "needle_%d" % k, lamp=k == 0, elevation=ELEVATIONS // 2),
             pad + (k % 32) * cell, pad + (k // 32) * cell)
    for i, d in enumerate(states):
        if pad + (32 + i) * cell + FRAME <= width:
            over(small, d, pad + (32 + i) * cell, pad)
    cockpit = Q.read_indexed(os.path.join(game, "pictures", "cockpit.png")).copy()
    over(cockpit, dial(sheet, cuts, "needle_9", elevation=6), 789, 382)
    x0, y0, w, h = cuts["strip"]
    over(cockpit, sheet[y0:y0 + h, x0:x0 + w], 777, 448)
    mock = np.repeat(np.repeat(cockpit[340:540, 480:960], 2, 0), 2, 1)
    mock = np.pad(mock, ((0, 0), (0, max(0, width - mock.shape[1]))), constant_values=ground)[:, :width]
    whole = np.concatenate([top, small, mock], axis=0)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(Q.to_rgb(whole, P)).save(path)


def main():
    game = sys.argv[1]
    sheet, record = build()
    picture = os.path.join(game, "pictures", "compass_sheet.png")
    cuts = os.path.join(game, "pictures", "compass.cuts.json")
    if "--sheet" in sys.argv:
        contact_sheet(game, sheet, record, sys.argv[sys.argv.index("--sheet") + 1])
        return
    if "--check" in sys.argv:
        ok = os.path.isfile(picture) and os.path.isfile(cuts) and np.array_equal(Q.read_indexed(picture), sheet)
        with open(cuts) as f:
            ok = ok and f.read() == record_text(record)
        print("the compass's sheet and cuts are %s" % ("as written" if ok else "not what compass.py writes"))
        sys.exit(0 if ok else 1)
    Q.write_indexed(picture, sheet, P)
    with open(cuts, "w", newline="\n") as f:
        f.write(record_text(record))


if __name__ == "__main__":
    main()
