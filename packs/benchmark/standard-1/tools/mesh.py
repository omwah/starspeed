"""Meshes for the set's models: faces, solids, and binary glTF files read and written (standard library only).

A face is (points, material): three or more points of a flat convex polygon, counter-clockwise seen from outside, and
the name of its material. The axes are those of the engine's glTF files: +y up, +z the nose, +x left. A material is a
row of `write`'s `materials`: {"colours": [[r, g, b], ...]} (0 to 255, from turned away from the light to turned to it;
one row is a colour with no light on it), with "lamp": True for one that has a glow.
"""

import json
import math
import struct

_TYPES = {5120: ("b", 127.0), 5121: ("B", 255.0), 5122: ("h", 32767.0), 5123: ("H", 65535.0), 5125: ("I", 1.0),
          5126: ("f", 1.0)}
_COUNTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def mul(a, k):
    return (a[0] * k, a[1] * k, a[2] * k)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = math.sqrt(dot(a, a))
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-30 else (0.0, 1.0, 0.0)


def normal(points):
    """The face's normal, by Newell's sum (it is right for any flat polygon)."""
    x = y = z = 0.0
    for i, a in enumerate(points):
        b = points[(i + 1) % len(points)]
        x += (a[1] - b[1]) * (a[2] + b[2])
        y += (a[2] - b[2]) * (a[0] + b[0])
        z += (a[0] - b[0]) * (a[1] + b[1])
    return unit((x, y, z))


def centre(points):
    n = len(points)
    return (sum(p[0] for p in points) / n, sum(p[1] for p in points) / n, sum(p[2] for p in points) / n)


def count(faces):
    return sum(len(f[0]) - 2 for f in faces)


def moved(faces, by=(0, 0, 0), scale=1.0, turn=None):
    """The faces scaled, turned by `turn` (a function of a point) and moved."""
    s = scale if isinstance(scale, tuple) else (scale, scale, scale)
    out = []
    for points, material in faces:
        row = []
        for p in points:
            p = (p[0] * s[0], p[1] * s[1], p[2] * s[2])
            if turn:
                p = turn(p)
            row.append((p[0] + by[0], p[1] + by[1], p[2] + by[2]))
        out.append((row, material))
    return out


def mirrored(faces):
    """The faces on the other side of the x = 0 plane, still counter-clockwise from outside."""
    return [([(-p[0], p[1], p[2]) for p in reversed(points)], material) for points, material in faces]


def turn_x(a):
    c, s = math.cos(a), math.sin(a)
    return lambda p: (p[0], c * p[1] - s * p[2], s * p[1] + c * p[2])


def turn_y(a):
    c, s = math.cos(a), math.sin(a)
    return lambda p: (c * p[0] + s * p[2], p[1], -s * p[0] + c * p[2])


def turn_z(a):
    c, s = math.cos(a), math.sin(a)
    return lambda p: (c * p[0] - s * p[1], s * p[0] + c * p[1], p[2])


def frame(n, up=(0.0, 0.0, 1.0)):
    """Two unit vectors that make a right-handed frame with n: (u, v), with v as near `up` as can be."""
    n = unit(n)
    if abs(dot(n, unit(up))) > 0.98:
        up = (1.0, 0.0, 0.0) if abs(n[0]) < 0.9 else (0.0, 1.0, 0.0)
    u = unit(cross(up, n))
    return u, cross(n, u)


def ring_solid(rings, material, caps=(True, True), closed=True):
    """The faces between rings of points (each the same number, counter-clockwise seen from the last ring's end)."""
    out = []
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n if closed else n - 1):
            j = (i + 1) % n
            quad = [a[i], a[j], b[j], b[i]]
            quad = [p for k, p in enumerate(quad) if dot(sub(p, quad[k - 1]), sub(p, quad[k - 1])) > 1e-18]
            if len(quad) > 2:
                out.append((quad, material))
    if caps[0]:
        out.append((list(reversed(rings[0])), material))
    if caps[1]:
        out.append((list(rings[-1]), material))
    return out


def box(low, high, material, bevel=0.0):
    """A box along the axes; with `bevel`, its edges along z are cut."""
    (x0, y0, z0), (x1, y1, z1) = low, high
    if bevel:
        b = bevel
        ring = [(x0 + b, y0), (x1 - b, y0), (x1, y0 + b), (x1, y1 - b), (x1 - b, y1), (x0 + b, y1), (x0, y1 - b),
                (x0, y0 + b)]
    else:
        ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    return ring_solid([[(x, y, z0) for x, y in ring], [(x, y, z1) for x, y in ring]], material)


def tube(a, b, radius, material, sides=8, radius_b=None, caps=(True, True), phase=0.0):
    """A cylinder (or a cone) from a to b."""
    radius_b = radius if radius_b is None else radius_b
    u, v = frame(sub(b, a), (0.0, 1.0, 0.0))
    rings = []
    for at, r in ((a, radius), (b, radius_b)):
        rings.append([add(at, add(mul(u, r * math.cos(phase + 2 * math.pi * i / sides)),
                                  mul(v, r * math.sin(phase + 2 * math.pi * i / sides)))) for i in range(sides)])
    return ring_solid(rings, material, caps)


def lathe(profile, material, sides=16, caps=(False, False), phase=0.0):
    """Rings about the z axis: the profile is rows of (z, radius) with z rising."""
    rings = [[(r * math.cos(phase + 2 * math.pi * i / sides), r * math.sin(phase + 2 * math.pi * i / sides), z)
              for i in range(sides)] for z, r in profile]
    return ring_solid(rings, material, caps)


def loft(sections, material, caps=(True, True)):
    """A solid through sections (z, [(x, y), ...]), each counter-clockwise seen from the nose, z rising."""
    return ring_solid([[(x, y, z) for x, y in ring] for z, ring in sections], material, caps)


def ball(steps):
    """A unit ball of 20 x 4^steps triangles, as faces with no material name."""
    g = (1 + math.sqrt(5)) / 2
    p = [unit(q) for q in ((-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g),
                           (0, 1, -g), (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1))]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
             (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10),
             (8, 6, 7), (9, 8, 1)]
    for _ in range(steps):
        middle, out = {}, []

        def half(a, b):
            key = (a, b) if a < b else (b, a)
            if key not in middle:
                middle[key] = len(p)
                p.append(unit(mul(add(p[a], p[b]), 0.5)))
            return middle[key]
        for a, b, c in faces:
            ab, bc, ca = half(a, b), half(b, c), half(c, a)
            out += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = out
    return [([p[a], p[b], p[c]], "") for a, b, c in faces]


# --- glTF files --------------------------------------------------------------------------------------------------


def _mat_mul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def node_matrix(node):
    if "matrix" in node:
        m = node["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    tx, ty, tz = node.get("translation", (0, 0, 0))
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    sx, sy, sz = node.get("scale", (1, 1, 1))
    return [[(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y - z * w) * sy, 2 * (x * z + y * w) * sz, tx],
            [2 * (x * y + z * w) * sx, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z - x * w) * sz, ty],
            [2 * (x * z - y * w) * sx, 2 * (y * z + x * w) * sy, (1 - 2 * (x * x + y * y)) * sz, tz],
            [0, 0, 0, 1]]


def apply(m, p):
    return (m[0][0] * p[0] + m[0][1] * p[1] + m[0][2] * p[2] + m[0][3],
            m[1][0] * p[0] + m[1][1] * p[1] + m[1][2] * p[2] + m[1][3],
            m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + m[2][3])


def load(path):
    """The file's JSON part and a function that reads an accessor of it as rows of numbers."""
    with open(path, "rb") as f:
        data = f.read()
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or length != len(data):
        raise ValueError(path + ": not a binary glTF 2 file")
    at, doc, blob = 12, None, b""
    while at < length:
        size, kind = struct.unpack_from("<II", data, at)
        body = data[at + 8:at + 8 + size]
        if kind == 0x4E4F534A:
            doc = json.loads(body)
        elif kind == 0x004E4942:
            blob = body
        at += 8 + size

    def accessor(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        (code, most), n = _TYPES[a["componentType"]], _COUNTS[a["type"]]
        step = view.get("byteStride") or struct.calcsize(code) * n
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        rows = [struct.unpack_from("<" + code * n, blob, start + i * step) for i in range(a["count"])]
        if a.get("normalized"):
            rows = [tuple(max(-1.0, x / most) for x in r) for r in rows]
        return [r[0] for r in rows] if n == 1 else rows

    return doc, accessor


def read(path):
    """The faces (triangles) of a file, each node's place applied, and its materials by name: {"rgb", "glow"}."""
    doc, accessor = load(path)
    faces, materials = [], {}

    def walk(index, parent):
        node = doc["nodes"][index]
        matrix = _mat_mul(parent, node_matrix(node))
        if "mesh" in node:
            for primitive in doc["meshes"][node["mesh"]]["primitives"]:
                points = [apply(matrix, p) for p in accessor(primitive["attributes"]["POSITION"])]
                order = accessor(primitive["indices"]) if "indices" in primitive else range(len(points))
                row = doc["materials"][primitive["material"]] if "material" in primitive else {}
                name = row.get("name", "plain")
                rgb = row.get("pbrMetallicRoughness", {}).get("baseColorFactor", (1, 1, 1, 1))[:3]
                materials[name] = {"rgb": tuple(round(255 * c) for c in rgb), "extras": row.get("extras", {}),
                                   "glow": max(row.get("emissiveFactor", (0, 0, 0))) > 0}
                order = list(order)
                for i in range(0, len(order), 3):
                    faces.append(([points[order[i]], points[order[i + 1]], points[order[i + 2]]], name))
        for child in node.get("children", []):
            walk(child, matrix)

    one = [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
    for root in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        walk(root, one)
    return faces, materials


def write(path, faces, materials, smooth=()):
    """Writes a file with one mesh, a primitive to a material, and gives the scale its places were divided by.

    Places are 16-bit whole numbers and normals 8-bit ones, so that a model of many triangles is a small file: the set's
    models/*.json gives the scale back. A material named in `smooth` has its normals run on over its edges.
    """
    most = max(abs(c) for points, _ in faces for p in points for c in p)
    step = most / 32767.0
    groups = {}
    for points, material in faces:
        groups.setdefault(material, []).append(points)
    blob, views, accessors, primitives, rows = bytearray(), [], [], [], []
    for name in sorted(groups):
        index, vertices, order = {}, bytearray(), []
        low, high = [40000] * 3, [-40000] * 3
        sums = {}
        soft = name in smooth
        if soft:
            for points in groups[name]:
                n = normal(points)
                for p in points:
                    key = tuple(round(c / step) for c in p)
                    sums[key] = add(sums.get(key, (0.0, 0.0, 0.0)), n)
        for points in groups[name]:
            n = normal(points)
            corners = []
            for p in points:
                place = tuple(round(c / step) for c in p)
                row = tuple(round(127 * c) for c in (unit(sums[place]) if soft else n))
                key = place + row
                at = index.get(key)
                if at is None:
                    at = index[key] = len(index)
                    vertices += struct.pack("<3hh3bb", *place, 0, *row, 0)
                    for k in range(3):
                        low[k], high[k] = min(low[k], place[k]), max(high[k], place[k])
                corners.append(at)
            for i in range(1, len(corners) - 1):
                order += [corners[0], corners[i], corners[i + 1]]
        wide = len(index) > 65535
        start = len(blob)
        blob += vertices
        views.append({"buffer": 0, "byteOffset": start, "byteLength": len(vertices), "byteStride": 12, "target": 34962})
        accessors.append({"bufferView": len(views) - 1, "componentType": 5122, "count": len(index), "type": "VEC3",
                          "min": low, "max": high})
        accessors.append({"bufferView": len(views) - 1, "byteOffset": 8, "componentType": 5120, "normalized": True,
                          "count": len(index), "type": "VEC3"})
        start = len(blob)
        blob += struct.pack("<%d%s" % (len(order), "I" if wide else "H"), *order)
        views.append({"buffer": 0, "byteOffset": start, "byteLength": len(blob) - start, "target": 34963})
        blob += b"\0" * (-len(blob) % 4)
        accessors.append({"bufferView": len(views) - 1, "componentType": 5125 if wide else 5123, "count": len(order),
                          "type": "SCALAR"})
        primitives.append({"attributes": {"POSITION": len(accessors) - 3, "NORMAL": len(accessors) - 2},
                           "indices": len(accessors) - 1, "material": len(rows)})
        look = materials[name]
        run = look["colours"]
        base = run[(len(run) - 1) * 3 // 4]
        row = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": [round(c / 255, 4) for c in base] + [1],
                                                      "metallicFactor": 0, "roughnessFactor": 1},
               "extras": {"colours": [list(c) for c in run]}}
        if look.get("lamp"):
            row["emissiveFactor"] = [round(c / 255, 4) for c in base]
        rows.append(row)
    doc = {"asset": {"version": "2.0", "generator": "Standard set 1 tools/mesh.py"},
           "extensionsUsed": ["KHR_mesh_quantization"], "extensionsRequired": ["KHR_mesh_quantization"],
           "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}], "meshes": [{"primitives": primitives}],
           "materials": rows, "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    return step
