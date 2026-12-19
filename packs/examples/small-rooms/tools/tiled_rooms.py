"""Writes the maps of Small Rooms' two rooms in the Tiled editor's JSON form, from which `starspeed-pack room import`
makes the rooms' set files. Python standard library alone; Tiled need not be installed (open a map in Tiled 1.10 or
later to see and change it, then import it again).

    python3 tools/tiled_rooms.py [<out folder: the pack's directory>]
    python3 tools/tiled_rooms.py --check     # exits 1 if a map is not what this writes
    starspeed-pack room import rooms/chandlery.tmj
    starspeed-pack room import rooms/workshop.tmj

Each map is 80 by 45 tiles of 8 pixels, the room's 640 by 360 units (a pixel of the map is a unit of the room), and
its places are tools/layout.py's, which the backdrops are drawn from. The layers (docs/modding/experimental/
tiled-rooms.md):

    backdrop       an image layer: ../pictures/chandlery.png, ../pictures/workshop.png
    objects        hotspots (rectangles) and sprite objects (points, with the property sprite): the chandlery's door,
                   window, tide clock, curtain, barrels, bell, ship in a bottle and Maren; the workshop's doorway,
                   pegboard, key, signal lantern, stove, fire, workbench and high window. Exits say where they go
                   (exit: leave, or room:entry); walk_to names a point of the layer marks
    marks          the points the objects' walk_to name
    entries        street and workshop (the chandlery), shop (the workshop)
    walkable       the floor (a polygon), and a hole of the class "hole" (the barrels' foot; the workbench's)
    walk_behinds   the counter and the barrels; the workbench's top and its two trestles
    actors         the captain, the player's, where the room puts its feet with no entry

and the map's properties give each room's seed and its scale line. A map cannot hold an object's states: they are
written once by hand in the set file (the tide clock's, Maren's, the lantern's and the fire's), and each import keeps
them. The files are written in the form Tiled writes (keys sorted, one to a line): the same bytes on every run.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)  # (run with python3 -I too, as the tests run it)

import layout  # noqa: E402
ROOT = os.path.dirname(HERE)


def prop(name, kind, value):
    return {"name": name, "type": kind, "value": value}


def text(name, value):
    return prop(name, "string", value)


class Map:
    def __init__(self, backdrop):
        self.layers = [{"id": 1, "image": "../pictures/%s.png" % backdrop, "imageheight": 360, "imagewidth": 640,
                        "name": "backdrop", "opacity": 1, "repeatx": False, "repeaty": False, "type": "imagelayer",
                        "visible": True, "x": 0, "y": 0}]
        self.next_object = 1
        self.marks = []

    def layer(self, name, objects):
        self.layers.append({"draworder": "topdown", "id": len(self.layers) + 1, "name": name, "objects": objects,
                            "opacity": 1, "type": "objectgroup", "visible": True, "x": 0, "y": 0})

    def obj(self, name, x, y, w=0, h=0, props=(), kind="", **shape):
        o = {"height": h, "id": self.next_object, "name": name, "rotation": 0, "type": kind, "visible": True,
             "width": w, "x": x, "y": y}
        o.update(shape)
        if props:
            o["properties"] = list(props)
        self.next_object += 1
        return o

    def point(self, name, x, y, props=()):
        return self.obj(name, x, y, props=props, point=True)

    def rect(self, name, box, props=(), kind=""):
        x, y, w, h = box
        return self.obj(name, x, y, w, h, props, kind)

    def polygon(self, name, corners, props=(), kind=""):
        x0, y0 = corners[0]
        return self.obj(name, x0, y0, props=props, kind=kind,
                        polygon=[{"x": x - x0, "y": y - y0} for x, y in corners])

    def stand(self, name, x, y, facing):
        """A point of marks where the captain stands to act on `name`: its walk_to (an object reference) and facing."""
        mark = self.point(name + "_stand", x, y)
        self.marks.append(mark)
        return [prop("walk_to", "object", mark["id"]), text("facing", facing)]

    def json(self, seed, scale):
        (far_y, far), (near_y, near) = scale
        return {"compressionlevel": -1, "height": 45, "infinite": False, "layers": self.layers,
                "nextlayerid": len(self.layers) + 1, "nextobjectid": self.next_object, "orientation": "orthogonal",
                "properties": [text("scale_far", "%d, %d" % (far_y, far)),
                               text("scale_near", "%d, %d" % (near_y, near)), prop("seed", "int", seed)],
                "renderorder": "right-down", "tiledversion": "1.10.2", "tileheight": 8, "tilesets": [],
                "tilewidth": 8, "type": "map", "version": "1.10", "width": 80}


def chandlery():
    L = layout.SHOP
    m = Map("chandlery")
    objects = [
        m.rect("front_door", L["front_door"],
               [text("name", "The door to the quay"), text("exit", "leave")] + m.stand("front_door", 62, 264, "n")),
        m.rect("window", L["window"], [text("name", "The window on the harbour")] + m.stand("window", 190, 262, "n")),
        m.point("clock", *L["clock_at"],
                [text("name", "The tide clock"), text("sprite", "tide_clock")] + m.stand("clock", 292, 262, "n")),
        m.rect("curtain", L["doorway"],
               [text("name", "The way to the workshop"), text("exit", "workshop:shop")] +
               m.stand("curtain", 366, 262, "n")),
        m.rect("barrels", (204, 244, 46, 36),
               [text("name", "Barrels of pine tar")] + m.stand("barrels", 228, 338, "n")),
        m.rect("bell", (436, 182, 22, 16), [text("name", "The counter bell")] + m.stand("bell", 448, 292, "n")),
        m.rect("bottle", L["bottle"], [text("name", "A ship in a bottle")] + m.stand("bottle", 580, 292, "n")),
        m.point("maren", *L["maren_at"],
                [text("name", "Maren, the chandler"), text("sprite", "maren")] + m.stand("maren", 504, 292, "n")),
    ]
    m.layer("objects", objects)
    m.layer("marks", m.marks)
    m.layer("entries", [m.point("street", 62, 272, [text("facing", "s")]),
                        m.point("workshop", 366, 268, [text("facing", "s")])])
    m.layer("walkable", [m.polygon("floor", L["walkable"]), m.polygon("barrels_foot", L["hole"], kind="hole")])
    m.layer("walk_behinds", [
        m.rect("counter", (414, 190, 226, 72), [prop("baseline", "int", 262)]),
        m.polygon("barrels", [(182, 280), (204, 280), (204, 244), (250, 244), (250, 280), (272, 280), (272, 326),
                              (182, 326)], [prop("baseline", "int", 322)]),
    ])
    m.layer("actors", [m.point("captain", 62, 272, [text("costume", "captain"), text("facing", "s"),
                                                     prop("speed", "int", 110), prop("player", "bool", True)])])
    return m.json(5, L["scale"])


def workshop():
    L = layout.WORKSHOP
    m = Map("workshop")
    x, y, w, h = L["bench"]
    objects = [
        m.rect("doorway", L["doorway"],
               [text("name", "The way back to the shop"), text("exit", "chandlery:workshop")] +
               m.stand("doorway", 66, 268, "w")),
        m.rect("pegboard", L["pegboard"],
               [text("name", "The pegboard of tools")] + m.stand("pegboard", 180, 270, "n")),
        m.point("key", *L["key_at"],
                [text("name", "A brass key"), text("sprite", "key")] + m.stand("key", 200, 270, "n")),
        m.point("lantern", *L["lantern_at"],
                [text("name", "The signal lantern"), text("sprite", "lantern")] + m.stand("lantern", 382, 276, "n")),
        m.rect("stove", L["stove"], [text("name", "The stove")] + m.stand("stove", 548, 280, "n")),
        m.point("fire", *L["fire_at"], [text("sprite", "fire")]),
        m.rect("bench", (x, y - 14, w, h + 14), [text("name", "The workbench")] + m.stand("bench", 330, 350, "n")),
        m.rect("high_window", (286, 40, 64, 40), [text("name", "The high window")]),
    ]
    m.layer("objects", objects)
    m.layer("marks", m.marks)
    m.layer("entries", [m.point("shop", 70, 274, [text("facing", "e")])])
    m.layer("walkable", [m.polygon("floor", L["walkable"]), m.polygon("bench_foot", L["hole"], kind="hole")])
    m.layer("walk_behinds", [
        m.rect("bench_top", (x - 2, y - 14, w + 4, 32), [prop("baseline", "int", 346)]),
        m.rect("left_trestle", (x + 10, y + 18, 26, h - 18), [prop("baseline", "int", 346)]),
        m.rect("right_trestle", (x + w - 36, y + 18, 26, h - 18), [prop("baseline", "int", 346)]),
    ])
    m.layer("actors", [m.point("captain", 70, 274, [text("costume", "captain"), text("facing", "e"),
                                                     prop("speed", "int", 110), prop("player", "bool", True)])])
    return m.json(9, L["scale"])


MAPS = {"chandlery": chandlery, "workshop": workshop}


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    out = args[0] if args else ROOT
    stale = False
    for name, made in MAPS.items():
        path = os.path.join(out, "rooms", name + ".tmj")
        want = json.dumps(made(), indent=1, sort_keys=True, ensure_ascii=False) + "\n"
        if "--check" in sys.argv:
            have = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
            if have != want:
                print("rooms/%s.tmj is not what tiled_rooms.py writes" % name)
                stale = True
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(want)
        print("wrote", os.path.relpath(path, out))
    if "--check" in sys.argv:
        if stale:
            sys.exit(1)
        print("the rooms' maps are as written")


if __name__ == "__main__":
    main()
