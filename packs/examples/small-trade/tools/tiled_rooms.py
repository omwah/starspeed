"""Writes rooms/store_room.tmj: Pell's store room as a map of the Tiled editor, exported as JSON, from which
`starspeed-pack room import` makes rooms/store_room.json. Python standard library alone; Tiled need not be
installed (open the file in Tiled 1.10 or later to see and change it, then import it again).

    python3 tools/tiled_rooms.py [<out folder: the pack's directory>]
    python3 tools/tiled_rooms.py --check     # exits 1 if rooms/store_room.tmj is not what this writes
    starspeed-pack room import rooms/store_room.tmj

The map is 80 by 45 tiles of 8 pixels, the room's 640 by 360 units (a pixel of the map is a unit of the room).
Its layers, as docs/modding/experimental/tiled-rooms.md tells:

    backdrop       an image layer: ../pictures/store_room.png
    objects        the doorway (an exit back to the lamp hall), the shelves and Dobb's ledger, rectangles, each
                   walking to a point of the layer marks
    marks          the points the objects' walk_to name
    entries        the point hall, by which the lamp hall's way comes in
    walkable       the floor (a polygon) and the walk behind the counter (a rectangle)
    walk_behinds   the counter, a rectangle with its baseline
    actors         the captain (the player's) and Dobb, points where their feet are

and the map's properties give the room's seed and its scale line. The file is written in the form Tiled writes
it (its keys sorted, one to a line): nothing here is random, and the same bytes come out on every run.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def prop(name, kind, value):
    return {"name": name, "type": kind, "value": value}


class Layers:
    def __init__(self):
        self.layers = []
        self.next_object = 1

    def layer(self, name, objects):
        self.layers.append({"draworder": "topdown", "id": len(self.layers) + 1, "name": name, "objects": objects,
                            "opacity": 1, "type": "objectgroup", "visible": True, "x": 0, "y": 0})

    def obj(self, name, x, y, w=0, h=0, props=(), **shape):
        o = {"height": h, "id": self.next_object, "name": name, "rotation": 0, "type": "", "visible": True,
             "width": w, "x": x, "y": y}
        o.update(shape)
        if props:
            o["properties"] = list(props)
        self.next_object += 1
        return o

    def point(self, name, x, y, props=()):
        return self.obj(name, x, y, props=props, point=True)

    def rect(self, name, x, y, w, h, props=()):
        return self.obj(name, x, y, w, h, props)

    def polygon(self, name, corners, props=()):
        x0, y0 = corners[0]
        return self.obj(name, x0, y0, props=props, polygon=[{"x": x - x0, "y": y - y0} for x, y in corners])


def store_room():
    m = Layers()
    m.layers.append({"id": 1, "image": "../pictures/store_room.png", "imageheight": 360, "imagewidth": 640,
                     "name": "backdrop", "opacity": 1, "repeatx": False, "repeaty": False, "type": "imagelayer",
                     "visible": True, "x": 0, "y": 0})
    # (The marks first: the objects name them by their numbers.)
    marks = [m.point("doorway_stand", 92, 318), m.point("shelves_stand", 272, 312),
             m.point("ledger_stand", 442, 314)]
    stand = {mark["name"]: mark["id"] for mark in marks}
    m.layer("objects", [
        m.rect("doorway", 36, 92, 104, 190,
               [prop("name", "string", "The way back to the lamp hall"),
                prop("walk_to", "object", stand["doorway_stand"]), prop("facing", "string", "w"),
                prop("exit", "string", "lamp_wheel:store")]),
        m.rect("shelves", 186, 84, 172, 136,
               [prop("name", "string", "The shelves of goods"),
                prop("walk_to", "object", stand["shelves_stand"]), prop("facing", "string", "n")]),
        m.rect("ledger", 418, 244, 48, 12,
               [prop("name", "string", "Dobb's ledger"),
                prop("walk_to", "object", stand["ledger_stand"]), prop("facing", "string", "n")]),
    ])
    m.layer("marks", marks)
    m.layer("entries", [m.point("hall", 100, 322, [prop("facing", "string", "e")])])
    m.layer("walkable", [
        m.polygon("floor", [(16, 302), (624, 302), (636, 354), (4, 354)]),
        m.rect("behind_counter", 404, 284, 192, 10),
    ])
    m.layer("walk_behinds", [m.rect("counter", 392, 254, 216, 46, [prop("baseline", "int", 300)])])
    m.layer("actors", [
        m.point("captain", 100, 322,
                [prop("costume", "string", "captain"), prop("facing", "string", "e"), prop("speed", "int", 100),
                 prop("player", "bool", True)]),
        m.point("keeper", 520, 290,
                [prop("name", "string", "Dobb, Pell's storekeeper"), prop("costume", "string", "keeper"),
                 prop("facing", "string", "s"), prop("speed", "int", 80)]),
    ])
    return {"compressionlevel": -1, "height": 45, "infinite": False, "layers": m.layers,
            "nextlayerid": len(m.layers) + 1, "nextobjectid": m.next_object, "orientation": "orthogonal",
            "properties": [prop("scale_far", "string", "284, 90"), prop("scale_near", "string", "354, 108"),
                           prop("seed", "int", 11)],
            "renderorder": "right-down", "tiledversion": "1.10.2", "tileheight": 8, "tilesets": [], "tilewidth": 8,
            "type": "map", "version": "1.10", "width": 80}


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    out = args[0] if args else ROOT
    path = os.path.join(out, "rooms", "store_room.tmj")
    want = json.dumps(store_room(), indent=1, sort_keys=True, ensure_ascii=False) + "\n"
    if "--check" in sys.argv:
        have = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        if have != want:
            print("rooms/store_room.tmj is not what tiled_rooms.py writes")
            sys.exit(1)
        print("rooms/store_room.tmj is as written")
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(want)
    print("wrote", os.path.relpath(path, out))


if __name__ == "__main__":
    main()
