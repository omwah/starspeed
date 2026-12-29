"""Paints a figure in full colour with soft edges, with the Python standard library alone: shapes laid one over another on a
clear picture, each shaded as if it were round and lit from the upper left, each throwing a little shadow on what is
under it. Places are in the figure's own units, `scale` pixels to one."""
import math

LIGHT = (-.62, -.62)            # where the light comes from, across and down


def mixed(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def between(v, a, b):
    t = max(0.0, min(1.0, (v - a) / (b - a)))
    return t * t * (3 - 2 * t)


class Paint:
    def __init__(self, width, height, scale):
        self.scale, self.w, self.h = scale, width * scale, height * scale
        self.at = [[(0.0, 0.0, 0.0, 0.0)] * self.w for _ in range(self.h)]     # colours 0 to 255 by how solid, and that

    def _lay(self, box, far, colour, volume, shadow, soft):
        """Lays the shape whose edge is `far(x, y)` away (less than 0 inside) within `box` (x0, y0, x1, y1)."""
        k, pad = self.scale, 6 if shadow else 1
        x0, y0, x1, y1 = box
        cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, max(.5, (x1 - x0) / 2), max(.5, (y1 - y0) / 2)
        edge = max(1.0, min(rx, ry) * .55)
        for py in range(max(0, int((y0 - pad) * k)), min(self.h, int((y1 + pad) * k) + 1)):
            row, y = self.at[py], (py + .5) / k
            for px in range(max(0, int((x0 - pad) * k)), min(self.w, int((x1 + pad) * k) + 1)):
                x = (px + .5) / k
                r, g, b, a = row[px]
                if shadow and a > 0:
                    dark = shadow * (1 - between(far(x - .9, y - 1.6), -2.5, 3.0))
                    if dark > 0:
                        r, g, b = r * (1 - dark), g * (1 - dark), b * (1 - dark)
                        row[px] = (r, g, b, a)
                d = far(x, y)
                cover = 1 - between(d * k, -.5 - soft * k, .5 + soft * k)
                if cover <= 0:
                    continue
                nx, ny = (x - cx) / rx, (y - cy) / ry
                c = colour(nx, ny) if callable(colour) else colour
                if volume:
                    lit = (nx * LIGHT[0] + ny * LIGHT[1]) * .5
                    rim = max(0.0, 1 + d / edge) ** 2            # (toward the edge it turns away)
                    up = 1 + volume * (lit * .55 + rim * (lit * .9 - .22))
                    c = tuple(max(0.0, min(255.0, v * up)) for v in c) if up <= 1 else mixed(c, (255, 246, 226), min(.6, (up - 1) * .55))
                row[px] = (c[0] * cover + r * (1 - cover), c[1] * cover + g * (1 - cover), c[2] * cover + b * (1 - cover),
                           cover + a * (1 - cover))

    def ellipse(self, cx, cy, rx, ry, colour, volume=1.0, shadow=0.0, soft=0.0):
        def far(x, y):
            u, v = (x - cx) / rx, (y - cy) / ry
            n = math.hypot(u, v)
            return -min(rx, ry) if n < 1e-6 else (n - 1) * n / math.hypot(u / rx, v / ry)
        self._lay((cx - rx, cy - ry, cx + rx, cy + ry), far, colour, volume, shadow, soft)

    def polygon(self, points, colour, volume=1.0, shadow=0.0, soft=0.0, round_=.8):
        """`round_`: how far the corners are rounded, outward."""
        edges = list(zip(points, points[1:] + points[:1]))

        def far(x, y):
            least, inside = 1e9, False
            for (ax, ay), (bx, by) in edges:
                ex, ey, wx, wy = bx - ax, by - ay, x - ax, y - ay
                t = max(0.0, min(1.0, (wx * ex + wy * ey) / (ex * ex + ey * ey or 1)))
                least = min(least, (wx - ex * t) ** 2 + (wy - ey * t) ** 2)
                if (ay > y) != (by > y) and x < ax + (y - ay) * ex / ey:
                    inside = not inside
            return (-math.sqrt(least) if inside else math.sqrt(least)) - round_
        xs, ys = [p[0] for p in points], [p[1] for p in points]
        self._lay((min(xs) - round_, min(ys) - round_, max(xs) + round_, max(ys) + round_), far, colour, volume, shadow, soft)

    def rect(self, x, y, w, h, colour, volume=1.0, shadow=0.0, soft=0.0, round_=.5):
        r = min(round_, w / 2 - .01, h / 2 - .01)
        self.polygon([(x + r, y + r), (x + w - r, y + r), (x + w - r, y + h - r), (x + r, y + h - r)], colour, volume, shadow, soft, r)

    def line(self, points, colour, thick=1.0, soft=0.0):
        """A stroke through the points, round at its ends."""
        for (ax, ay), (bx, by) in zip(points, points[1:]):
            def far(x, y, ax=ax, ay=ay, ex=bx - ax, ey=by - ay):
                t = max(0.0, min(1.0, ((x - ax) * ex + (y - ay) * ey) / (ex * ex + ey * ey or 1)))
                return math.hypot(x - ax - ex * t, y - ay - ey * t) - thick / 2
            t = thick / 2
            self._lay((min(ax, bx) - t, min(ay, by) - t, max(ax, bx) + t, max(ay, by) + t), far, colour, 0, 0, soft)

    def limb(self, points, thick, colour, volume=1.0, shadow=0.0, soft=0.0):
        """A stroke through the points, round at its ends, shaded as one shape."""
        t = thick / 2

        def far(x, y):
            least = 1e9
            for (ax, ay), (bx, by) in zip(points, points[1:]):
                ex, ey = bx - ax, by - ay
                at = max(0.0, min(1.0, ((x - ax) * ex + (y - ay) * ey) / (ex * ex + ey * ey or 1)))
                least = min(least, math.hypot(x - ax - ex * at, y - ay - ey * at))
            return least - t
        xs, ys = [p[0] for p in points], [p[1] for p in points]
        self._lay((min(xs) - t, min(ys) - t, max(xs) + t, max(ys) + t), far, colour, volume, shadow, soft)

    def put(self, other, x, y):
        """Lays another painting, of the same scale and solid all over, with its top left corner at (x, y)."""
        for down, row in enumerate(other.at):
            self.at[y * self.scale + down][x * self.scale:x * self.scale + other.w] = row

    def pixels(self):
        """The rows of the picture, each pixel (red, green, blue, how solid), 0 to 255."""
        out = []
        for row in self.at:
            line = []
            for r, g, b, a in row:
                n = int(a * 255 + .5)
                line.append((0, 0, 0, 0) if n == 0 else (*(max(0, min(255, int(v / a + .5))) for v in (r, g, b)), n))
            out.append(line)
        return out


def side_by_side(frames):
    return [[p for f in frames for p in f[y]] for y in range(len(frames[0]))]


def smaller(rows, n):
    """The picture `n` times smaller each way, each pixel the mean of those it covers."""
    out = []
    for y in range(0, len(rows), n):
        line = []
        for x in range(0, len(rows[0]), n):
            r = g = b = a = 0
            for row in rows[y:y + n]:
                for p in row[x:x + n]:
                    r, g, b, a = r + p[0] * p[3], g + p[1] * p[3], b + p[2] * p[3], a + p[3]
            line.append((0, 0, 0, 0) if a < n * n / 2 else (*(int(v / a + .5) for v in (r, g, b)), int(a / (n * n) + .5)))
        out.append(line)
    return out


def on_floor(rows, cx, cy, rx, ry, dark):
    """The picture with a soft shadow under it: black, `dark` solid at (cx, cy) and gone at `rx` across and `ry` down."""
    out = []
    for y, row in enumerate(rows):
        line = []
        for x, (r, g, b, a) in enumerate(row):
            under = dark * (1 - between(math.hypot((x + .5 - cx) / rx, (y + .5 - cy) / ry), .35, 1.0))
            over = a / 255
            all_ = over + under * (1 - over)
            n = int(all_ * 255 + .5)
            line.append((0, 0, 0, 0) if n == 0 else (*(int(v * over / all_ + .5) for v in (r, g, b)), n))
        out.append(line)
    return out
