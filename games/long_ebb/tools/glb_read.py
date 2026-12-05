"""Reads the triangles of a binary glTF file (standard library only).

read(path) gives a list of parts: {"name", "colour" (r, g, b, 0 to 1), "extras" (the material's own
notes, {} if it has none), "points" [(x, y, z)], "triangles" [(a, b, c)]}, with each node's place applied.
"""

import json
import struct

_TYPES = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}
_COUNTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def _mul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def _node_matrix(node):
    if "matrix" in node:
        m = node["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    tx, ty, tz = node.get("translation", (0, 0, 0))
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    sx, sy, sz = node.get("scale", (1, 1, 1))
    rot = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
           [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
           [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[rot[0][0] * sx, rot[0][1] * sy, rot[0][2] * sz, tx],
            [rot[1][0] * sx, rot[1][1] * sy, rot[1][2] * sz, ty],
            [rot[2][0] * sx, rot[2][1] * sy, rot[2][2] * sz, tz],
            [0, 0, 0, 1]]


def read(path):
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
        code, n = _TYPES[a["componentType"]], _COUNTS[a["type"]]
        step = view.get("byteStride") or struct.calcsize(code) * n
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        rows = [struct.unpack_from("<" + code * n, blob, start + i * step) for i in range(a["count"])]
        return [r[0] for r in rows] if n == 1 else rows

    parts = []

    def walk(index, parent):
        node = doc["nodes"][index]
        matrix = _mul(parent, _node_matrix(node))
        if "mesh" in node:
            mesh = doc["meshes"][node["mesh"]]
            for primitive in mesh["primitives"]:
                if primitive.get("mode", 4) != 4:
                    continue
                points = [tuple(matrix[r][0] * p[0] + matrix[r][1] * p[1] + matrix[r][2] * p[2] + matrix[r][3]
                                for r in range(3)) for p in accessor(primitive["attributes"]["POSITION"])]
                order = accessor(primitive["indices"]) if "indices" in primitive else list(range(len(points)))
                colour, name, extras = (1.0, 1.0, 1.0), "", {}
                if "material" in primitive:
                    mat = doc["materials"][primitive["material"]]
                    name = mat.get("name", "")
                    colour = tuple(mat.get("pbrMetallicRoughness", {}).get("baseColorFactor", (1, 1, 1, 1))[:3])
                    extras = mat.get("extras", {})
                parts.append({"name": name, "colour": colour, "extras": extras, "points": points,
                              "triangles": [tuple(order[i:i + 3]) for i in range(0, len(order), 3)]})
        for child in node.get("children", []):
            walk(child, matrix)

    identity = [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
    for root in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        walk(root, identity)
    return parts
