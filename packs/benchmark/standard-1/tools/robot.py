"""The walkers of the room: a robot, posed frame by frame from its own animations (standard library only).

sources/robot.glb is "RobotExpressive" by Tomás Laulhé (Quaternius), CC0-1.0; ASSETS.toml says where it is from.
"""

import math

from mesh import apply, load, node_matrix


def _mul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def _slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0:
        b, d = [-x for x in b], -d
    if d > 0.9995:
        q = [x + (y - x) * t for x, y in zip(a, b)]
    else:
        w = math.acos(d)
        q = [(math.sin((1 - t) * w) * x + math.sin(t * w) * y) / math.sin(w) for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in q))
    return [x / n for x in q]


def _eyes(places, order):
    """The black parts by name: the two balls are "Eye", the bars over them (few triangles) stay "Black"."""
    first, up = {}, []

    def root(i):
        while up[i] != i:
            i = up[i]
        return i
    for p in places:
        up.append(first.setdefault(p, len(up)))
    for k in range(0, len(order), 3):
        a, b, c = (root(i) for i in order[k:k + 3])
        up[max(a, b)] = min(a, b)
        a, c = root(a), root(c)
        up[max(a, c)] = min(a, c)
    size = {}
    for k in range(0, len(order), 3):
        size[root(order[k])] = size.get(root(order[k]), 0) + 1
    return ["Eye" if size[root(order[k])] > 40 else "Black" for k in range(0, len(order), 3)]


class Robot:
    def __init__(self, path):
        self.doc, self.accessor = load(path)
        self.parents = {}
        for i, node in enumerate(self.doc["nodes"]):
            for c in node.get("children", []):
                self.parents[c] = i
        self.tracks = {}
        for row in self.doc["animations"]:
            tracks = []
            for channel in row["channels"]:
                s = row["samplers"][channel["sampler"]]
                tracks.append((channel["target"]["node"], channel["target"]["path"], self.accessor(s["input"]),
                               self.accessor(s["output"])))
            self.tracks[row["name"]] = tracks
        self.meshes = []
        for i, node in enumerate(self.doc["nodes"]):
            if "mesh" not in node:
                continue
            for p in self.doc["meshes"][node["mesh"]]["primitives"]:
                a = p["attributes"]
                order = self.accessor(p["indices"])
                skin = None
                if "skin" in node:
                    s = self.doc["skins"][node["skin"]]
                    back = [[[m[c * 4 + r] for c in range(4)] for r in range(4)]
                            for m in self.accessor(s["inverseBindMatrices"])]
                    skin = (s["joints"], back, self.accessor(a["JOINTS_0"]), self.accessor(a["WEIGHTS_0"]))
                name = self.doc["materials"][p["material"]]["name"]
                places = self.accessor(a["POSITION"])
                self.meshes.append((i, [name] * (len(order) // 3) if name != "Black" else _eyes(places, order), places,
                                    order, skin))

    def length(self, name):
        return max(t[-1] for _, path, t, _ in self.tracks[name] if path != "weights")

    def pose(self, name, at):
        """The triangles at `at` seconds of an animation: rows of (a, b, c, material)."""
        moved = {}
        for node, path, times, values in self.tracks[name]:
            if path == "weights":
                continue
            k = 0
            while k < len(times) - 2 and times[k + 1] < at:
                k += 1
            t = 0.0 if len(times) < 2 else max(0.0, min(1.0, (at - times[k]) / (times[k + 1] - times[k])))
            a, b = values[k], values[min(k + 1, len(values) - 1)]
            moved.setdefault(node, {})[path] = _slerp(a, b, t) if path == "rotation" else \
                [x + (y - x) * t for x, y in zip(a, b)]
        world = {}

        def matrix(i):
            if i not in world:
                node = dict(self.doc["nodes"][i], **moved.get(i, {}))
                if i in moved:
                    node.pop("matrix", None)
                m = node_matrix(node)
                world[i] = _mul(matrix(self.parents[i]), m) if i in self.parents else m
            return world[i]
        out = []
        for i, material, points, order, skin in self.meshes:
            if skin:
                joints, back, which, weights = skin
                bones = [_mul(matrix(j), b) for j, b in zip(joints, back)]
                place = []
                for p, js, ws in zip(points, which, weights):
                    q = [0.0, 0.0, 0.0]
                    for j, w in zip(js, ws):
                        if w > 0:
                            r = apply(bones[j], p)
                            q = [q[k] + w * r[k] for k in range(3)]
                    place.append(tuple(q))
            else:
                m = matrix(i)
                place = [apply(m, p) for p in points]
            for k in range(0, len(order), 3):
                out.append((place[order[k]], place[order[k + 1]], place[order[k + 2]], material[k // 3]))
        return out
