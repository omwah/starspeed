"""Writes the coarser forms of the models the game draws when they are small on the picture: <name>_mid.glb and
<name>_far.glb beside each model in LEVELS.

    detail_levels.py <game dir>

A level is shown while the model's radius on the picture is under the level's pixels, so it may stray from the model by
a part of a pixel at that size. It is made from the model itself: its small loose pieces are left out (under PIECE
pixels across), and then corners are drawn onto their neighbours while the surface stays within STRAY pixels of where
it was and every border between two materials stays where it runs. No lamp is touched, so the lamps keep their places
and number, and a surface that closes on itself stays closed. tools/bodies3d.py and tools/fight_tables.py name the
files in the sets' lists. Standard library and numpy; the same on every run.
"""
import heapq
import json
import os
import struct
import sys

import numpy as np

# The levels of each model: the file's suffix and the pixels of radius under which it is shown, the finest first.
SHIP = (("mid", 120), ("far", 40))
WORLD = (("mid", 60), ("far", 25))
LEVELS = {}
for _name in ["ark" + loans for loans in ("", "_chart", "_weld", "_chart_weld", "_line", "_chart_line", "_weld_line",
                                          "_chart_weld_line", "_unfurled")]:
    LEVELS[_name] = SHIP
for _name in ("tug", "hornet", "maul", "kite", "hammer", "skiff"):
    LEVELS[_name] = SHIP
# (The forge has a small box or a fin wherever one looks, so its coarser forms begin sooner.)
LEVELS["anvil_station"] = (("mid", 200), ("far", 60))
for _name in ("margin", "lectern", "anvil", "slag", "shepherd", "lowwater"):
    LEVELS[_name] = WORLD

# Levels that are built, not simplified: the lines of the glass of the Sesh's domes and the windows, trees and ribs of the
# Vellid's rings are loose pieces, which the way above would leave out one by one. tools/bodies3d.py writes them, from tools/stations.py: the file's suffix, the pixels, the
# station's `detail`.
BUILT = {"lectern_station": (("mid", 600, -1), ("far", 180, -2), ("tiny", 90, -3)),
         "shepherd_station": (("mid", 600, -1), ("far", 180, -2), ("tiny", 90, -3))}

PIECE, STRAY = 1.5, 0.75
# How much a border between materials holds its place, beside the surface itself (1: as much; less lets the border
# stray further than the surface may).
BORDER = 0.1
# A level is kept only where it has at most this share of the triangles of the one before it.
WORTH = 0.85


def levels_of(game, name):
    """The levels of the model `name` whose files there are, as a set's list has them."""
    return [{"file": "%s_%s.glb" % (name, suffix), "under": under} for suffix, under, *_ in LEVELS.get(name, BUILT.get(name, ()))
            if os.path.exists(os.path.join(game, "models", "%s_%s.glb" % (name, suffix)))]


def read(path):
    """The file's document, and for each primitive its points, normals and triangles."""
    with open(path, "rb") as f:
        data = f.read()
    size = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + size])
    blob = data[28 + size:]
    if len(doc["meshes"]) != 1 or len(doc["nodes"]) != 1 or set(doc["nodes"][0]) - {"mesh", "name"}:
        raise ValueError(path + ": only one mesh, placed as it stands, is simplified")

    def values(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        kind = {5121: "<u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        if view.get("byteStride", 0) not in (0, np.dtype(kind).itemsize * wide):
            raise ValueError(path + ": interleaved points are not read")
        at = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(blob, kind, a["count"] * wide, at).reshape(a["count"], wide)

    parts = []
    for primitive in doc["meshes"][0]["primitives"]:
        if set(primitive["attributes"]) != {"POSITION", "NORMAL"}:
            raise ValueError(path + ": only points and their normals are kept")
        parts.append((values(primitive["attributes"]["POSITION"]).astype(float),
                      values(primitive["attributes"]["NORMAL"]).astype(float),
                      values(primitive["indices"]).reshape(-1, 3).astype(int)))
    return doc, parts


def unit(v):
    length = np.linalg.norm(v)
    return v / length if length > 0 else v


class Surface:
    """The model's triangles with the points at one place made one."""

    def __init__(self, doc, parts):
        places, self.faces, self.part, self.smooth_normal = {}, [], [], {}
        smooth = []
        for number, (points, normals, triangles) in enumerate(parts):
            agree = []
            for t in triangles:
                face = []
                for i in t:
                    key = tuple(np.round(points[i], 5))
                    at = places.setdefault(key, len(places))
                    self.smooth_normal[number, at] = normals[i]
                    face.append(at)
                a, b, c = (points[i] for i in t)
                flat = unit(np.cross(b - a, c - a))
                agree.append(min(float(flat @ normals[i]) for i in t) > 0.999)
                if len(set(face)) == 3:
                    self.faces.append(face)
                    self.part.append(number)
            # (A part whose normals are not its faces' own is a round one: its points keep their normals.)
            smooth.append(bool(np.mean(agree) < 0.9))
        self.smooth = smooth
        self.points = np.array(list(places), float)
        materials = doc.get("materials", [])
        self.lamp = [any(materials[p["material"]].get("emissiveFactor", [0, 0, 0]))
                     for p in doc["meshes"][0]["primitives"]]
        self.alive = [True] * len(self.faces)
        self.around = [set() for _ in places]
        for f, face in enumerate(self.faces):
            for v in face:
                self.around[v].add(f)

    def radius(self):
        middle = (self.points.max(0) + self.points.min(0)) / 2
        return float(np.linalg.norm(self.points - middle, axis=1).max())

    def drop_pieces(self, under):
        """Leaves out each loose piece with no lamp whose box is less than `under` across."""
        parent = list(range(len(self.points)))

        def root(x):
            while parent[x] != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x

        for face in self.faces:
            for v in face[1:]:
                parent[root(v)] = root(face[0])
        pieces = {}
        for f, face in enumerate(self.faces):
            pieces.setdefault(root(face[0]), []).append(f)
        for faces in pieces.values():
            corners = self.points[[v for f in faces for v in self.faces[f]]]
            if np.linalg.norm(corners.max(0) - corners.min(0)) < under and not any(self.lamp[self.part[f]]
                                                                                   for f in faces):
                for f in faces:
                    self.alive[f] = False
                    for v in self.faces[f]:
                        self.around[v].discard(f)

    def normal(self, face):
        a, b, c = self.points[face]
        return unit(np.cross(b - a, c - a))

    def quadrics(self):
        """For each point, the planes it is to stay near: its faces', and at a border between materials one standing
        on the border, so that the border stays where it runs."""
        q = np.zeros((len(self.points), 4, 4))
        edges = {}
        for f, face in enumerate(self.faces):
            if not self.alive[f]:
                continue
            n = self.normal(face)
            plane = np.append(n, -n @ self.points[face[0]])
            for k in range(3):
                q[face[k]] += np.outer(plane, plane)
                edges.setdefault(frozenset((face[k], face[(k + 1) % 3])), []).append(f)
        for edge, faces in edges.items():
            if len({self.part[f] for f in faces}) < 2 and len(faces) > 1:
                continue
            a, b = sorted(edge)
            for f in faces:
                n = unit(np.cross(self.points[b] - self.points[a], self.normal(self.faces[f])))
                plane = np.append(n, -n @ self.points[a])
                q[a] += BORDER * np.outer(plane, plane)
                q[b] += BORDER * np.outer(plane, plane)
        return q

    def neighbours(self, v):
        return {w for f in self.around[v] for w in self.faces[f]} - {v}

    def may_draw(self, v, u):
        """Whether the point v may be drawn onto its neighbour u: the surface keeps its shape's kind, no lamp is
        touched and no face turns over."""
        if any(self.lamp[self.part[f]] for f in self.around[v]):
            return False
        gone = [f for f in self.around[v] if u in self.faces[f]]
        if not gone or len(gone) > 2:
            return False
        third = {w for f in gone for w in self.faces[f]} - {u, v}
        if self.neighbours(v) & self.neighbours(u) != third:
            return False
        for f in self.around[v]:
            if u in self.faces[f]:
                continue
            was = self.normal(self.faces[f])
            now = self.normal([u if w == v else w for w in self.faces[f]])
            if was @ now < 0.3:
                return False
        return True

    def simplify(self, stray):
        q = self.quadrics()
        at = np.c_[self.points, np.ones(len(self.points))]

        def cost(v, u):
            return float(at[u] @ (q[v] + q[u]) @ at[u])

        queue = []
        for v in range(len(self.points)):
            for u in self.neighbours(v):
                heapq.heappush(queue, (cost(v, u), v, u))
        while queue:
            c, v, u = heapq.heappop(queue)
            if c > stray * stray:
                break
            if not self.around[v] or u not in self.neighbours(v):
                continue
            now = cost(v, u)
            if now > c + 1e-12:
                heapq.heappush(queue, (now, v, u))
                continue
            if not self.may_draw(v, u):
                continue
            for f in list(self.around[v]):
                if u in self.faces[f]:
                    self.alive[f] = False
                    for w in self.faces[f]:
                        self.around[w].discard(f)
                else:
                    self.faces[f] = [u if w == v else w for w in self.faces[f]]
                    self.around[u].add(f)
            self.around[v] = set()
            q[u] += q[v]
            for w in self.neighbours(u):
                heapq.heappush(queue, (cost(u, w), u, w))
                heapq.heappush(queue, (cost(w, u), w, u))

    def count(self):
        return sum(self.alive)


def write(path, doc, surface):
    blob, views, accessors, primitives = bytearray(), [], [], []

    def view(data, target):
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob.extend(data)
        return len(views) - 1

    for number, primitive in enumerate(doc["meshes"][0]["primitives"]):
        points, order, seen = [], [], {}
        for f, face in enumerate(surface.faces):
            if not surface.alive[f] or surface.part[f] != number:
                continue
            flat = surface.normal(face)
            for v in face:
                n = surface.smooth_normal.get((number, v)) if surface.smooth[number] else None
                n = flat if n is None else n
                key = (v, tuple(np.round(n, 4)))
                if key not in seen:
                    seen[key] = len(points)
                    points.append((surface.points[v], n))
                order.append(seen[key])
        if not order:
            continue
        first = len(accessors)
        for which in (0, 1):
            values = np.array([p[which] for p in points], "<f4")
            accessors.append({"bufferView": view(values.tobytes(), 34962), "componentType": 5126, "count": len(values),
                              "type": "VEC3"})
            if which == 0:
                accessors[-1].update(min=[float(x) for x in values.min(0)], max=[float(x) for x in values.max(0)])
        accessors.append({"bufferView": view(np.array(order, "<u4").tobytes(), 34963), "componentType": 5125,
                          "count": len(order), "type": "SCALAR"})
        primitives.append(dict(primitive, attributes={"POSITION": first, "NORMAL": first + 1}, indices=first + 2))
    made = dict(doc, accessors=accessors, bufferViews=views, buffers=[{"byteLength": len(blob)}],
                meshes=[dict(doc["meshes"][0], primitives=primitives)])
    text = json.dumps(made, separators=(",", ":")).encode("ascii")
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) +
                struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) +
                bytes(blob))


def main():
    models = os.path.join(sys.argv[1], "models")
    for name, levels in LEVELS.items():
        doc, parts = read(os.path.join(models, name + ".glb"))
        before = Surface(doc, parts).count()
        report = ["%-18s %6d" % (name, before)]
        for suffix, under in levels:
            surface = Surface(doc, parts)
            pixel = surface.radius() / under
            surface.drop_pieces(PIECE * pixel)
            surface.simplify(STRAY * pixel)
            path = os.path.join(models, "%s_%s.glb" % (name, suffix))
            count = surface.count()
            if count <= WORTH * before:
                write(path, doc, surface)
                before = count
                report.append("%s under %d: %d" % (suffix, under, count))
            elif os.path.exists(path):
                os.remove(path)
        print("  ".join(report))


if __name__ == "__main__":
    main()
