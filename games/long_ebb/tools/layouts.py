"""Writes layouts/cockpit.json (and the same record as tools/cockpit_next.json), layouts/trade.json, layouts/engine_room.json, layouts/system_view.json, layouts/talk.json and layouts/chart.json from the places the
pictures were made for (places.py) and the cuts of the sheets (pictures/sheets.cuts.json). The trade page, the engine room
and the conversation are laid out in 1920 x 1080 units, one pixel to a unit, so every place of places.py (units of
960 x 540) is doubled and every cut is already in pixels; the system page is laid out in 1920 x 1080 units too, and
drawn by the program's toolkit with no picture, in the body font's second size.

    python3 tools/layouts.py            # writes the layouts
    python3 tools/layouts.py --check    # exits 1 if the files differ from what this would write

The items and bays come from rules/items.json and rules/ship.json, so a change to either is followed
here by running the script again. An item added without a picture of its own on the trade page's sheet has that of
another item, which tools/trade_pictures.json names by the item's id ({"deep_eye": "range_eye"}), or, where that names
none, the plain one of the outline its rules/items.json entry says, and its line of words
is in words/screens.json (trade.about) as every item's is. starspeed-studio writes both when it adds a part, and the
entries of layouts/trade.json as this script writes them, so running it keeps them. The engine room shows such a part,
and an item in the hold added since (HELD does not have it), with the plain picture: the part has a column with its name
and words and no picture, and the item an entry without one, as the studio writes them too.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import chart_dial  # noqa: E402
import ending_places as E  # noqa: E402
import places  # noqa: E402

PALETTE = json.load(open(os.path.join(HERE, "palette.json"))) if os.path.exists(
    os.path.join(HERE, "palette.json")) else None
CUTS = json.load(open(os.path.join(ROOT, "pictures", "sheets.cuts.json")))
ITEMS = json.load(open(os.path.join(ROOT, "rules", "items.json"), encoding="utf-8"))["items"]
SHIP = json.load(open(os.path.join(ROOT, "rules", "ship.json")))
# The items that have another item's picture on the trade page, by their ids.
TRADE_PICTURES = json.load(open(os.path.join(HERE, "trade_pictures.json"), encoding="utf-8"))
NUMBERS = json.load(open(os.path.join(ROOT, "rules", "numbers.json")))

# Colours: entries of the shared palette (see palette.json's ramps).
TEXT, DIM, MARK, MARK_ALT, BLACK = 14, 9, 224, 171, 1
STEEL = 24
SIGNAL = 168
TILE = 86  # (the size the pictures of items are drawn at on the table)
HEADING = 168  # (teal, not the blinking mark's cyan: the family headings of the trade page's lists)
GO, STOP = 212, 220
WHITE = 16
FLIGHT_PATH = 239  # (free: 225 to 238 are the blinking lights', the glow's and the sky's)


def d(n):
    """A place of the 960 x 540 sheet of places, in the 1920 x 1080 units of these screens."""
    return 2 * n


def rect(r):
    return [d(v) for v in r]


def corners(r):
    x, y, w, h = r
    return [d(x), d(y), d(x + w) - 1, d(y + h) - 1]


def trade():
    t = places.TRADE
    sheet = CUTS["sheets"]["trade_sheet"]
    cut = sheet["cuts"]
    ids = [i["id"] for i in ITEMS]
    drawn = sheet["items"]
    for item, picture in TRADE_PICTURES.items():
        assert picture in drawn, ("the trade page's sheet has no picture of %s, so tools/trade_pictures.json cannot lend it "
                                  "to %s: name an item that has one, as {\"%s\": \"%s\"}" % (picture, item, item, drawn[0]))
    # (An item with neither a picture nor another's has a plain one, which come after the items': the game takes
    # that of the item's own outline, where rules/items.json says one.)
    pictured = [TRADE_PICTURES.get(i, i) for i in ids]
    plain = len(drawn) + places.PLAIN_OUTLINES.index(places.PLAIN_USUAL)
    # (The page is one table: its places are the page's, whatever kind of item is on it, so a side has
    # the places of both of the rules' tables together: six parts and eight goods. The pane is 286 wide
    # and 544 high on the backdrop: the pictures of the items are drawn on it at TILE, three across
    # and five down.)
    allowed = NUMBERS["component_places"] + NUMBERS["resource_places"]
    table_places = 3 * 5
    assert allowed <= table_places, "the table's pane holds three icons across and five down"
    rows, step = 6, 102
    left_x, left_y, left_w, left_h = rect(t["left_list"])
    right_x, right_y, right_w, right_h = rect(t["right_list"])
    mid = d(t["table_line_x"])

    def row_corners(x, w):
        return [[x, left_y + step * i, x + w - 1, left_y + step * i + step - 2] for i in range(rows)]

    def table(x0, y0, count):
        # three tiles across (TILE wide, a gap of 8), then a row of 104 for each three
        return [[x0 + 4 + (TILE + 8) * (i % 3), y0 + 10 + 104 * (i // 3)] for i in range(count)]

    offer_x, offer_y = d(t["offer"][0]), d(t["offer"][1])
    request_x, request_y = d(t["request"][0]), d(t["request"][1])
    # (The page is one page: the deal, the clear, the engine room and the way out. The backdrop paints
    # five sockets for buttons and the third, where the other table's button was, is left bare.)
    buttons = []
    for i, b in enumerate(b for k, b in enumerate(t["buttons"]) if k != 2):
        x0, y0, x1, y1 = corners(b)
        buttons.append({"area": [x0, y0, x1, y1], "number": i})
    for i, a in enumerate(t["arrows"]):
        buttons.append({"area": corners(a), "number": 4 + i})
    # (where the arrow keys move the mark between 2 to 6 buttons)
    moves = []
    for shown in range(2, 7):
        for frm in range(6):
            for way in range(4):
                moves.append(0 if frm >= shown else
                             ((frm + 1) % shown if way in (1, 2) else (frm + shown - 1) % shown) + 1)
    vb = rect(t["value_bar"])
    frame = [vb[0], vb[1], vb[0] + vb[2] - 1, vb[1] + vb[3] - 1]
    title = t["title"]
    caption = t["caption"]
    with open(os.path.join(ROOT, "words", "screens.json"), encoding="utf-8") as f:
        trade_about = json.load(f)["trade"]["about"]
    record = {
        "space": [1920, 1080],
        "shape": "square",
        # (One page: every family of rules/items.json in each list under a heading, one table, no
        # other table's page and no button for it.)
        "one_page": True,
        # (The items' pictures are drawn on the table smaller than they are, to hold the places.)
        "table_tile": TILE,
        # (Everything aboard that is loose is listed; what these people do not buy is greyed: its
        # picture in the dark half of the grey ramp, its words dim.)
        "unwanted": {"ramp": [3, 4, 5, 6, 7, 8, 9], "text": DIM},
        # (A click on an entry of the table, or the keys walked onto it, takes it back off.)
        "take_back": True,
        # (A list that holds more than its six rows shows an arrow over and under it, as the engine room's
        # column does, and scrolls by a click on one or by the wheel.)
        # (drawn straight over the picture, each head with a dark outline to keep it readable on the frame)
        "scroll_arrows": {"arrow": MARK, "dim": DIM, "outline": BLACK},
        "pictures": {"sheet": "trade_sheet", "backdrop": "trade_back"},
        "fonts": {"labels": {"name": "body", "index": 1}, "buttons": {"name": "body", "index": 1}},
        "colours": {"background": BLACK, "text": TEXT, "scroll_bar": SIGNAL, "shadow": BLACK,
                    "button_text": TEXT, "mark": MARK, "mark_alternate": MARK_ALT, "panel": STEEL,
                    "value_even": GO, "value_short": STOP, "value_over": SIGNAL, "heading": HEADING},
        "pieces": {"button": cut["button"], "marked_button": cut["marked_button"],
                   "blinked_button": cut["blinked_button"], "blink_area": sheet["blink_area"],
                   "marker": cut["marker"], "bar": cut["bar"]},
        "items": {"cuts": [cut[i] for i in drawn] + [cut["unpictured." + o] for o in places.PLAIN_OUTLINES],
                  "pictures": [drawn.index(p) if p in drawn else plain for p in pictured], "unpictured": plain,
                  "outlines": {o: len(drawn) + k for k, o in enumerate(places.PLAIN_OUTLINES)}},
        "page": {
            "backdrop": [0, 0],
            "title": [d(title[0]) + 40, d(title[1]) + 38],
            "species": [d(title[0]) + 340, d(title[1]) + 38],
            "heading_lines": [],
            "rows": rows,
            "left_list": {"clear": [left_x, left_y, left_w, left_h],
                          "bar": [left_x + left_w + 12, left_y],
                          "scroll": [left_x + left_w + 12 + sheet["bar_inside"][0], left_y + sheet["bar_inside"][1],
                                     sheet["bar_inside"][2], sheet["bar_inside"][3]]},
            "right_list": {"clear": [right_x, right_y, right_w, right_h],
                           "bar": [right_x - 12 - 16, right_y],
                           "scroll": [right_x - 12 - 16 + sheet["bar_inside"][0], right_y + sheet["bar_inside"][1],
                                      sheet["bar_inside"][2], sheet["bar_inside"][3]]},
            "left_rows": row_corners(left_x, left_w),
            "right_rows": row_corners(right_x, right_w),
            "list_text": [108, 32],
            "offer": table(offer_x, offer_y, table_places),
            "request": table(request_x, request_y, table_places),
            "table_line": [mid, d(t["offer"][1]), mid, d(t["offer"][1] + t["offer"][3]) - 1],
            "buttons": buttons,
            "button_moves": moves,
            "button_face": {"picture": [0, 0], "words": [40, 18], "shadow": [2, 2], "centre": True},
            "mark": [-4, -4, left_w + 3, step + 1],
            "caption": {"x": d(caption[0]), "y": d(caption[1]) + 2, "width": d(caption[2])},
        },
        "value_bar": {"clear": [vb[0] + 2, vb[1] + 2, vb[2] - 4, vb[3] - 4], "frame": frame,
                      "marker_y": d(t["marker_y"]),
                      "marker_places": [d(t["marker_first_x"]) + d(t["marker_step"]) * i
                                        for i in range(t["marker_places"])],
                      "light": [6, d(t["marker_y"]) + 12, 12, 20]},
        "words": {
            "title": "Trade with",
            "buttons": ["Deal", "Clear", "Engine", "Leave"],
            "count": "%2d held  %2d",
            "price": "asks %2d",
            "unwanted_count": "%2d held  --",
            "not_bought": "They do not buy that.",
            "items": [i["name"] for i in ITEMS],
            # A line about the item marked, in the place of its name (words/screens.json, trade.about,
            # keyed by the item's id).
            "about": [trade_about[i["id"]] for i in ITEMS],
            # What the page says when a deal is refused, in the place of the item's name.
            "refusals": {
                "nothing": "The table is bare.",
                "nothing_asked": "Name what you want.",
                "nothing_offered": "Put something on the table.",
                "not_enough": "That is not enough.",
                "too_much": "Nobody gives that much away. Ask for more.",
                "no_use": "They have no use for what you hold.",
            },
        },
    }
    return record


def takes_words(item):
    """What the tip says of an empty socket for this part. (starspeed-studio puts a part's new name here in the
    same way: the article fits it, and its first letter is as small or large as the old one's was.)"""
    name = {i["id"]: i["name"] for i in ITEMS}[item]
    article = "an " if name[0] in "AEIOUaeiou" else "a "
    if item in ("gun_mind", "wing_mind"):  # (the minds' names are names: the others are things)
        name = "the " + name[0].upper() + name[1:]
    elif item == "star_compass":  # (named after the Ebb)
        name = article + name[0].upper() + name[1:]
    else:
        name = article + name[0].lower() + name[1:]
    return "This socket takes %s. Click to fit a spare." % name


def socket_kind(bay, slot, takes):
    """The one kind of part a socket of the engine room is for, which its outline's colour tells: the part
    rules/ship.json gives the socket where it gives it one only, and until it does the kind the room is laid out
    for (places.ROOM_KINDS). The two must agree: the room's picture, its outlines and the rules are one fit."""
    planned = places.ROOM_KINDS[bay][slot]
    if len(takes) == 1:  # (`takes`: those that have pictures; one added since changes no outline)
        assert takes[0] == planned, "socket %d of bay %d takes %s in rules/ship.json, and the room is laid out for %s there" % (
            slot, bay, takes[0], planned)
    return planned


# The bays by the shape of their sockets (tools/sheets.py seat): the outline a new part for one of them is given first.
SOCKET_SHAPES = {"round": ("drive", "eyes"), "square": ("lance", "power"), "hexagon": ("screens",)}


def unpictured(index_a, bays):
    """The pictures of a part that has none of its own: the usual ones, and those of each outline an item can have."""
    def of(outline):
        name = "unpictured." + outline
        return {"fitted": index_a[name], "spare": index_a["spare." + name], "broken": index_a["broken." + name]}

    assert sorted(b for shape in SOCKET_SHAPES.values() for b in shape) == sorted(bays), "every bay has a shape"
    outlines = {}
    for outline in places.PLAIN_OUTLINES:
        outlines[outline] = of(outline)
        if outline in SOCKET_SHAPES:
            outlines[outline]["bays"] = [i for i, bay in enumerate(bays) if bay in SOCKET_SHAPES[outline]]
    return dict(of(places.PLAIN_USUAL), outlines=outlines)


def engine_room():
    r = places.ROOM
    sa, sb = CUTS["sheets"]["room_parts"], CUTS["sheets"]["room_marks"]
    order_a, order_b = sa["order"], sb["order"]
    index_a = {name: i for i, name in enumerate(order_a)}
    index_b = {name: i for i, name in enumerate(order_b)}
    cuts_a = [sa["cuts"][n] for n in order_a]
    cuts_b = [sb["cuts"][n] for n in order_b]
    # the lists of frames: one for each part of a bay's sockets (a part with no frames stands still)
    lists, list_of = [], {}
    for part, spec in sa["lists"].items():
        list_of[part] = len(lists)
        lists.append({"still": index_a[spec["still"]], "frames": [index_a[f] for f in spec["frames"]]})
    for part, pic in sa["fixed"].items():
        list_of[part] = len(lists)
        lists.append({"still": index_a[pic], "frames": [index_a[pic]]})
    bays = SHIP["bays"]
    board, picks, zones = [], [], []
    columns_of = [i["id"] for i in ITEMS if i["kind"] == "fitted"]
    for b, bay in enumerate(bays):
        sockets = []
        for s in bay["sockets"]:
            sockets += [s["takes"]] * s.get("repeat", 1)
        assert len(sockets) == r["bay_sockets"][b]
        bay_picks = []
        for k, takes in enumerate(sockets):
            # (the place names the parts its pictures are of, so the order rules/ship.json has them in, and any
            # part without a picture there, change nothing here: the room draws such a part with the plain one)
            seen = [p for p in takes if p in list_of]
            first = places.ROOM_KINDS[b][k]
            pictured = ([first] + [p for p in seen if p != first])[:3]  # (a place has pictures for three)
            # (a part's picture, 80 x 80, is set in the middle of its well, and the well is what is picked)
            wx, wy = r["sockets"][b][k]
            x, y = places.room_centre(wx, wy, 40, 40, 80)
            px, py = places.room_px(wx, wy)
            well = places.room_len(40)
            # (its outline, in the colour of the one kind of part it is for: outline_art.py, 104 x 104 about the well)
            outline = "outline." + socket_kind(b, k, seen)
            side = sb["cuts"][outline][2]
            board.append({"group": b, "slot": k, "at": [x, y], "style": "kinds", "checked": True,
                          "outline": {"picture": index_b[outline], "at": list(places.room_centre(wx, wy, 40, 40, side))},
                          "parts": pictured, "lists": [list_of[p] for p in pictured],
                          "ghost": index_b["ghost." + first],
                          # (a socket takes one kind of part, whose faint shape it shows while it is empty)
                          "empty": index_b["ghost." + first], "empty_about": takes_words(first),
                          # (a socket whose part was knocked out shows that part wrecked: broken_art.py)
                          "broken": [index_a[sa["broken"][p]] if p in sa["broken"] else -1 for p in pictured]})
            bay_picks.append({"area": [px, py, px + well - 1, py + well - 1], "slot": k, "column": -1})
        picks.append(bay_picks)
        zx, zy, zw, zh = r["zones"][b]
        (z0x, z0y), (z1x, z1y) = places.room_px(zx, zy), places.room_px(zx + zw, zy + zh)
        zones.append({"area": [z0x, z0y, z1x - 1, z1y - 1], "name": r["zone_names"][b]})
    singular = {}
    for item in ITEMS:
        if item["kind"] == "fitted":
            singular[item["id"]] = item["name"]
    screen_words = json.load(open(os.path.join(ROOT, "words", "screens.json"), encoding="utf-8"))["names"]
    plural, about = screen_words["items"], screen_words["about"]
    columns, rack_cells = [], []
    spare_names = [n for n in order_a if n.startswith("spare.")]
    for item in columns_of:
        cell = "spare." + item
        if cell in index_a:
            one, many = plural[item]
            # (the cells of the rack are the ones its first drawings were made for; the rack says what stands
            # in them, and scrolls when more is held than it has cells)
            if spare_names.index(cell) < len(r["spare_cells"]):
                wx, wy = r["spare_cells"][spare_names.index(cell)]
                at = list(places.room_px(wx, wy))
                at = [at[0] + (places.room_len(40) - 80) // 2, at[1] + (places.room_len(32) - 64) // 2]
                rack_cells.append([at[0] - 2, at[1] - 1, at[0] + 81, at[1] + 65])
            columns.append({"cells": [{"picture": index_a[cell]}],
                            "tiers": [{"one": one, "many": many}], "about": about[item]})
        elif item in {held for held, _ in HELD}:
            columns.append({})  # (it stands in the rack among what is held)
        else:
            # (a part added since, with no picture: the room shows the plain one of `unpictured`)
            one = next(i for i in ITEMS if i["id"] == item)
            columns.append({"tiers": [{"one": one["name"], "many": several(one["name"])}],
                            "about": about.get(item) or held_words(one)})
    # (The last parts need no column when they have nothing in it.)
    while not columns[-1]:
        columns.pop()
    lights = [list(places.room_centre(x, y, 16, 16, 32)) for x, y in r["lights"]]
    # the fans turn: each one's pictures (pictures/room_fans.png) over its disc of the backdrop
    fans = []
    for k, frames in enumerate(places.room_fan_cuts()[0]):
        _, hold, start, _ = places.ROOM_FAN_TURNS[k]
        fans.append({"at": list(places.room_fan_box(k)[:2]), "frames": frames, "hold": hold, "start": start})
    tip = r["tip"]
    # the gauge of the hull, in its bed under the cell bank (places.room_hull)
    gauge = places.room_hull()
    hull = {"area": list(gauge["area"]), "bar": list(gauge["bar"]), "segments": places.ROOM_HULL_LAMPS, "gap": gauge["gap"],
            "low": places.ROOM_HULL_LOW,
            "number": {"x": gauge["number"][0], "width": gauge["number"][1], "y": gauge["number"][2]},
            "label": "Hull", "about": "Pick plating in the rack, then click here to mend 10 percent.",
            "fill": GO + 1, "warn": STOP, "dim": STEEL - 4, "frame": STEEL, "point": MARK, "armed": GO, "text": TEXT}
    return {
        "space": [1920, 1080],
        "shape": "square",
        "pictures": {"backdrop": "room_back", "sheet_a": "room_parts", "sheet_b": "room_marks", "fans": "room_fans"},
        "font": {"name": "body", "index": 1},
        "rows": 1,
        "cuts_a": cuts_a,
        "cuts_b": cuts_b,
        "lists": lists,
        "board": board,
        "flash_pictures": {"lit": index_b["lit"], "hit": index_b["hit"]},
        "lights": {"places": lights, "lit": lights, "off": index_a["light_off"], "on": index_a["light_on"],
                   "cycle": 16},
        "columns": columns,
        "picks": picks,
        "zones": zones,
        "zone_name": {"x": tip["x"], "width": tip["width"], "y": tip["y"], "colour": TEXT},
        "listing": {"at": [tip["x"], tip["y"]], "step": tip["step"], "colour": MARK, "shown_colour": MARK,
                    "separator": "  "},
        "tip": {"x": tip["x"], "y": tip["y"], "width": tip["width"], "step": tip["step"], "lines": tip["lines"],
                "name_colour": MARK, "colour": TEXT, "joiner": " - ", "empty": "Empty socket",
                "empty_about": "Nothing is fitted here. Click to fit a spare.",
                "also_takes": "It also takes: {}. Pick a part in the rack to fit that one.",
                "takes": "This socket takes: {}. Click to fit a spare."},
        # (what stands for a part without a picture of its own: tools/unpictured_art.py)
        "unpictured": unpictured(index_a, [bay["name"] for bay in bays]),
        "keepsakes": keepsakes(index_a, about),
        "spare_count": {"colour": MARK, "fill": BLACK},
        "rack": rack(rack_cells),
        "refit": REFIT,
        "fans": fans,
        "hull": hull,
        # (Tab opens the room from the cockpit, and leaves it again.)
        "leave_actions": ["flight.engine_room"],
        "key_step": 32,
        "pointer_start": [960, 540],
    }


# The rack: the one column of cells down the right of the room's picture, in which everything loose stands, the
# spare parts first. An arrow goes in the rail over the first cell and one in the rail under the last; they are
# shown when more is held than there are cells.
ARROW_HEIGHT = 26

# The button of a practice fight's room (the program shows it in no other), over the grille at the room's top left.
REFIT = {"area": [152, 44, 452, 104], "label": "Refit as a new tug",
         "about": "Fits every socket as a new tug's from the stock. Plating, craft and the fight's other harm stay as "
                  "they are.",
         "colour": MARK, "fill": BLACK, "frame": STEEL}


def rack(cells):
    cells = sorted(cells, key=lambda c: c[1])
    left, right = cells[0][0] - 13, cells[0][2] + 14
    top, bottom = cells[0][1] - 1, cells[-1][3] + 1
    return {"cells": cells, "up": [left, top - ARROW_HEIGHT + 1, right, top],
            "down": [left, bottom, right, bottom + ARROW_HEIGHT - 1], "arrow": MARK, "dim": DIM,
            # (a part picked here is the one a click on an empty socket that takes it fits)
            "choose": GO}


# What the tug holds that has no socket and no spare part's picture, in the order of rules/items.json, which is
# the order they stand in the rack after the spares: its picture (a cut of the first sheet, made by held_art.py)
# and how many; the tip tells what it is in the words of words/screens.json. The glyph is what the room draws
# for one without a picture.
HELD = (("gnat", "plain"), ("hornet", "plain"), ("maul", "plain"), ("scoop_pod", "plain"), ("hail_buoy", "plain"),
        ("seed_case", "plain"), ("fuel", "plain"), ("tide_chart", "chart"), ("keel_weld", "weld"),
        ("wake_line", "line"), ("ballast_ice", "ice"))


# The most entries the game reads.
MOST_HELD = 16


def held_words(item):
    """The trade page's line about an item without the name before it, as starspeed-studio words the entry."""
    line = json.load(open(os.path.join(ROOT, "words", "screens.json"), encoding="utf-8"))["trade"]["about"][item["id"]]
    if not line.startswith(item["name"] + ": "):
        return line
    line = line[len(item["name"]) + 2:]
    return line[:1].upper() + line[1:]


def several(name):
    """The word for several of a part that words/screens.json has none for, as starspeed-studio makes it."""
    if name.endswith(("s", "x", "z", "ch", "sh")):
        return name + "es"
    if name.endswith("y") and name[-2:-1] not in ("", "a", "e", "i", "o", "u"):
        return name[:-1] + "ies"
    return name + "s"


def keepsakes(index_a, about):
    names = {i["id"]: i["name"] for i in ITEMS}
    slots = []
    for item, glyph in HELD:
        if item in names:
            slots.append({"item": item, "picture": index_a["held." + item], "glyph": glyph, "name": names[item],
                          "about": about[item], "count": True})
    drawn = {item for item, _ in HELD}
    for item in ITEMS:
        if item["kind"] != "fitted" and item["id"] not in drawn and len(slots) < MOST_HELD:
            slots.append({"item": item["id"], "glyph": "plain", "name": item["name"],
                          "about": about.get(item["id"]) or held_words(item), "count": True})
    return {"frame": SIGNAL, "fill": BLACK, "glyph": TEXT, "text": MARK, "slots": slots}


def system_view():
    """The system page, in 1920 x 1080 units (places.py gives them in 960 x 540): the name across the
    top, at the left the frame of what is known of the place (owner, kind, position, the deposits in one
    column, what mining said, the game's description of the system), at the right the system's picture
    and the menu under it. The page is drawn by the program's toolkit in the game's own palette entries
    (the toolkit's last sixteen entries, which the chart's picture leaves black, would hide every word)."""
    s = places.SYSTEM
    x, y, w, h = s["frame"]
    mx, my, mw, mstep = s["menu"]
    dx, dy, dw, dl, dstep = s["description"]
    return {
        "space": [1920, 1080],
        "shape": "square",
        "title": {"x": 0, "width": 1920, "y": d(s["title_y"])},
        "frame": {"x": d(x), "y": d(y), "width": d(w), "height": d(h)},
        "owner": {"x": d(s["words_x"]), "y": d(s["owner_y"])},
        "status": {"x": d(s["words_x"]), "y": d(s["status_y"])},
        "position": {"x": d(s["words_x"]), "y": d(s["position_y"])},
        "deposits_heading": {"x": d(s["words_x"]), "y": d(s["heading_y"])},
        "deposits": {"x": d(s["deposit_x"]), "y": d(s["deposit_y"]), "columns": 1,
                     "across": 0, "down": d(s["deposit_down"])},
        "nothing": {"x": d(s["deposit_x"]), "y": d(s["deposit_y"])},
        "message": {"x": d(s["words_x"]), "y": d(s["message_y"])},
        "menu": {"x": d(mx), "y": d(my), "width": d(mw), "step": d(mstep)},
        "pointer": True,
        "colours": {"background": BLACK, "text": TEXT, "dim": DIM, "highlight": MARK,
                    "highlight_text": BLACK, "frame": SIGNAL},
        # (A place the tug has not been to shows only where it lies; the ship is looked at from the
        # cockpit's own screens, not from a place.)
        "hide_unvisited": True,
        # (The page is brought up by the probe from the cockpit: what is there, and its deposits, are read
        # by one probe, nothing is traded from it, and leaving it, or a talk begun from it, goes back to the cockpit.)
        "hide_unscanned": True,
        "scan_probes": 1,
        "leave_by_flow": True,
        "menu_without": ["trade", "fly", "ship"],
        "picture": {"x": s["picture"][0], "y": s["picture"][1], "width": s["picture"][2],
                    "height": s["picture"][3], "folder": s["picture_folder"]},
        "description": {"x": d(dx), "y": d(dy), "width": d(dw), "lines": dl, "step": d(dstep)},
    }




def chart():
    """The star chart, in 1920 x 1080 units: the map's picture (pictures/chart_table.png, made by
    tools/chart_table.py for the places of places.py) under the view, which is seen from straight above
    and does not turn, so each system's marks and name lie on its painted star; the chosen system's name
    in the bar, the two fuel lines at the right, a heading and a line of help."""
    c = places.CHART
    vx, vy, vw, vh = c["view"]
    tx, ty, _, th = c["title"]
    bx, by, bw, bh = c["bar"]
    hx, hy, _, hh = c["help"]
    line = 35  # (the body font's line)
    eye = c["eye"]
    name, chosen = 205, MARK
    fuel = []
    for x, y, _, h in c["fuel"]:
        fuel.append({"x": x + 16, "y": y + (h - line) // 2, "colour": 171})
    return {
        "space": [1920, 1080],
        "shape": "square",
        "view": {"x": vx, "y": vy, "width": vw, "height": vh},
        "centre": {"x": c["centre"][0], "y": c["centre"][1]},
        "bar": {"x": bx, "y": by + (bh - line) // 2, "width": bw, "colour": 91},
        "fuel_required": fuel[0],
        "fuel_onboard": fuel[1],
        "clear_colour": BLACK,
        "marks": {"course": MARK, "track": 200, "ship": 171, "start": 203, "chosen": MARK,
                  "adrift": 224, "box_half": c["box_half"]},
        "plain": {
            "title": {"x": tx + 20, "y": ty + (th - line) // 2, "words": "THE SHOAL"},
            "help": {"x": hx + 20, "y": hy + (hh - line) // 2, "words": "ARROWS CHOOSE  ENTER GO  ESC BACK"},
        },
        "steps": {"key_turn": 0, "key_zoom": 0, "pointer_turn": 0, "spin": 0},
        "eye": {"yaw": eye["yaw"], "pitch": eye["pitch"], "zoom": eye["zoom"], "lens": eye["lens"],
                "at": list(eye["at"])},
        "map": {"picture": "chart_table",
                "names": {"dx": 0, "dy": -c["name_rise"], "colour": name, "chosen_colour": chosen},
                "title_colour": 89, "help_colour": 28,
                "pointer": {"colour": MARK, "reach": 80, "size": 14},
                "tide": {"colour": 200, "spacing": 8, "picture": "chart_tide"},
                "dim": {"picture": "chart_table_dim", "reach": 96},
                # the navigator's dial under the fuel reads the day of the run (tools/chart_dial.py)
                "dial": {"x": chart_dial.ORIGIN[0], "y": chart_dial.ORIGIN[1], "sheet": "chart_dial",
                         "frame": [chart_dial.FRAME, chart_dial.FRAME], "frames": chart_dial.DAYS + 1,
                         "columns": chart_dial.COLUMNS, "source": "ebb_days", "full": chart_dial.DAYS}},
    }


# The conversations' terrains, in the order of the numbers the layout gives them (scenes/2d/<name>.json).
TERRAINS = ["lectern", "anvil", "shepherd", "bridge"]


def talk():
    """The translator display: the scene over the top 680 rows, the window and the panel below it. The
    panel has five choices and two buttons (the design's limit), so nine places: the two scrolls, the
    choices, then the buttons side by side."""
    t = places.TALK
    sheet = CUTS["sheets"]["talk_buttons"]
    cut, colours = sheet["cuts"], sheet["colours"]
    choices, buttons = len(t["choices"]), len(t["buttons"])
    assert (choices, buttons) == (5, 2)

    def place(r):
        x, y, w, h = rect(r)
        return {"left": x, "right": x + w, "top": y, "bottom": y + h, "corner": [x, y]}

    scroll_up, scroll_down = (place(r) for r in t["scroll"])
    scene = places.TALK["scene"]
    panel = [place(r) for r in [t["scroll"][0], t["scroll"][1]] + list(t["choices"]) + list(t["buttons"])]
    first_choice, first_button = 3, 3 + choices

    def moves_of(left, right):
        """Where up, down, right and left lead from each place of a node with `left` choices on the
        left and `right` buttons: down the list, from its last row to the first button, the buttons
        side by side, the scrolls beside the list."""
        out = []
        for p in range(1, len(panel) + 1):
            up = down = to_right = to_left = 0
            if p == 1:
                down = 2
                to_right = first_choice if left else (first_button if right else 0)
            elif p == 2:
                up = 1
                to_right = first_button if right else (first_choice + left - 1 if left else 0)
            elif p < first_button:
                i = p - first_choice
                if i < left:
                    up = p - 1 if i > 0 else 0
                    down = p + 1 if i < left - 1 else (first_button if right else 0)
                    to_left = 1 if i < 2 else 2
            else:
                j = p - first_button
                if j < right:
                    up = first_choice + left - 1 if left else 0
                    to_right = p + 1 if j < right - 1 else 0
                    to_left = p - 1 if j > 0 else 2
            out.append([up, down, to_right, to_left])
        return out

    arrangements = list(range((choices + 1) * (buttons + 1)))
    moves = [moves_of(l, r) for l in range(choices + 1) for r in range(buttons + 1)]
    terrains = []
    for number, name in enumerate(TERRAINS, 1):
        turns = json.load(open(os.path.join(ROOT, "scenes", "2d", name + ".json")))["turns"]
        terrains.append({"terrain": number, "turns": turns})
    x, y, w, h = rect(t["window"])
    ground = 2
    return {
        "space": [1920, 1080],
        "shape": "square",
        "scene": [0, 0],
        "clear_colour": ground,
        "scene_colours": 256,
        "terrains": terrains,
        "choices": choices,
        "buttons": buttons,
        "buttons_picture": "talk_buttons",
        "label_font": 1,
        "places": panel,
        "probe": [6, 4],
        "arrangements": arrangements,
        "moves": moves,
        "sprites": {"scroll_up": cut["scroll_up"], "scroll_down": cut["scroll_down"], "button": cut["button"],
                    "scroll_up_lit": cut["scroll_up_lit"], "scroll_down_lit": cut["scroll_down_lit"],
                    "button_lit": cut["button_lit"],
                    "right_button": cut["small_button"], "right_button_lit": cut["small_button_lit"]},
        "bar": {"area": [0, d(scene[3]), 1920, 1080 - d(scene[3])], "colour": ground},
        "button_area": {"area": [0, d(scene[3]), 1920, 1080 - d(scene[3])], "colour": ground},
        "scroll_up_at": scroll_up["corner"],
        "scroll_down_at": scroll_down["corner"],
        "window": [x, y, w, h],
        "window_colour": BLACK,
        # a line starts 32 in from the window's side; the lines fit 1016 across, and as many are drawn as
        # start within 264 of the window's top (seven in the 42-row faces, six in the Sesh's 45)
        "text_x": x + 32,
        "text_depth": 264,
        "centred_width": w - 64,
        "text_colour": TEXT,
        "left_label": [16, 6],
        "right_label_x": 0,
        "right_label_dx": 16,
        "right_label_dy": 6,
        "shadow": [2, 2],
        "label_colour": 16,
        "label_shadow": BLACK,
        "lit_inset": [4, 4],
        "label_over_lit": True,
        "choice_colour": colours["choice_colour"],
        "choice_flash": colours["choice_flash"],
        "arrow_colour": colours["arrow_colour"],
        "arrow_flash": colours["arrow_flash"],
        "more_above": {"area": [scroll_up["left"], scroll_up["top"], 56, 64],
                       "from": colours["arrow_colour"], "to": colours["arrow_flash"]},
        "more_below": {"area": [scroll_down["left"], scroll_down["top"], 56, 64],
                       "from": colours["arrow_colour"], "to": colours["arrow_flash"]},
        "captions": captions(),
        "live_call": {},
    }


def captions():
    """The talk as a call, which the game shows in place of the panel: the bezel, the scene under its
    top strip, the two lines of the caption over the foot of the scene and the replies under it, four
    to a column (no speech has more than seven). The
    colours are the program's own (240 to 255)."""
    return {
        "bezel_top": 48,
        "bezel_edge": 10,
        "bezel_colour": 241,
        "bezel_line": 243,
        "name_colour": 246,
        "light_colour": 252,
        "scene": [0, 48],
        "width": 1200,
        "bottom": 858,
        "line": 48,
        "colour": 250,
        "marks_colour": 247,
        "shade_top": 718,
        "shade_bottom": 868,
        "shade_alpha": 205,
        "choices_top": 868,
        "choice_step": 46,
        "choice_rows": 4,
        "choice_colour": 248,
        "chosen_colour": 252,
        "review_label": "Review",
        "review_button": [1740, 6, 160, 36],
        "review_keys": ["key:r", "pad:west"],
        "review_area": [310, 80, 1300, 960],
        "review_panel": 241,
        "review_line": 246,
    }


# The colours of a light that holds nothing, one that is fitted but does not work, one that works and one that was
# hit; and the bars' back and frame.
PANEL_LIGHT_COLOURS = (BLACK, 164, 213, STOP)
BAR_BACK, BAR_FRAME = 2, 8
# What the screens past two on a side turn aside is laid over that side's bar from its start (rules/ship.json,
# above_count): the whole bar at the tenth the third screen of a side, its last socket, adds.
SHIELD_OVER = {"over": {"full": 40, "colour": TEXT}}


# The tug's best engines: 36 points of power for each of the four cells of its power bay (rules/ship.json,
# power_per_cell), which fills the power bar; the fastest she goes, that power with what a fourth bell adds
# (above_count: 15 percent), at the top of whose reading the slider stands at the top of its column (the slider
# reads speed in power's units); and the delay of its lance with no emitter working (gun_delay), the wait that
# darkens the whole of its meter.
FULL_POWER = 36 * 4
FULL_SPEED = (FULL_POWER * 115 + 99) // 100
FULL_GUN_WAIT = 60
# The row of the line put up in the view from the blaster turret, under the radar it has there.
TURRET_LINE_Y = 512


def panel_bars(upright_power=None, vent=None, craft=None):
    """The bars of the cockpit's panel: what the tug's power, drive, screens and plating are, and the craft it carries
    (by their items). The readings are the ones the ship's rules give; `full` is what fills a bar. The console that
    was had the five of the vent in a column of bars lying across; the live one has power as an upright bar of its
    own (`upright_power`, a place) and the four others in a well."""
    vent = places.VENT_BARS if vent is None else vent
    craft = places.CRAFT_BARS if craft is None else craft
    readings = (("drive", {}, 4, 212), ("shield_front", SHIELD_OVER, 4, 169), ("shield_back", SHIELD_OVER, 4, 169),
                ("item", {"item": "plating"}, 8, 44))
    if upright_power is None:
        readings = (("power", {}, FULL_POWER, 173),) + readings
    out = []
    if upright_power is not None:
        x, y, w, h = upright_power
        out.append({"area": {"x": x, "y": y, "w": w, "h": h}, "grows": "up", "source": "power", "full": FULL_POWER,
                    "colour": 173, "back": BAR_BACK, "frame": BAR_FRAME})
    for (x, y, w, h), (source, extra, full, colour) in zip(vent, readings):
        out.append(dict({"area": {"x": x, "y": y, "w": w, "h": h}, "grows": "right", "source": source, "full": full,
                         "colour": colour, "back": BAR_BACK, "frame": BAR_FRAME}, **extra))
    for (x, y, w, h), (item, colour) in zip(craft, (("gnat", 213), ("hornet", 29), ("maul", 220))):
        out.append({"area": {"x": x, "y": y, "w": w, "h": h}, "grows": "right", "source": "item", "item": item,
                    "full": 6, "colour": colour, "back": BAR_BACK, "frame": BAR_FRAME})
    return out


# The dials of the console (see compass.md for their pictures, which tools/compass.py draws). The big dial on the
# left is the Ebb clock: a gauge of the day, drawn from its frames in compass_sheet.png as
# compass.cuts.json says, with its plate ("DAY n/40") and its empty seat (`socket`) for a tug with no Ebb clock fitted
# (the item keeps its id, star_compass). The two round dials are gauges cut from gauge_sheet.png as gauge.cuts.json
# says: one run of needles, and a face for each dial (the thrusters on the left).
SOCKET_ART_EXISTS = True
# The days of the run: the Ebb comes on the last of them (numbers.lua and long_ebb_story.cpp say the same).
EBB_DAYS = 40
# The thrusters' dial reads thousandths of the use of all four axes at once.
THRUST_FULL = 1000


def dial_sockets():
    """How many sockets the tug's bays have."""
    return sum(socket.get("repeat", 1) for bay in SHIP["bays"] for socket in bay["sockets"])


def panel_dials(c):
    """The Ebb clock, its plate, the thrusters' and the integrity gauges, where the places put them."""
    cuts = json.load(open(os.path.join(ROOT, "pictures", "compass.cuts.json")))
    cut = cuts["cuts"]
    needle = cut["needle_0"]
    clock = {
        "kind": "gauge", "at": c["compass"][:2], "picture": cuts["sheet"], "frame": cuts["frame"],
        "needles": {"count": cuts["needles"], "columns": 16, "cut": needle[:2]},
        "face": cut["face"][:2], "pip": cut["pip"][:2], "source": "ebb_days", "full": EBB_DAYS,
        "item": "star_compass",
        "plate": {"at": c["compass_plate"][:2], "cut": cut["strip"][:2], "cut_dim": cut["strip_dim"][:2],
                  "size": cut["strip"][2:], "text": [cuts["strip"]["well"][0], cuts["strip"]["well"][1]],
                  "colour": TEXT, "dim_colour": 8, "format": "DAY {}/{full}"},
    }
    if SOCKET_ART_EXISTS:
        clock["socket"] = cut["socket"][:2]
    out = [clock]
    gauges = json.load(open(os.path.join(ROOT, "pictures", "gauge.cuts.json")))
    for key, source, face, full in (("gauge_speed", "thrusters", "thrusters", THRUST_FULL),
                                    ("gauge_integrity", "integrity", "integrity", dial_sockets())):
        out.append({"kind": "gauge", "at": c[key][:2], "picture": gauges["sheet"], "frame": gauges["frame"],
                    "needles": {"count": gauges["needles"], "columns": gauges["columns"],
                                "cut": gauges["cuts"]["needle_0"][:2]},
                    "face": gauges["cuts"]["face_" + face][:2], "source": source, "full": full})
    # How sound the hull is: a number in the window the picture has for it under the bars, in the window's middle
    # (no dial, and no plate laid: the window and the word over it are painted in the picture); red once it is low.
    if "hull_window" in c:
        out.append({"kind": "plate", "picture": cuts["sheet"], "source": "hull", "full": 100,
                    "plate": {"at": c["hull_window"][:2], "size": c["hull_window"][2:], "centred": True,
                              "text": [0, places.HULL_WORDS_DOWN],
                              "colour": TEXT, "dim_colour": 8, "format": "{}%",
                              "warn_at": SHIP["hull"]["low"], "warn_colour": STOP}})
    return out


# The windows of the tug's cabin the view can look out of, in the order V takes them: clockwise seen from above. The glass of the wheelhouse
# (the material tug_cabin of models/tug.glb) is a box with a sloped bow; its four vertical faces that look nearest
# ahead, right, astern and left are the windows (the two bow faces between ahead and the sides are glass too, and are
# not used). The eye stands in the middle of the face and a quarter of a metre inside it, looking along the face's
# outward normal. Metres are 24 units, as in models/ships.json.
WINDOW_FACES = (("ahead", (0.0, 1.0)), ("right", (1.0, 0.0)), ("astern", (0.0, -1.0)), ("left", (-1.0, 0.0)))
WINDOW_INSET = 0.25
UNITS_PER_METRE = 24


def glass_faces():
    """The planar faces of the cabin's glass that stand upright: a list of (outward normal (x, y, z), the face's
    corners) in the model's metres (x right, y up, z ahead)."""
    import math
    import glb_read
    parts = glb_read.read(os.path.join(ROOT, "models", "tug.glb"))
    glass = [p for p in parts if p["name"] == "tug_cabin"][0]
    pts = glass["points"]
    centre = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
    groups = {}
    for tri in glass["triangles"]:
        a, b, c = (pts[i] for i in tri)
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        length = math.sqrt(sum(x * x for x in n))
        n = [x / length for x in n]
        mid = [(a[k] + b[k] + c[k]) / 3 for k in range(3)]
        if sum(n[k] * (mid[k] - centre[k]) for k in range(3)) < 0:
            n = [-x for x in n]
        if abs(n[1]) > 0.01:
            continue
        key = tuple(round(x, 3) for x in n)
        group = groups.setdefault(key, [n, set()])
        group[1].update(tuple(round(x, 4) for x in p) for p in (a, b, c))
    return [(g[0], sorted(g[1])) for g in groups.values()]


def cabin_windows():
    """The layout's `windows`: for each of WINDOW_FACES the face of the glass that looks most that way, as the eye's
    place in the tug's units (x right, y ahead, z up, from its centre) and the way it looks (65536 to the turn)."""
    import math
    faces = glass_faces()
    out = []
    for _, (wx, wz) in WINDOW_FACES:
        n, corners = max(faces, key=lambda f: f[0][0] * wx + f[0][2] * wz)
        middle = [sum(p[k] for p in corners) / len(corners) for k in range(3)]
        eye = [middle[k] - n[k] * WINDOW_INSET for k in range(3)]
        out.append({"x": round(eye[0] * UNITS_PER_METRE), "y": round(eye[2] * UNITS_PER_METRE),
                    "z": round(eye[1] * UNITS_PER_METRE),
                    "yaw": round(math.atan2(n[0], n[2]) / (2 * math.pi) * 65536) % 65536,
                    "pitch": round(math.asin(max(-1.0, min(1.0, n[1]))) / (2 * math.pi) * 65536)})
    return out


# The lamps of the picture painted to show which window is in use: the first four of the five round lamps of the
# centre panel (places.INDICATOR_LAMPS), dark amber glass while the view is not out of that window and a bright
# amber glow while it is. A lamp is round, with a shade and a glint, so it is several rectangles of the layout
# (places.LAMP_PIECES), all of the same window: the lamps' bodies come first, lamp by lamp.
def window_indicators():
    out = []
    for i, (x, y, _, _) in enumerate(places.INDICATOR_LAMPS):
        for (dx, dy, w, h), part in places.LAMP_PIECES:
            out.append({"area": {"x": x + dx, "y": y + dy, "w": w, "h": h}, "off": places.LAMP_OFF[part],
                        "on": places.LAMP_ON[part], "source": "view_window", "index": i})
    return out


def cockpit_lights():
    """The rectangles of content/cockpit.json's `lights`: one for each socket of the ship, bay by bay."""
    return [{"x": x, "y": y, "width": w, "height": h} for x, y, w, h in places.PANEL_LIGHTS]


def cockpit_content_text(content):
    """content/cockpit.json as text: a line to each key, and a line to each of the lights."""
    lines = []
    for key, value in content.items():
        if key == "lights":
            lines.append('  "lights": [\n' + ",\n".join("    " + json.dumps(light) for light in value) + "\n  ]")
        else:
            lines.append("  %s: %s" % (json.dumps(key), json.dumps(value)))
    return "{\n" + ",\n".join(lines) + "\n}\n"


def craft_places(name, show=None):
    """One `crafts` entry of the cockpit's layout: the kind of craft, its panel and frame (the pictures craft_art.py
    draws), and the places of its view's instruments from places.CRAFTS. `show` names what the panel leaves out."""
    c = places.CRAFTS[name]
    gx, gy, gw, gh = c["gauges"]
    xs = c["columns"]
    cuts = c["cuts"]
    missile = {
        "view_h": c["view_h"],
        "gauges": dict(zip("xywh", c["gauges"])), "gauges_max_y": c["gauges_max_y"],
        "piece_base": c["base"], "piece_rise": c["rise"], "piece": list(c["piece"]),
        "filler": {"x": gx + gw - 2, "y": gy, "w": 2, "h": gh}, "filler_colour": BLACK,
        "charge": {"cut": list(cuts[0]), "x": xs[0]},
        "speed": {"cut": list(cuts[1]), "x": xs[1]},
        "hull": {"cut": list(cuts[2]), "x": xs[2]},
    }
    if "radar" in c:
        rx, ry, rw, rh = c["radar"]
        missile["radar"] = [rx, ry]
        missile["radar_size"] = [rw, rh]
    if "name" in c:
        missile["system_name"] = dict(zip("xywh", c["name"]))
    if "speed_full" in c:
        missile["speed_full"] = c["speed_full"]
    if show:
        missile["show"] = show
    return {"craft": c["craft"], "panel": c["panel"], "frame": c["frame"], "missile": missile}


def cockpit(which=None):
    """The cockpit: the canopy picture's window, the lance's meter, the missiles' crosses, the speed slider and fuel
    gauge, the target's display and radar, and the hornet's panel (what is flown away from the tug). `which` is
    "now" or "next" for one of the two sets of places (by default the live one, places.COCKPIT)."""
    if which is None:
        which = "next" if places.NEXT_IS_LIVE else "now"
    c = places.COCKPIT_NEXT if which == "next" else places.COCKPIT_NOW
    vent = places.VENT_BARS_NEXT if which == "next" else places.VENT_BARS_NOW
    craft = places.CRAFT_BARS_NEXT if which == "next" else places.CRAFT_BARS_NOW
    h = places.HORNET
    x, y, w, hh = c["hull_bar"]
    gx, gy, gw, gh = h["gauges"]
    pw, ph = h["piece"]
    xs = [gx + 2 + 32 * i for i in range(3)]
    return {
        "space": [960, 540],
        "shape": "square",
        "window": dict(zip("xywh", c["window"])),
        "star_field": [511, c["window"][3] - 1],
        "stars": 48,
        "star_spread": 1,
        # (The sky is still at the tug's own speed and its stars streak only at light speed; the dust shows the
        # speed. Their colours are entries 234 to 238, which nothing is drawn in and the engine does not animate.)
        "streak": {"sublight": 0, "light": 100},
        "sky": {"stars": 1536, "seed": 7, "bright": 4, "band": 10, "stretch": 45, "streak_from_motion": True,
                "colours": [234, 235, 236, 237, 238],
                "rgb": [[62, 68, 92], [104, 112, 140], [150, 158, 184], [204, 210, 228], [252, 250, 244]]},
        "dust": {"count": 192, "box": 512, "near": 40, "trail": 50, "drive_speed": 400,
                 "colours": [234, 235, 236]},
        # (The eye is in the wheelhouse at the tug's nose: the cabin's box is x -4.8 to 4.8 m, forward 17.3 to 21.7 m and up
        # 3.8 to 8.9 m of the model, and a unit is a twenty-fourth of a metre. The view, the sight, the gun's muzzle and
        # the radar go from there; what touches what is still tested on the tug's boxes.)
        "eye": {"x": 0, "y": 468, "z": 152},
        # (V looks out of each of the four windows of the cabin in turn, and the lamps under the view show which.)
        "windows": cabin_windows(),
        "focal": 832,
        "field_of_view_setting": True,
        # (The meshes are drawn for square pixels: a ball is round.)
        "square_models": True,
        "radar": dict(zip("xywh", c["radar"]), **({"field": [100, 75]} if which == "next" else {})),
        "display": dict(zip("xywh", c["display"]), **({"focal": 410} if which == "next" else {})),
        # (The docking readout stands low in the middle of the window, its lamps in the green of the panel's.)
        "dock_readout": {"x": 480, "y": 266, "line": 16, "colour": 14, "lit": GO, "shadow": 0},
        # (The plate on the left pillar goes down to the room under the bridge: scripts/boarding.lua.)
        "hoist": {"area": dict(zip("xywh", places.HOIST)), "room": "tug_cockpit", "entry": "seat"},
        "hull_bar": {"y": y + 3, "middle": x + w // 2, "clear_from": x, "clear_to": x + w - 1,
                     "whole_colour": GO, "left_colour": MARK_ALT},
        "message": {"clear": dict(zip("xywh", c["message"])), "text": [c["message"][0] + 4, c["message"][1] + 2],
                    "colour": TEXT, "turret": [c["message"][0] + 4, TURRET_LINE_Y]},
        "meter": dict(zip("xywh", c["meter"]), full=FULL_GUN_WAIT),
        "crosses": dict(zip("xywh", c["crosses"])),
        # (The slider stands at the tug's true speed, whichever way it goes; the pale mark across it is the part of
        # that along the nose. The green pointer beside it is the throttle's setting, on the same scale.)
        "slider": {"x": c["slider"][0], "top": c["slider"][1], "w": c["slider"][2], "h": c["slider"][3],
                   "cut": [c["slider_piece"][0], c["slider_piece"][1]], "max_y": c["slider"][1] + c["slider"][3],
                   "travel": c["slider"][3] - 20, "full": FULL_SPEED,
                   "true_speed": {"colour": WHITE, "edge": BLACK, "overhang": 3},
                   "throttle_tick": {"colour": GO + 1, "edge": BLACK, "length": 10, "gap": 4}},
        "fuel": {"x": c["fuel"][0], "w": c["fuel"][2], "h": c["fuel"][3], "cut_x": c["fuel_piece"][0],
                 "cut_w": c["fuel_piece"][2], "line_x": c["fuel"][0] + c["fuel"][2] - 2,
                 "max_y": c["fuel"][1] + c["fuel"][3], "travel": c["fuel"][3] - 20, "line_colour": MARK},
        "lights": {"fill": True, "colours": list(PANEL_LIGHT_COLOURS)},
        "bars": panel_bars(c["power_bar"] if which == "next" else None, vent, craft),
        **({"dials": panel_dials(c)} if which == "next" else {}),
        **({"indicators": window_indicators()} if which == "next" else {}),
        # (The engine animates the five entries of the red glow and the four of the blinking lights. The cockpit's
        # picture and the ships are drawn in the palette's 224 colours, so these nine are entries nothing is drawn
        # in (225 to 239 are left black): nothing in the cockpit flashes. The palette's own glow ramp, from 64, is
        # ordinary shading all over the picture.)
        "blink_entries": {"flash": 225, "pulse": 226, "amber": 227, "blue": 228},
        "glow_first": 229,
        "sight_colour": MARK,
        # (The blue flight path marker shows where the tug is really going: on the sight while it goes where it
        # points, off toward the way it still slides in a turn, and two chevrons at the view's edge when that is out
        # of sight. Its blue is put in entry 239, which nothing is drawn in. The sight is over it.)
        "flight_path": {"colour": FLIGHT_PATH, "rgb": [64, 144, 255], "radius": 8, "wing": 7, "fin": 5,
                        "arrow": 8, "inset": 20, "least_speed": 4},
        # (The chosen target has red corners about the middle of what is seen of it, or a red arrow toward it at the
        # view's edge: unlike the sight's yellow box, which says the lance reaches what is ahead. The least size is
        # outside that box; the most is a sixth of the view's height, so that a near ship is not hidden.)
        "target_mark": {"colour": STOP + 1, "least": 16, "most": 26, "stroke": 5, "padding": 5,
                        "arrow": 16, "turret": True},
        "glare_colour": TEXT,
        "doors": [0, 0],
        "missile": {
            "view_h": h["view_h"], "radar": [h["radar"][0], h["radar"][1]], "flash_colour": TEXT,
            "gauges": dict(zip("xywh", h["gauges"])), "gauges_max_y": gy + gh,
            "piece_base": h["piece_base"], "piece": [pw, ph],
            "filler": {"x": gx + gw - 2, "y": gy, "w": 2, "h": gh}, "filler_colour": BLACK,
            "charge": {"cut": list(h["piece_cuts"][0]), "x": xs[0]},
            "speed": {"cut": list(h["piece_cuts"][1]), "x": xs[1]},
            "hull": {"cut": list(h["piece_cuts"][2]), "x": xs[2]},
            "dark_bar": [[GO, BLACK], [STOP, BLACK]],
            "system_name": dict(zip("xywh", h["system_name"])), "name_colours": [TEXT, BLACK],
        },
        # (The craft the tug carries have views of their own: the fighter's canopy with its bigger radar and
        # instruments, and the kamikaze craft's armoured shell with a radar between its two readings.)
        "crafts": [craft_places("maul", {"charge": False, "bars": False, "name": False}),
                   craft_places("hornet")],
    }


def ending():
    """The ending: the outcome's scene over drifting stars with a line set beside it, the page of the words the rules
    write for the outcome on its ground under the outcome's title, then the ark rising where the scene showed her (her
    part of the pictures' `ending.png`), her colours turning to those of the outcome, with the closing words under
    her. The three outcomes are numbered as the story numbers them (0 wintering, 1 cast off, 2 fair wind); each has
    its scene, its own cut of the picture and one fade of the glow's range (palette entries 64 to 95), with no second
    pass. Every place is `ending_places.py`'s, for the closing fonts' lines of 42 and 61 pixels at 1920 x 1080."""
    x, y, w, h = E.SAIL
    glow_first, glow_last = 64, 95
    fades = [{"from": [0, 0, 0], "to": to, "colours": [glow_first, glow_last]}
             for to in ([6, 8, 14], [30, 36, 50], [63, 50, 20])]
    outcomes = []
    for i, name in enumerate(E.OUTCOMES):
        outcome = {"name": E.NAMES[name], "passes": [[i], []], "cut": [i * w, 0, w, h]}
        if name != "winter":  # (the ending's own scene is the wintering's)
            outcome["scene"] = "ending_" + name
        outcomes.append(outcome)
    return {
        "space": list(E.SPACE),
        "shape": "square",
        "text_colour": 225,
        "text_shade": [58, 56, 48],
        "fonts": "closing",
        "text_font": 0,
        "title_font": 1,
        "stars": {"centre": [960, 540], "field": [512, 512], "spread": 4},
        "scene": [0, 0],
        "page": {"at": list(E.PAGE[:2]), "width": E.PAGE[2]},
        "narration": {"at": list(E.NARRATION[:2]), "width": E.NARRATION[2]},
        "closing_title": list(E.CLOSING_TITLE),
        "closing_line": list(E.CLOSING_LINE),
        "page_heading": list(E.HEADING),
        "page_panel": {"rect": list(E.PANEL), "colour": BLACK, "edge": E.PANEL_EDGE, "foot": E.PANEL_FOOT},
        "planet": {"cut": [2 * w, 0, w, h], "x": x, "start": y + E.RISE, "stop": y, "gone": -h},
        "glow": [glow_first, glow_last],
        "fades": fades,
        "outcomes": outcomes,
    }


def main():
    check = "--check" in sys.argv
    bad = False
    for problem in places.craft_problems():
        print("places.CRAFTS: " + problem)
        bad = True
    for name, record in (("trade", trade()), ("engine_room", engine_room()), ("system_view", system_view()), ("talk", talk()),
                         ("cockpit", cockpit()), ("chart", chart()),
                         ("ending", ending())):
        # (Letters are written as they are, as starspeed-studio writes them.)
        text = json.dumps(record, indent=1, ensure_ascii=False) + "\n"
        path = os.path.join(ROOT, "layouts", name + ".json")
        if check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print("layouts/%s.json differs from what layouts.py writes" % name)
                bad = True
        else:
            open(path, "w", encoding="utf-8").write(text)
    # (The record of places.COCKPIT_NEXT under its own name, whichever set is live: see places.py. It is a tools
    # file that the tests of the dials read.)
    text = json.dumps(cockpit("next"), indent=1) + "\n"
    path = os.path.join(HERE, "cockpit_next.json")
    if check:
        if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
            print("tools/cockpit_next.json differs from what layouts.py writes")
            bad = True
    else:
        open(path, "w", encoding="utf-8").write(text)
    # (The cockpit's content names the places of the lights the layout paints.)
    path = os.path.join(ROOT, "content", "cockpit.json")
    content = json.load(open(path))
    if check:
        if content.get("lights") != cockpit_lights():
            print("content/cockpit.json's lights differ from what layouts.py writes")
            bad = True
    elif content.get("lights") != cockpit_lights():
        content["lights"] = cockpit_lights()
        open(path, "w").write(cockpit_content_text(content))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
