"""Writes models/*.glb from the models of tools/space-armada/ (Pocket Hearth's Space Armada Sampler, CC0 1.0) and
tools/survival-kit/ (Kenney's Survival Kit, CC0 1.0).

    python3 tools/models.py

The originals take the colour of each face from a small picture of plain squares, and their light from another. Here
each face is given the plain colour its square has, a material to a colour, and the faces that give light a material
that does, so that the models look the same with and without a graphics card. The points, the parts, the joints and the
clips are as they were; the clips the scene does not play are left out. The crew all have the same joints, so their
clips are written once, to a file of their own with no model in it: models/crew_moves.glb. Standard library only.
"""
import json
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TO = os.path.join(os.path.dirname(HERE), "models")

# Each model, and the clips of it that are kept.
MODELS = {
    "astronaut": [],
    "marine": [],
    "base_airlock": ["Open"],
    "base_turret_gun": [],
    "repair_bot": ["Idle", "Walk", "Work"],
    "base_landing_pad": [],
    "base_light": [],
    "cargo_crate": [],
}
# The clips of the crew, and the model they are taken from.
CREW = ("astronaut", ["Idle", "Walk", "Run", "Wave", "Work"])
# The part of the crew's hands that holds things. The marine comes with a rifle there, which is left out: the scene puts
# a model of its own in the hand.
EMPTY_HAND = {"marine": "item_r"}
SIZE = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_png(data):
    """The picture's width and its rows of red, green and blue."""
    at, packed, head, palette = 8, b"", None, b""
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + length]
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            packed += body
        at += 12 + length
    width, height, bits, colour = head[:4]
    assert bits == 8 and colour in (2, 3, 6) and head[6] == 0, "a picture of 8 bits a channel is needed"
    step = {2: 3, 3: 1, 6: 4}[colour]
    raw, rows, above, at = zlib.decompress(packed), [], bytearray(width * step), 0
    for _ in range(height):
        kind, row = raw[at], bytearray(raw[at + 1:at + 1 + width * step])
        at += 1 + width * step
        for i in range(len(row)):
            a = row[i - step] if i >= step else 0
            b = above[i]
            c = above[i - step] if i >= step else 0
            if kind == 1:
                row[i] = (row[i] + a) & 255
            elif kind == 2:
                row[i] = (row[i] + b) & 255
            elif kind == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
                row[i] = (row[i] + near) & 255
        if colour == 3:
            rows.append([tuple(palette[3 * x:3 * x + 3]) for x in row])
        else:
            rows.append([tuple(row[x:x + 3]) for x in range(0, len(row), step)])
        above = row
    return width, rows


class Model:
    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        length = struct.unpack("<I", data[12:16])[0]
        self.json = json.loads(data[20:20 + length])
        self.bin = data[28 + length:]

    def view(self, number):
        v = self.json["bufferViews"][number]
        return self.bin[v.get("byteOffset", 0):][:v["byteLength"]]

    def elements(self, number):
        """An accessor's elements, as the bytes of each."""
        a = self.json["accessors"][number]
        size = SIZE[a["componentType"]] * WIDTH[a["type"]]
        step = self.json["bufferViews"][a["bufferView"]].get("byteStride", size)
        data = self.view(a["bufferView"])[a.get("byteOffset", 0):]
        return [data[i * step:i * step + size] for i in range(a["count"])]


def convert(source_file, name, clips, only_clips=False):
    """Writes models/<name>.glb; with `only_clips` it has the joints and the clips, and no points."""
    model = Model(os.path.join(HERE, source_file))
    old, out, binary = model.json, {}, bytearray()
    accessors, views, materials, numbers = [], [], [], {}

    def add(elements, like, target=None, bounds=False):
        a = old["accessors"][like] if isinstance(like, int) else like
        while len(binary) % 4:
            binary.append(0)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": sum(map(len, elements))}
        if target:
            view["target"] = target
        binary.extend(b"".join(elements))
        views.append(view)
        made = {"bufferView": len(views) - 1, "componentType": a["componentType"], "count": len(elements),
                "type": a["type"]}
        if a.get("normalized"):
            made["normalized"] = True
        if bounds:
            width = WIDTH[a["type"]]
            rows = [struct.unpack("<%df" % width, e) for e in elements]
            made["min"] = [min(r[k] for r in rows) for k in range(width)]
            made["max"] = [max(r[k] for r in rows) for k in range(width)]
        accessors.append(made)
        return len(accessors) - 1

    def picture(material, key):
        at = material
        for k in key:
            at = at[k]
        image = old["images"][old["textures"][at["index"]]["source"]]
        if "uri" in image:
            with open(os.path.join(HERE, os.path.dirname(source_file), os.path.basename(image["uri"])), "rb") as f:
                return read_png(f.read())
        return read_png(model.view(image["bufferView"]))

    source = old["materials"][0]
    width, colours = picture(source, ("pbrMetallicRoughness", "baseColorTexture"))
    lights = picture(source, ("emissiveTexture",))[1] if "emissiveTexture" in source else None

    def linear(c):
        # (The engine shows a material's colour as it stands: the picture's own number is kept.)
        return round(c / 255, 4)

    def material(colour, light):
        key = (colour, light)
        if key not in numbers:
            numbers[key] = len(materials)
            made = {"name": "%s_%02x%02x%02x" % (("light" if light else "plain",) + colour),
                    "pbrMetallicRoughness": {"baseColorFactor": [linear(c) for c in colour] + [1],
                                             "metallicFactor": 0}}
            if light:
                made["emissiveFactor"] = [linear(c) for c in colour]
            materials.append(made)
        return numbers[key]

    meshes = []
    for mesh in [] if only_clips else old["meshes"]:
        primitives = []
        for prim in mesh["primitives"]:
            have = {k: model.elements(v) for k, v in prim["attributes"].items()}
            corners = [int.from_bytes(e, "little") for e in model.elements(prim["indices"])]
            # (The points that go with the hand's part alone.)
            held = set()
            if name in EMPTY_HAND:
                joint = [old["nodes"][n]["name"] for n in old["skins"][0]["joints"]].index(EMPTY_HAND[name])
                joints = old["accessors"][prim["attributes"]["JOINTS_0"]]
                letter = {5121: "B", 5123: "H"}[joints["componentType"]]
                assert old["accessors"][prim["attributes"]["WEIGHTS_0"]]["componentType"] == 5126
                for i, (j, w) in enumerate(zip(have["JOINTS_0"], have["WEIGHTS_0"])):
                    if sum(share for one, share in zip(struct.unpack("<4" + letter, j), struct.unpack("<4f", w))
                           if one == joint) > 0.99:
                        held.add(i)
            faces = {}
            for t in range(0, len(corners), 3):
                three = corners[t:t + 3]
                if held.issuperset(three):
                    continue
                uv = [struct.unpack("<2f", have["TEXCOORD_0"][i]) for i in three]
                u, v = (sum(p[k] for p in uv) / 3 for k in (0, 1))
                x, y = int(u % 1 * width) % width, int(v % 1 * len(colours)) % len(colours)
                faces.setdefault(material(colours[y][x], lights is not None and max(lights[y][x]) > 8), []).extend(three)
            for number in sorted(faces):
                used = sorted(set(faces[number]))
                place = {old_at: new for new, old_at in enumerate(used)}
                attributes = {}
                for k in prim["attributes"]:
                    if k in ("POSITION", "NORMAL", "JOINTS_0", "WEIGHTS_0"):
                        attributes[k] = add([have[k][i] for i in used], prim["attributes"][k], 34962, k == "POSITION")
                indices = [struct.pack("<H", place[i]) for i in faces[number]]
                primitives.append({"attributes": attributes, "material": number,
                                   "indices": add(indices, {"componentType": 5123, "type": "SCALAR"}, 34963)})
        meshes.append({"name": mesh["name"], "primitives": primitives})

    out["asset"] = {"version": "2.0", "generator": "tools/models.py",
                    "copyright": ("Kenney" if "survival-kit" in source_file else "Pocket Hearth") + ", CC0 1.0"}
    out["scene"], out["scenes"], out["nodes"] = 0, old["scenes"], old["nodes"]
    if only_clips:
        out["nodes"] = [{k: v for k, v in node.items() if k not in ("mesh", "skin")} for node in old["nodes"]]
    else:
        out["meshes"], out["materials"] = meshes, materials
    if "skins" in old and not only_clips:
        out["skins"] = []
        for skin in old["skins"]:
            made = dict(skin)
            made["inverseBindMatrices"] = add(model.elements(skin["inverseBindMatrices"]), skin["inverseBindMatrices"])
            out["skins"].append(made)
    kept = [a for a in old.get("animations", []) if a["name"] in clips]
    if kept:
        out["animations"], times = [], {}
        for clip in kept:
            samplers = []
            for s in clip["samplers"]:
                if s["input"] not in times:
                    times[s["input"]] = add(model.elements(s["input"]), s["input"], bounds=True)
                samplers.append({**s, "input": times[s["input"]], "output": add(model.elements(s["output"]), s["output"])})
            out["animations"].append({"name": clip["name"], "channels": clip["channels"], "samplers": samplers})
    while len(binary) % 4:
        binary.append(0)
    out["accessors"], out["bufferViews"], out["buffers"] = accessors, views, [{"byteLength": len(binary)}]
    text = json.dumps(out, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(os.path.join(TO, name + ".glb"), "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text)
        f.write(struct.pack("<I4s", len(binary), b"BIN\0") + bytes(binary))
    faces = sum(accessors[p["indices"]]["count"] // 3 for m in meshes for p in m["primitives"])
    print("%s.glb: %d triangles, %d colours, %d bytes" % (name, faces, len(materials), 28 + len(text) + len(binary)))


if __name__ == "__main__":
    os.makedirs(TO, exist_ok=True)
    for name, clips in MODELS.items():
        convert("space-armada/%s.glb" % name, name, clips)
    convert("space-armada/%s.glb" % CREW[0], "crew_moves", CREW[1], only_clips=True)
    convert("survival-kit/tool-hammer.glb", "hammer", [])
