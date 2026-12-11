"""Draws the game's fonts from its own stroke lists (tools/strokes/base.json and faces.json).

    font.py <out fonts dir>          writes <name>.json and the atlases every face names
    font.py --specimen <fonts dir> <out dir>   writes a specimen picture of each face, at 2x

A font is an atlas of 95 cells (16 across, from the space) and its measures in the form the game
reads: widths in the font's own pixels, the baseline `height` rows down a cell. An atlas pixel is
how much of it is ink, 0 to 16 (the share of the 16 samples of the 4 x 4 grid that fall on a
stroke), which the game blends at the edges of a letter ("soft": 1 in the measures); the pixels of
8 and more are the letter as it was drawn before, whole or nothing. As a module it also
measures and draws words in a made font, and draws lettering of any size straight from the strokes
(needs Pillow and numpy).
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SUPER = 4
LEVELS = SUPER * SUPER  # the shades of a pixel's ink, 0 to this
COLUMNS = 16
TOP, BOTTOM = 6.9, -2.1  # the skeleton's reach above and below the baseline, in units


def strokes():
    with open(os.path.join(HERE, "strokes", "base.json")) as f:
        return json.load(f)["glyphs"]


def faces():
    with open(os.path.join(HERE, "strokes", "faces.json")) as f:
        return json.load(f)["fonts"]


def _chaikin(pts, times, closed):
    for _ in range(times):
        out = []
        n = len(pts)
        for i in range(n if closed else n - 1):
            a, b = pts[i], pts[(i + 1) % n]
            out.append((a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25))
            out.append((a[0] * 0.25 + b[0] * 0.75, a[1] * 0.25 + b[1] * 0.75))
        if not closed:
            out = [pts[0]] + out + [pts[-1]]
        pts = out
    return pts


def paths(glyph, rounding):
    """A glyph's strokes as point lists in units, rounded as the face asks."""
    out = []
    for s in glyph[1:]:
        kind = s[0] if s[0] in "~o" else ""
        pts = [tuple(float(v) for v in p.split(",")) for p in s[len(kind):].split()]
        if kind == "o":
            pts = _chaikin(pts, max(rounding, 0), True)
            pts = pts + [pts[0]]
        elif kind == "~":
            pts = _chaikin(pts, rounding, False)
        out.append(pts)
    return out


def _pen(spec, k):
    """The pen's outline as offsets in pixels times k."""
    kind = spec[0]
    if kind == "round":
        r = spec[1] * k
        return [(r * math.cos(i * math.pi / 8), r * math.sin(i * math.pi / 8)) for i in range(16)]
    if kind == "square":
        r = spec[1] * k
        return [(-r, -r), (r, -r), (r, r), (-r, r)]
    a, b, ang = spec[1] * k, spec[2] * k, math.radians(spec[3])
    c, s = math.cos(ang), math.sin(ang)
    return [(a * math.cos(t) * c - b * math.sin(t) * s, -(a * math.cos(t) * s + b * math.sin(t) * c))
            for t in (i * math.pi / 8 for i in range(16))]


def _hull(pts):
    pts = sorted(set(pts))
    if len(pts) < 3:
        return pts

    def half(seq):
        h = []
        for p in seq:
            while len(h) >= 2 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 0:
                h.pop()
            h.append(p)
        return h
    lo, up = half(pts), half(reversed(pts))
    return lo[:-1] + up[:-1]


def pen_reach(spec):
    p = _pen(spec, 1.0)
    return max(abs(x) for x, _ in p), max(abs(y) for _, y in p)


def draw_strokes(draw, glyph, face, ox, baseline, k=1.0, fill=255, seed=0):
    """Draws one glyph with its left edge at ox and its baseline at `baseline` (both in the
    picture's pixels), a unit being face scale times k pixels."""
    s = face["scale"] * k
    pen = _pen(face["pen"], k)
    wave = face.get("wave")
    for pts in paths(glyph, face.get("rounding", 3)):
        dots = []
        for x, y in pts:
            if wave:
                y = y + wave[0] * math.sin((x + seed * 1.7) * wave[1] * 2 * math.pi)
            dots.append((ox + (x * face.get("across", 1.0) + face.get("slant", 0.0) * (y - 2.0)) * s, baseline - y * s))
        for a, b in zip(dots, dots[1:]):
            draw.polygon(_hull([(a[0] + px, a[1] + py) for px, py in pen] + [(b[0] + px, b[1] + py) for px, py in pen]),
                         fill=fill)


def measures(face):
    s = face["scale"]
    rx, ry = pen_reach(face["pen"])
    wave = face.get("wave", [0, 0])[0]
    height = int(math.ceil((TOP + wave) * s + ry)) + 1
    descender = int(math.ceil((-BOTTOM + wave) * s + ry)) + 1
    left = int(math.ceil(rx + abs(face.get("slant", 0.0)) * 2.2 * s)) + 1
    return height, descender, left


def make_face(face, twin=None):
    """Returns the atlas (H x W of 0 to 16, how much of a pixel is ink) and the font's record.

    A face that is the finer finish of another (`twin`, that face's own record and measures:
    "fine_of" in the faces) is the same letters drawn `detail` times as large, on the measures of
    its twin times `detail`: the screens then lay a text out as they did and draw each of its pixels
    as one of the picture's, where the twin's would each be a block."""
    gl = strokes()
    s = face["scale"]
    height, descender, left = measures(face)
    rx, _ = pen_reach(face["pen"])
    widths = []
    blank = face.get("blank", "")
    for g in range(95):
        adv = gl[chr(32 + g)][0]
        widths.append(0 if chr(32 + g) in blank else
                      int(round(adv * face.get("across", 1.0) * s + 2 * rx + face["gap"] * s)))
    if twin:
        d = face["detail"]
        assert face["scale"] == twin[0]["scale"] * d, "a finer finish draws at detail times its twin's scale"
        t_height, t_descender, t_left = measures(twin[0])
        t_widths = twin[1]["widths"]
        # (the twin's baseline and room, times detail: every glyph then stands where it stood)
        height, descender, left = t_height * d, t_descender * d, t_left * d
        widths = [w * d for w in t_widths]
    slant_room = int(math.ceil(abs(face.get("slant", 0.0)) * 4.6 * s))
    cell_w = max(widths) + slant_room + 2
    cell_h = height + descender
    assert cell_w <= 128 and cell_h <= 128, (cell_w, cell_h)
    rows = (95 + COLUMNS - 1) // COLUMNS
    big = Image.new("L", (cell_w * COLUMNS * SUPER, cell_h * rows * SUPER), 0)
    d = ImageDraw.Draw(big)
    for g in range(95):
        x0, y0 = (g % COLUMNS) * cell_w, (g // COLUMNS) * cell_h
        if chr(32 + g) not in blank:
            draw_strokes(d, gl[chr(32 + g)], face, (x0 + left) * SUPER, (y0 + height) * SUPER, SUPER, seed=g)
    a = np.asarray(big, dtype=np.float32).reshape(cell_h * rows, SUPER, cell_w * COLUMNS, SUPER).mean(axis=(1, 3))
    ink = np.rint(a / 255.0 * LEVELS).astype(np.uint8)
    # nothing of a glyph may fall outside its cell: the next cell's ink would be read as its own
    for g in range(95):
        x0, y0 = (g % COLUMNS) * cell_w, (g // COLUMNS) * cell_h
        cell = ink[y0:y0 + cell_h, x0:x0 + cell_w]
        # (a shade of less than half a pixel may reach the edge: the cell cuts it off, unseen)
        half = LEVELS // 2
        assert not (cell[:, -1] >= half).any() and not (cell[0] >= half).any() and not (cell[-1] >= half).any(), \
            "glyph %r touches its cell's edge" % chr(32 + g)
    # The screens draw a font's `height` rows and add its `descender` rows only when asked, which they
    # do not, so the tails of g, p and y would be lost: the record gives every row as `height`.
    record = {"atlas": face["atlas"], "first_char": 32, "glyphs": 95, "cell_width": cell_w, "cell_height": cell_h,
              "height": height + descender, "descender": 0, "spacing": 0, "fixed_width": 0, "detail": face["detail"],
              "soft": 1, "widths": widths}
    if twin:
        record["fine_of"] = face["fine_of"]
    return ink, record


def write_fonts(out):
    import quantise
    made = []
    for name, group in faces().items():
        records = []
        for face in group:
            twin = None
            if "fine_of" in face:
                twin = (group[face["fine_of"]], records[face["fine_of"]])
            ink, record = make_face(face, twin)
            quantise.write_indexed(os.path.join(out, face["atlas"]), ink)
            records.append(record)
            made.append(face["atlas"])
        with open(os.path.join(out, name + ".json"), "w") as f:
            f.write("[\n" + ",\n".join("  " + json.dumps(r) for r in records) + "\n]\n")
        made.append(name + ".json")
    return made


class Font:
    """A made font, read back as the game reads it."""

    def __init__(self, directory, name, index):
        with open(os.path.join(directory, name + ".json")) as f:
            self.r = json.load(f)[index]
        # (a pixel is ink where half of it is: the letter as it was before it was soft)
        self.atlas = np.array(Image.open(os.path.join(directory, self.r["atlas"]))) * 2 >= LEVELS
        self.line = self.r["height"] + self.r["descender"]
        self.detail = self.r.get("detail", 1)

    def advance(self, ch):
        g = ord(ch) - self.r["first_char"]
        if not 0 <= g < self.r["glyphs"]:
            g = ord("?") - self.r["first_char"]
        return (self.r["fixed_width"] or self.r["widths"][g]) + self.r.get("spacing", 0)

    def width(self, text):
        """In the font's own pixels."""
        return sum(self.advance(c) for c in text)

    def units(self, text):
        """In units of the screen, as the game measures (rounded up)."""
        return -(-self.width(text) // self.detail)

    def draw(self, target, x, y, text, value):
        """Draws onto a 2D array at the font's own pixels, top left at x, y."""
        cols = self.atlas.shape[1] // self.r["cell_width"]
        cw = self.r["cell_width"]
        for c in text:
            g = ord(c) - self.r["first_char"]
            if not 0 <= g < self.r["glyphs"]:
                g = ord("?") - self.r["first_char"]
            cell = self.atlas[(g // cols) * self.r["cell_height"]:(g // cols) * self.r["cell_height"] + self.line,
                              (g % cols) * cw:(g % cols + 1) * cw]
            h = min(cell.shape[0], target.shape[0] - y)
            w = min(cw, target.shape[1] - x)
            if h > 0 and w > 0 and x >= 0 and y >= 0:
                target[y:y + h, x:x + w][cell[:h, :w]] = value
            x += self.advance(c)
        return x


def lettering(text, face, k):
    """Words drawn straight from the strokes at k times the face's size: an array of 0 to 1."""
    gl = strokes()
    s = face["scale"] * k
    rx, ry = pen_reach(face["pen"])
    adv = [gl[c][0] * face.get("across", 1.0) * s + face["gap"] * s + 2 * rx * k for c in text]
    w = int(sum(adv) + 4 * rx * k + 8)
    h = int((TOP - BOTTOM) * s + 2 * ry * k + 8)
    big = Image.new("L", (w * SUPER, h * SUPER), 0)
    d = ImageDraw.Draw(big)
    x = rx * k + 4
    for c, a in zip(text, adv):
        draw_strokes(d, gl[c], face, x * SUPER, (TOP * s + ry * k + 4) * SUPER, k * SUPER, seed=ord(c))
        x += a
    return np.asarray(big, dtype=np.float32).reshape(h, SUPER, w, SUPER).mean(axis=(1, 3)) / 255.0


def specimen(fonts_dir, out):
    import quantise
    p = quantise.pal()
    made = []
    for name, group in faces().items():
        for i, face in enumerate(group):
            f = Font(fonts_dir, name, i)
            lines = ["".join(chr(32 + r * 32 + c) for c in range(32)) for r in range(3)]
            lines[2] = lines[2][:31]
            lines += ["", "Seven suns sit in a fold of dust called the Shoal.", "I wager I reach the dark before you. 0123456789"]
            w = max(f.width(t) for t in lines) + 24
            canvas = np.full((len(lines) * (f.line + 6) + 24, w), 2, dtype=np.uint8)
            for r, t in enumerate(lines):
                f.draw(canvas, 12, 12 + r * (f.line + 6), t, 16 if r < 4 else p["ramps"]["glow"][0] + 22)
            canvas = np.repeat(np.repeat(canvas, 2, axis=0), 2, axis=1)
            path = os.path.join(out, "font_%s_%d.png" % (name, i))
            quantise.write_indexed(path, canvas, p, clear=False)
            made.append(path)
    return made


def main():
    if sys.argv[1] == "--specimen":
        for path in specimen(sys.argv[2], sys.argv[3]):
            print(path)
    else:
        write_fonts(sys.argv[1])


if __name__ == "__main__":
    main()
