"""Writes the maps of Small Rooms' three rooms as the Tiled editor's JSON, painted with the tiles of rooms/tiles/, from
which `starspeed-pack room import` makes the rooms' set files and their backdrops. Python standard library alone; Tiled
need not be installed.

    python3 tools/tiled_rooms.py [<out folder: the pack's directory>]
    python3 tools/tiled_rooms.py --check     # exits 1 if a map is not what this writes
    starspeed-pack room import rooms/quay.tmj            (and chandlery.tmj, workshop.tmj)

This is how the maps were first laid out. A map is an ordinary one of Tiled's: open it, paint, move things, save and
import it, and this script is not needed again (it would write the map as it was).

Each map is 20 by 15 tiles of 64 by 48 pixels, the room's 1280 by 720 units (a pixel of the map is a unit of the room).
The pieces' places in the sheets and their shapes are tools/pieces.json's, which tools/sheets.py wrote. The layers
(docs/modding/experimental/tiled-rooms.md), the lowest first:

    floor, walls, fittings, furniture, goods     tile layers: the backdrop
    objects        hotspots (rectangles) and sprite objects (points, with the property sprite). Exits say where they go
                   (exit: room:entry, or leave); walk_to names a point of the layer marks
    marks          the points the objects' walk_to name
    entries        boat and shop (the quay), street and workshop (the chandlery), shop (the workshop)
    walkable       the floor (a polygon), and holes of the class "hole", the feet of what stands on it
    walk_behinds   the counter, and each thing on the floor by its shape, in as many parts as it takes
    actors         the captain, the player's, where the room puts its feet with no entry
    lamps          the light on the people near them: a point on each lamp, fire and lit window of the picture, with its
                   colour, its reach and its strength

The map's property seed is the room's. A map cannot hold
an object's states: they are written once by hand in the set file, and each import keeps them. The same bytes come out
on every run.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
with open(os.path.join(HERE, "pieces.json"), encoding="utf-8") as _f:
    SHEETS = json.load(_f)
PIECES = SHEETS["pieces"]
COLUMNS, (TW, TH) = SHEETS["columns"], SHEETS["tile"]
W, H = 20, 15
DEEP = SHEETS["floor"]                       # a unit of floor depth, in pixels
WALL = SHEETS["wall"]                        # the wall's height, in rows
FOOT = WALL * TH                             # where the wall meets the floor
MIDDLE = SHEETS["front_row"]                 # the row under the furniture in the middle of the floor
OIL, PANE = (255, 176, 84), (255, 196, 116)  # the light of an oil lamp, and of a lit window
STAND = 1.3                                  # how far from the wall one stands to look at what is on it


def at(d):
    """The picture's row at floor depth `d`, in units from the wall."""
    return round(FOOT + d * DEEP)


def prop(name, kind, value):
    return {"name": name, "type": kind, "value": value}


def text(name, value):
    return prop(name, "string", value)


def above(name, column, edge):
    """A piece stood with its lower edge under row `edge`: (name, column, row of its top)."""
    return name, column, edge - PIECES[name]["size"][1]


def baseline(y):
    return [prop("baseline", "int", y)]


class Map:
    def __init__(self, sheets):
        self.layers, self.next_object, self.marks, self.placed = [], 1, [], {}
        self.first, self.tilesets, first = {}, [], 1
        for sheet in sheets:
            self.first[sheet] = first
            self.tilesets.append({"firstgid": first, "source": "tiles/%s.tsj" % sheet})
            first += SHEETS["tiles"][sheet]

    def paint(self, name, stamps):
        """A tile layer: each stamp a piece, its column and its top row. An empty cell of a piece hides nothing."""
        cells = [0] * (W * H)
        for piece, column, row in stamps:
            p = PIECES[piece]
            (c0, r0), (w, h) = p["at"], p["size"]
            self.placed[piece] = (column, row)
            for j in range(h):
                for i in range(w):
                    if 0 <= row + j < H and 0 <= column + i < W and p["cells"][j][i] == "1":
                        cells[(row + j) * W + column + i] = self.first[p["sheet"]] + (r0 + j) * COLUMNS + c0 + i
        self.layers.append({"data": cells, "height": H, "id": len(self.layers) + 1, "name": name, "opacity": 1,
                            "type": "tilelayer", "visible": True, "width": W, "x": 0, "y": 0})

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
        return self.obj(name, *box, props=props, kind=kind)

    def polygon(self, name, corners, props=(), kind=""):
        x0, y0 = corners[0]
        return self.obj(name, x0, y0, props=props, kind=kind,
                        polygon=[{"x": x - x0, "y": y - y0} for x, y in corners])

    def stand(self, name, x, y, facing="n"):
        """A point of marks where the captain stands to act on `name`: its walk_to (an object reference) and facing."""
        mark = self.point(name + "_stand", x, y)
        self.marks.append(mark)
        return [prop("walk_to", "object", mark["id"]), text("facing", facing)]

    def box(self, piece):
        (column, row), (x, y, w, h) = self.placed[piece], PIECES[piece]["box"]
        x, y = x + column * TW, y + row * TH
        return x, y, w, min(y + h, H * TH - 1) - y

    def hole(self, piece, deep):
        """The floor under a thing `deep` units deep, a little more all round."""
        x, y, w, h = self.box(piece)
        left, right = max(32, x - 6), min(1248, x + w + 6)
        top, bottom = int(y + h - deep * DEEP - 4), min(706, y + h + 4)
        return self.rect(piece + "_foot", (left, top, right - left, bottom - top), kind="hole")

    def behind(self, piece):
        """The walk-behinds of a thing: a polygon for each part of it, so that what is seen through it stays seen."""
        (column, row), (_, y, _, h) = self.placed[piece], self.box(piece)
        out = []
        for shape in PIECES[piece]["shapes"]:
            corners = [(x + column * TW, min(v + row * TH, H * TH - 1)) for x, v in shape]
            if len({v for _, v in corners}) > 1:
                out.append(self.polygon(piece, corners, baseline(y + h)))
        return out

    def captain(self, x, y, facing):
        self.layer("actors", [self.point("captain", x, y, [text("costume", "captain"), text("facing", facing),
                                                            prop("speed", "int", 210), prop("player", "bool", True)])])

    def lamp(self, name, x, y, colour, reach, strength=100, flicker=0):
        """A point of lamps: the light of `colour` that falls on the people within `reach` of it."""
        props = [prop("colour", "color", "#ff%02x%02x%02x" % colour), prop("reach", "int", reach)]
        if strength != 100:
            props.append(prop("strength", "int", strength))
        if flicker:
            props.append(prop("flicker", "int", flicker))
        return self.point(name, x, y, props)

    def json(self, seed):
        return {"compressionlevel": -1, "height": H, "infinite": False, "layers": self.layers,
                "nextlayerid": len(self.layers) + 1, "nextobjectid": self.next_object, "orientation": "orthogonal",
                "properties": [prop("seed", "int", seed)],
                "renderorder": "right-down", "tiledversion": "1.12.2", "tileheight": TH, "tilesets": self.tilesets,
                "tilewidth": TW, "type": "map", "version": "1.10", "width": W}


def along(name, *columns, top=0):
    return [(name, c, top) for c in columns]


def chandlery():
    m = Map(["chandlery"])
    rows = max(1, round(3.7 * DEEP / TH))              # the counter: its rows of floor, the depth of its front and back
    front = rows * TH / DEEP - .45
    back = front - 1.2
    edge = WALL + rows
    m.paint("floor", along("floor_by_wall", *range(0, W, 2), top=WALL) + [("floor_pool", 6, WALL)])
    m.paint("walls", [("wall_brace", 0, 0), ("door_quay", 2, 0), ("wall_plain", 4, 0), ("window_harbour", 6, 0),
                      ("lamp_wall", 10, 0), ("door_workshop", 12, 0)] + along("wall_plain", 14, 16, 18))
    m.paint("fittings", [above("paddles", 0, WALL + 1), above("drawers", 7, WALL + 1), above("shelf_jars", 14, WALL + 1),
                         above("shelf_rope", 16, WALL + 1), above("shelf_ship", 18, WALL + 1),
                         above("rug", 7, edge + 1)] +
            [s for s in (("loft_stores", 2, 0), ("ship_hung", 7, 0), ("loft_goods", 14, 0)) if s[0] in PIECES])
    m.paint("furniture", [above("barrels", 0, 15), above("crates", 17, 15), above("table", 8, MIDDLE),
                          above("chair", 11, MIDDLE), above("counter_left", 14, edge),
                          above("counter_middle", 16, edge), above("counter_right", 18, edge)])
    m.paint("goods", [above("rope_coil", 5, 14), above("bucket", 4, 15), above("stool", 13, edge + 1),
                      above("bell", 14, edge), above("books", 15, edge), above("lantern", 19, edge)])
    before = at(front + .8)                            # where one stands before the counter
    counter = (896, at(back) - 111, 384, at(front) - at(back) + 115)
    m.layer("objects", [
        m.rect("front_door", (138, FOOT - 262, 108, 262),
               [text("name", "The door to the quay"), text("exit", "quay:shop")] + m.stand("front_door", 192, at(STAND))),
        m.rect("window", (392, FOOT - 248, 240, 138),
               [text("name", "The window on the harbour")] + m.stand("window", 440, at(1.5))),
        m.point("clock", 320, at(.5),
                [text("name", "The tide clock"), text("sprite", "tide_clock")] + m.stand("clock", 408, at(STAND), "w")),
        m.rect("curtain", (778, FOOT - 262, 108, 262),
               [text("name", "The way to the workshop"), text("exit", "workshop:shop")] +
               m.stand("curtain", 832, at(STAND))),
        m.rect("barrels", m.box("barrels"), [text("name", "Barrels of pine tar")] + m.stand("barrels", 250, 690, "w")),
        m.rect("bell", m.box("bell"), [text("name", "The counter bell")] + m.stand("bell", 960, before)),
        m.rect("bottle", (1172, at(.5) - 204, 92, 56),
               [text("name", "A ship in a bottle")] + m.stand("bottle", 1190, before)),
        m.point("maren", 1088, at((.85 + back) / 2 + .1),
                [text("name", "Maren, the chandler"), text("sprite", "maren"), prop("light", "int", 100)] + m.stand("maren", 1010, before)),
    ])
    m.layer("marks", m.marks)
    m.layer("entries", [m.point("street", 192, at(1.7), [text("facing", "s")]),
                        m.point("workshop", 832, at(1.7), [text("facing", "s")])])
    y = at(front) + 8
    m.layer("walkable", [m.polygon("floor", [(30, at(1.1)), (884, at(1.1)), (884, y), (1250, y), (1250, 708), (30, 708)]),
                         m.hole("table", 1.5), m.hole("chair", .8), m.hole("barrels", 1.4), m.hole("crates", 1.3),
                         m.hole("stool", .5), m.hole("rope_coil", .6), m.hole("bucket", .5)])
    m.layer("walk_behinds", [m.rect("counter", counter, baseline(at(front) + 4))] +
            [b for p in ("table", "chair", "barrels", "crates", "stool", "rope_coil", "bucket") for b in m.behind(p)])
    m.captain(192, at(1.7), "s")
    # (The lamp on the wall reaches Maren behind her counter. The lantern on the counter is out, and what is left of the day in the window lights nobody.)
    m.layer("lamps", [m.lamp("wall_lamp", 704, 300, OIL, 520), m.lamp("door_pane", 832, 308, PANE, 270, 70),
                      m.lamp("table_lamp", 662, 606, OIL, 250, 90)])
    return m.json(5)


def workshop():
    m = Map(["chandlery", "workshop"])
    m.paint("floor", along("sfloor", *range(0, W, 2), top=WALL) + [("sfloor_fire", 14, WALL)])
    m.paint("walls", [("swall_door", 0, 0), ("swall_lamp", 2, 0), ("swall_window", 8, 0)] +
            along("swall_plain", 4, 6, *range(10, 20, 2)))
    m.paint("fittings", [above("pegboard", 4, WALL), above("wall_shelf", 10, WALL), above("drawers", 10, WALL + 1),
                         above("shavings", 7, MIDDLE), above("logs", 18, WALL + math.ceil(2 * DEEP / TH))])
    m.paint("furniture", [above("stove", 15, WALL + 3), above("barrel", 0, 15), above("anvil", 2, 15),
                          above("grindstone", 13, 15), above("crates", 17, 15), above("bench", 7, MIDDLE)])
    m.paint("goods", [above("bucket", 14, WALL + math.ceil(DEEP / TH)), above("stool", 5, 15)] +
            [s for s in (("loft_stores", 4, 0), ("loft_goods", 10, 0)) if s[0] in PIECES])
    m.layer("objects", [
        m.rect("doorway", (10, FOOT - 262, 108, 262),
               [text("name", "The way back to the shop"), text("exit", "chandlery:workshop")] +
               m.stand("doorway", 64, at(STAND))),
        m.rect("pegboard", (258, FOOT - 254, 252, 146),
               [text("name", "The pegboard of tools")] + m.stand("pegboard", 384, at(STAND))),
        m.point("key", 440, round(FOOT - 223 + .4 * DEEP),
                [text("name", "A brass key"), text("sprite", "key")] + m.stand("key", 440, at(STAND))),
        m.point("lantern", 704, at(.5) - 80,
                [text("name", "The signal lantern"), text("sprite", "lantern")] + m.stand("lantern", 796, at(1.5), "w")),
        m.rect("stove", (984, at(.3) - 134, 150, at(1.7) - at(.3) + 134),
               [text("name", "The stove")] + m.stand("stove", 1056, at(3))),
        m.point("fire", 1056, at(1.65) - 47, [text("sprite", "fire")]),
        m.rect("bench", m.box("bench"), [text("name", "The workbench")] + m.stand("bench", 608, at(2) + 30, "s")),
        m.rect("high_window", (530, FOOT - 248, 92, 96), [text("name", "The high window")]),
    ])
    m.layer("marks", m.marks)
    m.layer("entries", [m.point("shop", 64, at(1.7), [text("facing", "e")])])
    y = at(1.9) + 6
    m.layer("walkable", [m.polygon("floor", [(30, at(1.1)), (820, at(1.1)), (820, y), (1250, y), (1250, 708), (30, 708)]),
                         m.hole("bench", 1.5), m.hole("anvil", 1.3), m.hole("grindstone", 1.3), m.hole("stool", .5),
                         m.hole("barrel", 1.3), m.hole("crates", 1.3)])
    m.layer("walk_behinds", [b for p in ("bench", "anvil", "grindstone", "barrel", "crates", "stool") for b in m.behind(p)])
    m.captain(64, at(1.7), "e")
    # (One lamp of each colour stands in the signal lantern: the script lights the one whose shutter is chosen.)
    signal = (704, at(.5) - 118)
    m.layer("lamps", [m.lamp("door_pane", 64, 308, PANE, 250, 70), m.lamp("wall_lamp", 192, 298, OIL, 300),
                      m.lamp("stove", 1056, at(1.65) - 47, (255, 154, 72), 380, 100, 35),
                      m.lamp("signal_red", *signal, (255, 72, 56), 340), m.lamp("signal_green", *signal, (56, 235, 110), 340),
                      m.lamp("signal_white", *signal, (236, 240, 255), 340)])
    return m.json(9)


def quay():
    """The way in: the chandlery's front, and the harbour beside it. Its view is one piece, as large as the room."""
    m = Map(["quay"])
    m.paint("view", [("quay", 0, 0)])
    m.paint("goods", [above("cart", 1, 15), above("landing", 14, 15)])
    near = at(STAND)
    m.layer("objects", [
        m.rect("shop_door", (522, FOOT - 262, 108, 262),
               [text("name", "The door of the chandlery"), text("exit", "chandlery:street")] + m.stand("shop_door", 576, near)),
        m.rect("window", (264, FOOT - 246, 236, 134),
               [text("name", "The lit window")] + m.stand("window", 384, near)),
        m.rect("sign", (640, 256, 78, 64), [text("name", "The sign")] + m.stand("sign", 680, near)),
        m.rect("tower", (784, 108, 64, 150), [text("name", "The harbour tower")] + m.stand("tower", 816, near)),
        m.rect("boat", (922, 380, 180, 80), [text("name", "The boat that brought you")] + m.stand("boat", 960, near)),
        m.rect("ship", (1034, 40, 246, 338), [text("name", "A merchantman at her mooring")] + m.stand("ship", 1130, near)),
        m.rect("cart", m.box("cart"), [text("name", "A cart of stores")] + m.stand("cart", 340, 660, "w")),
        m.rect("landing", m.box("landing"), [text("name", "Goods just landed")] + m.stand("landing", 870, 660, "e")),
    ])
    m.layer("marks", m.marks)
    m.layer("entries", [m.point("boat", 960, at(1.8), [text("facing", "s")]),
                        m.point("shop", 576, at(1.8), [text("facing", "s")])])
    m.layer("walkable", [m.polygon("floor", [(30, at(2.4)), (200, at(2.4)), (200, at(1.1)), (1250, at(1.1)), (1250, 708), (30, 708)]),
                         m.hole("cart", 2.2), m.hole("landing", 2.0)])
    m.layer("walk_behinds", [b for p in ("cart", "landing") for b in m.behind(p)])
    m.captain(960, at(1.8), "s")
    m.layer("lamps", [m.lamp("window_left", 320, 300, PANE, 280, 70), m.lamp("window_right", 448, 300, PANE, 280, 70),
                      m.lamp("door_lamp", 510, 297, OIL, 290, 80), m.lamp("door_pane", 577, 308, PANE, 230, 50),
                      m.lamp("street_lamp", 1018, 283, (255, 214, 150), 330)])
    return m.json(3)


MAPS = {"quay": quay, "chandlery": chandlery, "workshop": workshop}


def written(made):
    """The map's text, a tile layer's cells a row of the room to a line, as Tiled writes them."""
    layers = [json.dumps(one, sort_keys=True, ensure_ascii=False) for one in made["layers"]]
    for i, one in enumerate(made["layers"]):
        if "data" in one:
            rows = ",\n   ".join(", ".join(map(str, one["data"][r * W:(r + 1) * W])) for r in range(H))
            layers[i] = layers[i].replace(json.dumps(one["data"]), "[\n   " + rows + "]")
        else:
            layers[i] = layers[i].replace('"objects": [{', '"objects": [\n   {').replace('}, {"height"', '},\n   {"height"')
    rest = json.dumps(dict(made, layers="LAYERS"), indent=1, sort_keys=True, ensure_ascii=False)
    out = rest.replace('"LAYERS"', "[\n  " + ",\n  ".join(layers) + "]") + "\n"
    assert json.loads(out) == made
    return out


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    out = args[0] if args else ROOT
    stale = False
    for name, made in MAPS.items():
        path = os.path.join(out, "rooms", name + ".tmj")
        want = written(made())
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
