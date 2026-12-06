"""Draws the dial of the star chart, which shows the day of the run: its face, painted into the chart's
picture (the face of the navigator's dial under the fuel), and the sheet of its needle, 41 frames, one for
each day from 0 to 40.

    chart_dial.py <game dir>             # pictures/chart_dial.png, and the dial's face in pictures/chart_table.png
    chart_dial.py <game dir> --check     # exits 1 if the sheet or the face is not what this would write
    chart_dial.py <game dir> --sheet <png>   # a contact sheet of some days on the face, to look at

The face is painted over what the table's render leaves there (a plain dial with its needle fixed at one
place): `chart_table.py` calls `paint_face` when it makes the picture, and the command above does the same to
the picture that is there, so the table need not be rendered again. Painting is idempotent: it sets every
pixel inside the dial's glass and a little beyond, from the dial's numbers alone.

The needle is the cockpit clock's, drawn larger: pale gold with a black line round it, a hub, one flank in the
light of the cabin lamp (up and to the left) and one in its shadow. Frame n is the needle on day n: day 0
straight up and day 40 where the cockpit's clock puts its last frame, a little short of a whole turn, so that
the first and the last day are told apart. The sheet is eight frames across and six down (the last seven
cells are clear), colour 0 clear everywhere the needle is not. Only the palette's steady entries are used (no
entry of the engine's animated runs, none of the chart's own colours); a drawing here that would come out in
one of them is put on the nearest other. Everything is drawn from shapes and the palette, with no chance, so
two runs give the same bytes. Needs numpy, scipy and Pillow.

The face and the needle are a stand-in: HOOK, see tools/pictures.md, "The chart's dial".
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy.ndimage import binary_dilation

import compass as K
import quantise as Q

P = Q.pal()

DAYS = 40                       # the days of the run: the dial reads 0 to 40
FRAME = 160                     # a needle frame's side, in pixels of the 1920 x 1080 chart
COLUMNS, ROWS = 8, 6
CENTRE = (1636, 824)            # where the dial's hub is, in the chart's picture
ORIGIN = (CENTRE[0] - FRAME // 2, CENTRE[1] - FRAME // 2)   # the top left of a frame, where the layout puts it
SWEEP = 354.0                   # degrees the needle turns from day 0 to day 40 (the cockpit clock's: 63 of 64 frames)
RED_DAY = 30                    # the day the red zone begins
FACE_R, RIM_R = 74.4, 75.6      # the glass's radius, and what is painted dark outside it
FINE = 4                        # each pixel is drawn as FINE x FINE samples
CHART_COLOURS = (200, 203, 205, 224, 171, 220, 89, 28)   # the chart's own: never used here
CYCLED = [e for name in P["cycled"] for e in range(P["ramps"][name][0], P["ramps"][name][0] + P["ramps"][name][1])]
AVOID = set(CHART_COLOURS) | set(CYCLED)
TIP, TAIL, HUB = 66.0, 20.0, 9.0   # the needle's reach beyond the hub, behind it, and the hub's radius

ramp = K.ramp


def steady(entry):
    """`entry`, or the nearest steady entry of the palette when it is one of the avoided."""
    if entry not in AVOID:
        return entry
    colours = np.array(P["colours"], dtype=np.float32) / 255.0
    here = Q.oklab(colours[entry])
    best = None
    for other in range(1, 224):
        if other in AVOID:
            continue
        d = float(np.sum((Q.oklab(colours[other]) - here) ** 2))
        if best is None or d < best[0]:
            best = (d, other)
    return best[1]


def angle_of(day):
    return day * SWEEP / DAYS


def samples(frame=FRAME):
    """Where each sample of a frame is from its middle (dx, dy), and how far (r), as the cockpit's canvas has them."""
    n = frame * FINE
    at = (np.arange(n, dtype=np.float32) + 0.5) / FINE - frame / 2.0
    dx, dy = np.meshgrid(at, at)
    return dx, dy, np.hypot(dx, dy)


def along(dx, dy, degrees):
    """How far each sample is along a line from the middle at that angle (clockwise from up), and to its right."""
    s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
    return dx * s - dy * c, dx * c + dy * s


def vote(labels, count):
    """Pixels from samples: the label most of a pixel's samples have, if half of them have any."""
    n = labels.shape[0] // FINE
    cells = labels.reshape(n, FINE, n, FINE).transpose(0, 2, 1, 3).reshape(n, n, FINE * FINE)
    tally = np.stack([(cells == k).sum(axis=2) for k in range(count)], axis=2)
    best = tally[..., 1:].argmax(axis=2) + 1
    solid = tally[..., 1:].sum(axis=2) * 2 >= FINE * FINE
    return np.where(solid, best, 0)


# The numerals: the cockpit's, three pixels across and five high, drawn at a larger size.
SCALE = 3


def numeral(idx, text, cx, cy, entry):
    """Writes a number centred on (cx, cy) of the frame, each pixel of the digits SCALE pixels square."""
    width = sum(len(K.DIGITS[ch][0]) for ch in text) + (len(text) - 1)
    x = int(round(cx - width * SCALE / 2.0))
    y = int(round(cy - 5 * SCALE / 2.0))
    for ch in text:
        for j, row in enumerate(K.DIGITS[ch]):
            for i, mark in enumerate(row):
                if mark == "#":
                    idx[y + j * SCALE:y + (j + 1) * SCALE, x + i * SCALE:x + (i + 1) * SCALE] = entry
        x += (len(K.DIGITS[ch][0]) + 1) * SCALE


def face():
    """The dial's face, FRAME x FRAME entries, 0 outside it: a pale face in a dark rim, a tick for every day
    (longer every fifth, longest every tenth), a red band behind the ticks of the last ten days, and the
    numbers 0 to 40 by tens inside the ticks. The hub is left to the needle frames."""
    dx, dy, r = samples()
    labels = np.zeros(r.shape, dtype=np.int8)
    classes = [0, ramp("grey", 7), ramp("vellid", 13), ramp("grey", 0), ramp("stop", 5)]   # none, rim, face, ink, red
    RIM, FACE, INK, RED = 1, 2, 3, 4
    labels[r <= RIM_R] = RIM
    labels[r <= FACE_R - 2.0] = FACE
    turn = np.degrees(np.arctan2(dx, -dy)) % 360.0
    red = (turn >= angle_of(RED_DAY) - 0.9) & (turn <= angle_of(DAYS) + 0.9) & (r > 49.0) & (r <= 68.5)
    labels[red & (labels == FACE)] = RED
    for day in range(DAYS + 1):
        u, v = along(dx, dy, angle_of(day))
        if day % 10 == 0:
            inner, half = 46.0, 1.7
        elif day % 5 == 0:
            inner, half = 53.0, 1.4
        else:
            inner, half = 61.0, 0.9
        if day in (0, DAYS):
            half = 1.2   # (the first and the last day stand side by side at the top)
        labels[(u >= inner) & (u <= 70.0) & (np.abs(v) <= half)] = INK
    idx = np.asarray(classes, dtype=np.uint8)[vote(labels, len(classes))]
    # the numbers, inside the ticks; the first and the last stand either side of the top
    white, late = ramp("grey", 0), ramp("stop", 1)
    mid = FRAME / 2.0
    for text, degrees, colour, shift in (("0", 0.0, white, 11.0), ("10", angle_of(10), white, 0.0),
                                         ("20", angle_of(20), white, 0.0), ("30", angle_of(30), late, 0.0),
                                         ("40", angle_of(40), late, -17.0)):
        s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
        numeral(idx, text, mid + 32.0 * s + shift, mid - 32.0 * c, colour)
    out = np.where(idx == 0, 0, idx)
    for entry in np.unique(out):
        if entry:
            out[out == entry] = steady(int(entry))
    return out


def needle(degrees):
    """The needle at an angle clockwise from straight up, with its hub: pale gold, one flank in the lamp's light
    and one in its shadow, a black line round it all."""
    dx, dy, r = samples()
    u, v = along(dx, dy, degrees)
    blade = (u >= 5.0) & (u <= TIP) & (np.abs(v) <= np.maximum(4.2 * (TIP - u) / (TIP - 5.0), 0.9))
    tail = (u >= -TAIL) & (u < 5.0) & (np.abs(v) <= 3.2 + (u + TAIL) / (TAIL + 5.0) * 1.0)
    s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
    lit = (c * K.LIGHT[0] + s * K.LIGHT[1]) * np.where(v >= 0, 1.0, -1.0) > 0
    body = blade | tail
    BRIGHT, DULL, HUBC, SHINE, DOT = 1, 2, 3, 4, 5
    labels = np.zeros(r.shape, dtype=np.int8)
    labels[body & lit] = BRIGHT
    labels[body & ~lit] = DULL
    labels[r <= HUB] = HUBC
    labels[np.hypot(dx + 2.0, dy + 2.2) <= 3.2] = SHINE
    labels[r <= 2.4] = DOT
    classes = [0, ramp("glow", 31), ramp("glow", 22), ramp("glow", 21), ramp("glow", 28), ramp("glow", 5)]
    idx = np.asarray(classes, dtype=np.uint8)[vote(labels, len(classes))]
    solid = idx != 0
    idx[binary_dilation(solid, np.ones((3, 3), dtype=bool)) & ~solid] = ramp("grey", 0)
    for entry in np.unique(idx):
        if entry:
            idx[idx == entry] = steady(int(entry))
    return idx


def sheet():
    """The needle frames of days 0 to 40, eight to a row."""
    out = np.zeros((ROWS * FRAME, COLUMNS * FRAME), dtype=np.uint8)
    for day in range(DAYS + 1):
        row, col = divmod(day, COLUMNS)
        out[row * FRAME:(row + 1) * FRAME, col * FRAME:(col + 1) * FRAME] = needle(angle_of(day))
    return out


def paint_face(idx):
    """Paints the dial's face into the chart's picture (H x W entries, in place). Every pixel inside the rim is
    set, so painting twice is painting once."""
    x0, y0 = ORIGIN
    dx, dy, r = samples(FRAME)
    piece = face()
    px = (np.arange(FRAME, dtype=np.float32) + 0.5 - FRAME / 2.0)
    r_px = np.hypot(px[None, :], px[:, None])
    inside = r_px <= RIM_R
    region = idx[y0:y0 + FRAME, x0:x0 + FRAME]
    region[inside] = np.where(piece[inside] == 0, region[inside], piece[inside])
    return idx


def face_is_painted(path):
    now = Q.read_indexed(path)
    again = paint_face(now.copy())
    return np.array_equal(now, again)


def contact_sheet(game, out_path, days=(0, 10, 20, 30, 40)):
    """Some days on the face, side by side, 2x, to look at."""
    from PIL import Image
    table = Q.read_indexed(os.path.join(game, "pictures", "chart_table.png"))
    x0, y0 = ORIGIN
    pieces = []
    for day in days:
        piece = table[y0:y0 + FRAME, x0:x0 + FRAME].copy()
        n = needle(angle_of(day))
        piece[n != 0] = n[n != 0]
        pieces.append(Q.to_rgb(piece, P))
    Image.fromarray(np.concatenate(pieces, axis=1)).resize((len(days) * FRAME * 2, FRAME * 2), Image.NEAREST).save(out_path)


def main():
    game = sys.argv[1]
    picture = os.path.join(game, "pictures", "chart_dial.png")
    table = os.path.join(game, "pictures", "chart_table.png")
    if "--sheet" in sys.argv:
        contact_sheet(game, sys.argv[sys.argv.index("--sheet") + 1])
        return
    if "--check" in sys.argv:
        ok = os.path.isfile(picture) and np.array_equal(Q.read_indexed(picture), sheet())
        ok = ok and os.path.isfile(table) and face_is_painted(table)
        print("the chart's dial (its needle sheet and its face) is %s" % ("as written" if ok else "not what chart_dial.py writes"))
        sys.exit(0 if ok else 1)
    Q.write_indexed(picture, sheet(), P)
    image = Q.read_indexed(table)
    Q.write_indexed(table, paint_face(image), P, clear=False)


if __name__ == "__main__":
    main()
