"""A small canvas of palette indices that the pack's art scripts draw on, with the Python standard library alone.

    c = Canvas(width, height, fill=0)
    c.dot(x, y, i)                         one pixel (outside the canvas: nothing)
    c.rect(x, y, w, h, i)                  a filled rectangle
    c.polygon([(x, y), ...], i)            a filled polygon (a pixel by its middle; crossings counted, so concave works)
    c.ellipse(cx, cy, rx, ry, i)           a filled ellipse
    c.line(x0, y0, x1, y1, i, width=1)     a line, `width` pixels thick
    c.ramp(x, y, w, h, name, top, bottom)  a rectangle shaded down a palette ramp from level `top` to `bottom`,
                                           ordered-dithered between neighbouring levels
    c.outline(i)                           every clear pixel beside a drawn one becomes `i`
    c.blit(other, x, y)                    another canvas over this one (its 0 clear)
    c.crop(x, y, w, h)                     a new canvas of a part

`dither(x, y, level)` gives the whole level a fraction is drawn at, by a 4 by 4 Bayer pattern; `grain(x, y, seed)`
a number from 0 to 255 that depends only on its arguments (wood grain and the specks of plaster). Nothing is random:
the same calls draw the same pixels.
"""
import sys

sys.dont_write_bytecode = True

import palette

BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


def dither(x, y, level):
    """`level` (a fraction of a whole level) drawn at a whole one: the 4 by 4 Bayer threshold of (x, y)."""
    whole = int(level // 1)
    part = level - whole
    return whole + (1 if part * 16 > BAYER[y % 4][x % 4] + 0.5 else 0)


def grain(x, y, seed=0):
    n = (x * 374761393 + y * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return (n ^ (n >> 16)) & 255


class Canvas:
    def __init__(self, width, height, fill=0):
        self.width, self.height = width, height
        self.rows = [[fill] * width for _ in range(height)]

    def dot(self, x, y, i):
        if 0 <= x < self.width and 0 <= y < self.height:
            self.rows[y][x] = i

    def get(self, x, y):
        return self.rows[y][x] if 0 <= x < self.width and 0 <= y < self.height else 0

    def rect(self, x, y, w, h, i):
        for yy in range(max(0, y), min(self.height, y + h)):
            row = self.rows[yy]
            for xx in range(max(0, x), min(self.width, x + w)):
                row[xx] = i

    def polygon(self, points, i):
        ys = [p[1] for p in points]
        for y in range(max(0, int(min(ys))), min(self.height, int(max(ys)) + 1)):
            cy = y + 0.5
            xs = []
            for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1]):
                if (y0 <= cy < y1) or (y1 <= cy < y0):
                    xs.append(x0 + (cy - y0) * (x1 - x0) / (y1 - y0))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                for x in range(max(0, int(a + 0.5)), min(self.width, int(b + 0.5))):
                    self.rows[y][x] = i

    def ellipse(self, cx, cy, rx, ry, i):
        for y in range(max(0, int(cy - ry - 1)), min(self.height, int(cy + ry + 2))):
            for x in range(max(0, int(cx - rx - 1)), min(self.width, int(cx + rx + 2))):
                dx, dy = (x + 0.5 - cx) / max(rx, 0.01), (y + 0.5 - cy) / max(ry, 0.01)
                if dx * dx + dy * dy <= 1:
                    self.rows[y][x] = i

    def line(self, x0, y0, x1, y1, i, width=1):
        steps = max(abs(x1 - x0), abs(y1 - y0), 1)
        lo, hi = -(width // 2), width - width // 2
        for s in range(steps + 1):
            x = round(x0 + (x1 - x0) * s / steps)
            y = round(y0 + (y1 - y0) * s / steps)
            for dy in range(lo, hi):
                for dx in range(lo, hi):
                    self.dot(x + dx, y + dy, i)

    def ramp(self, x, y, w, h, name, top, bottom):
        for yy in range(h):
            level = top + (bottom - top) * (yy / max(1, h - 1))
            for xx in range(w):
                self.dot(x + xx, y + yy, palette.shade(name, dither(x + xx, y + yy, level)))

    def outline(self, i):
        drawn = [row[:] for row in self.rows]
        for y in range(self.height):
            for x in range(self.width):
                if drawn[y][x]:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    xx, yy = x + dx, y + dy
                    if 0 <= xx < self.width and 0 <= yy < self.height and drawn[yy][xx]:
                        self.rows[y][x] = i
                        break

    def blit(self, other, x, y):
        for yy in range(other.height):
            for xx in range(other.width):
                v = other.rows[yy][xx]
                if v:
                    self.dot(x + xx, y + yy, v)

    def crop(self, x, y, w, h):
        out = Canvas(w, h)
        for yy in range(h):
            for xx in range(w):
                out.rows[yy][xx] = self.get(x + xx, y + yy)
        return out

    def mirrored(self):
        out = Canvas(self.width, self.height)
        out.rows = [row[::-1] for row in self.rows]
        return out
