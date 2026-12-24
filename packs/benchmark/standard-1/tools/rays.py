"""Rays against triangles: a box tree in flat lists, for the light laid on the models and for the room's pictures.

Standard library only, so it is plain Python: some tens of thousands of rays a second on a processor. `share` runs a
function over many places on all processors; the tree is made before and is shared, not copied.
"""

import math
import multiprocessing
import os


class Tree:
    def __init__(self, triangles, leaf=4):
        """`triangles` is a list of (a, b, c), each a point."""
        n = len(triangles)
        self.rows = []
        lows, highs, mids = [], [], []
        for a, b, c in triangles:
            e = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
            f = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
            self.rows.append(a + e + f)
            low = (min(a[0], b[0], c[0]), min(a[1], b[1], c[1]), min(a[2], b[2], c[2]))
            high = (max(a[0], b[0], c[0]), max(a[1], b[1], c[1]), max(a[2], b[2], c[2]))
            lows.append(low)
            highs.append(high)
            mids.append((low[0] + high[0], low[1] + high[1], low[2] + high[2]))
        self.nodes = []  # (x0, y0, z0, x1, y1, z1, skip, items): in the order of a walk; skip = the node after this one
        order = list(range(n))
        work = [(order, -1)]
        # A walk in depth-first order, with each node's `skip` filled in when its part is done.
        nodes = self.nodes
        while work:
            items, mark = work.pop()
            if items is None:
                nodes[mark] = nodes[mark][:6] + (len(nodes), nodes[mark][7])
                continue
            x0 = min(lows[i][0] for i in items)
            y0 = min(lows[i][1] for i in items)
            z0 = min(lows[i][2] for i in items)
            x1 = max(highs[i][0] for i in items)
            y1 = max(highs[i][1] for i in items)
            z1 = max(highs[i][2] for i in items)
            here = len(nodes)
            if len(items) <= leaf:
                nodes.append((x0, y0, z0, x1, y1, z1, here + 1, tuple(items)))
                continue
            nodes.append((x0, y0, z0, x1, y1, z1, 0, None))
            spans = []
            for axis in range(3):
                spans.append(max(mids[i][axis] for i in items) - min(mids[i][axis] for i in items))
            axis = spans.index(max(spans))
            items.sort(key=lambda i: (mids[i][axis], i))
            half = len(items) // 2
            work.append((None, here))
            work.append((items[half:], -1))
            work.append((items[:half], -1))

    def hit(self, o, d, far=1e30, skip=-1):
        """The nearest triangle on the ray: (distance, index), or None."""
        ox, oy, oz = o
        dx, dy, dz = d
        ix = 1.0 / dx if abs(dx) > 1e-12 else 1e12
        iy = 1.0 / dy if abs(dy) > 1e-12 else 1e12
        iz = 1.0 / dz if abs(dz) > 1e-12 else 1e12
        nodes, rows = self.nodes, self.rows
        at, end, best = 0, len(nodes), -1
        while at < end:
            x0, y0, z0, x1, y1, z1, after, items = nodes[at]
            a = (x0 - ox) * ix
            b = (x1 - ox) * ix
            if a > b:
                a, b = b, a
            c = (y0 - oy) * iy
            e = (y1 - oy) * iy
            if c > e:
                c, e = e, c
            if c > a:
                a = c
            if e < b:
                b = e
            c = (z0 - oz) * iz
            e = (z1 - oz) * iz
            if c > e:
                c, e = e, c
            if c > a:
                a = c
            if e < b:
                b = e
            if a > b or b < 0.0 or a > far:
                at = after
                continue
            if items is not None:
                for i in items:
                    if i == skip:
                        continue
                    px, py, pz, ex, ey, ez, fx, fy, fz = rows[i]
                    hx = dy * fz - dz * fy
                    hy = dz * fx - dx * fz
                    hz = dx * fy - dy * fx
                    det = ex * hx + ey * hy + ez * hz
                    if -1e-18 < det < 1e-18:
                        continue
                    k = 1.0 / det
                    sx, sy, sz = ox - px, oy - py, oz - pz
                    u = k * (sx * hx + sy * hy + sz * hz)
                    if u < 0.0 or u > 1.0:
                        continue
                    qx = sy * ez - sz * ey
                    qy = sz * ex - sx * ez
                    qz = sx * ey - sy * ex
                    v = k * (dx * qx + dy * qy + dz * qz)
                    if v < 0.0 or u + v > 1.0:
                        continue
                    t = k * (fx * qx + fy * qy + fz * qz)
                    if 1e-7 < t < far:
                        far, best = t, i
            at += 1
        return (far, best) if best >= 0 else None

    def blocked(self, o, d, far=1e30):
        """Whether anything is on the ray nearer than `far`."""
        ox, oy, oz = o
        dx, dy, dz = d
        ix = 1.0 / dx if abs(dx) > 1e-12 else 1e12
        iy = 1.0 / dy if abs(dy) > 1e-12 else 1e12
        iz = 1.0 / dz if abs(dz) > 1e-12 else 1e12
        nodes, rows = self.nodes, self.rows
        at, end = 0, len(nodes)
        while at < end:
            x0, y0, z0, x1, y1, z1, after, items = nodes[at]
            a = (x0 - ox) * ix
            b = (x1 - ox) * ix
            if a > b:
                a, b = b, a
            c = (y0 - oy) * iy
            e = (y1 - oy) * iy
            if c > e:
                c, e = e, c
            if c > a:
                a = c
            if e < b:
                b = e
            c = (z0 - oz) * iz
            e = (z1 - oz) * iz
            if c > e:
                c, e = e, c
            if c > a:
                a = c
            if e < b:
                b = e
            if a > b or b < 0.0 or a > far:
                at = after
                continue
            if items is not None:
                for i in items:
                    px, py, pz, ex, ey, ez, fx, fy, fz = rows[i]
                    hx = dy * fz - dz * fy
                    hy = dz * fx - dx * fz
                    hz = dx * fy - dy * fx
                    det = ex * hx + ey * hy + ez * hz
                    if -1e-18 < det < 1e-18:
                        continue
                    k = 1.0 / det
                    sx, sy, sz = ox - px, oy - py, oz - pz
                    u = k * (sx * hx + sy * hy + sz * hz)
                    if u < 0.0 or u > 1.0:
                        continue
                    qx = sy * ez - sz * ey
                    qy = sz * ex - sx * ez
                    qz = sx * ey - sy * ex
                    v = k * (dx * qx + dy * qy + dz * qz)
                    if v < 0.0 or u + v > 1.0:
                        continue
                    if 1e-7 < k * (fx * qx + fy * qy + fz * qz) < far:
                        return True
            at += 1
        return False


def around(count):
    """Directions over the half ball about +z, more of them near it, the same every time: rows of (x, y, z)."""
    out = []
    for i in range(count):
        r = math.sqrt((i + 0.5) / count)
        a = i * 2.399963229728653
        out.append((r * math.cos(a), r * math.sin(a), math.sqrt(1 - r * r)))
    return out


_work = None


def _run(span):
    return [_work(i) for i in range(*span)]


def share(work, count, chunk=512):
    """[work(0), work(1), ...] on all processors. `work` may read whatever was made before the call."""
    global _work
    _work = work
    spans = [(i, min(i + chunk, count)) for i in range(0, count, chunk)]
    if len(spans) < 2 or not hasattr(os, "fork"):
        out = [_run(s) for s in spans]
    else:
        with multiprocessing.get_context("fork").Pool() as pool:
            out = pool.map(_run, spans, 1)
    return [row for part in out for row in part]
