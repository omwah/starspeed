"""Makes the three rooms of the boarding walk as the game has them, from the renders of tools/boarding_rooms.py.

    python3 tools/boarding_sheets.py <renders dir> <game dir>     # all of it
    python3 tools/boarding_sheets.py <renders dir> --only tug_lock <game dir> # one room's pictures (or more: a,b)
    python3 tools/boarding_sheets.py --places <game dir>          # the set files and the script's places alone
    python3 tools/boarding_sheets.py --check <game dir>           # whether those are what this writes (exit code 1: no)

    pictures/<room>_room.png            a room with its doors shut and without the tug's hoist
    sprites/boarding_hoist_<room>       the hoist, which the script moves
    sprites/boarding_hoist_<room>_floor its soft shadow on the deck, which goes as the hoist goes and comes as it comes
    sprites/boarding_<door>             a door as it opens and shuts: what changes, drawn under who walks there
    sprites/boarding_<door>_over        and what stands before whoever is beyond it: the wall round it and its leaf
    rooms/<room>.json                   what stands where (the camera is the bridge's: tools/bridge_room.py)
    rooms/tug_cockpit.json              the tug's bridge as the pilot goes about in it, up from the helm
    rooms/tug_below.json                and the airlock room, down by the hoist from there
    scripts/boarding_places.lua         the places scripts/boarding.lua walks by

The pictures are in full colour, the sprites with soft edges. Needs numpy, scipy and Pillow for the pictures, and nothing
for the rest."""
import json
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boarding_rooms as way
import bridge_room as room

TICKS = 70
STEPS = way.STEPS
WIDEST = 4096
FAINT = 7          # of a change of light of fewer levels than this, of 255, no more than a trace is kept
SPECK = 60         # fewer changed points than this, alone, are not kept
# The doors: the room each is in, the render its steps are of, the wall it is in, which end of
# the walk is beyond it, and how many ticks it takes.
DOORS = {
    "tug_hatch": dict(room="tug_lock", steps="tug_lock", wall=way.LOCK["y"], end=-1, ticks=112),
    "ark_hatch": dict(room="ark_lock", steps="ark_lock", wall=way.ARK_WALL, end=0, ticks=98),
    "ark_elevator": dict(room="ark_lock", steps="ark_elevator", wall=room.BULKHEAD + 0.1, end=-1, ticks=56),
}
SHADOW = 5         # how many steps the hoist's shadow goes in, and the ticks of each
SHADOW_TICKS = 8
RIDES = {"tug_bridge": -6.2, "tug_lock": 7.6}       # how far the hoist is seen to go in each room
STANDS = 0.1                                        # how far its floor is above the deck


def places():
    """Where the pilot goes in each room, on the way out, and how far the hoist moves in the picture."""
    out = {name: {"walk": [room.at(*p) for p in points]} for name, points in way.WALKS.items()}
    for name, far in RIDES.items():
        spot = way.WALKS[name][-1 if name == "tug_bridge" else 0]
        (x0, y0), (x1, y1), stood = room.seen(*spot), room.seen(*spot, far), room.seen(*spot, STANDS)
        out[name]["ride"] = [int(round(x1 - x0)), int(round(y0 - y1))]
        out[name]["stands"] = int(round(y0 - stood[1]))
    crew = out["ark_lock"]
    crew["porter"] = [room.at(*p) for p in way.PORTER]
    return out


def lua(value, depth=0):
    if isinstance(value, dict):
        pad = "  " * (depth + 1)
        return "{\n" + "".join("%s%s = %s,\n" % (pad, k, lua(v, depth + 1)) for k, v in value.items()) + "  " * depth + "}"
    if isinstance(value, list):
        return "{ " + ", ".join(lua(v, depth) for v in value) + " }"
    return json.dumps(value)


def place_file():
    return ("-- The places of the boarding walk's rooms, in their own measures. Written by tools/boarding_sheets.py.\n"
            "--   walk    where the pilot goes, one place after another, on the way out\n"
            "--   ride    how far the hoist goes in the picture, across and up\n"
            "--   stands  how far up the pilot stands on it\n"
            "--   porter  where the porter fetches a part from, and where it sets it down\n"
            "return " + lua(places()) + "\n")


def crates():
    """The outlines of the crates in the ark's room, which hide who passes behind them."""
    out = []
    for cx, cy, cz, w, d, h, turn in way.CRATES:
        a = math.radians(turn)
        out.append(room.hull([(cx + u * w / 2 * math.cos(a) - v * d / 2 * math.sin(a),
                               cy + u * w / 2 * math.sin(a) + v * d / 2 * math.cos(a), z)
                              for u in (-1, 1) for v in (-1, 1) for z in (cz, cz + h)]))
    return out


RAIL_IN = 0.07       # how far in from the platform's edge the hoist's rails stand (boarding_rooms.hoist)
RAIL_OFF = 0.2       # how far off a rail feet are kept


def hoist_line(spot):
    """The hoist's baseline: its farther rail. It is drawn over all that stands farther off (the suit locker, and who
    walks behind the rail), and under who stands on it or nearer."""
    return room.at(spot[0], spot[1] + way.HOIST["w"] / 2 - RAIL_IN)[1]


def rail_notch(spot, wall):
    """The hoist's farther rail, cut out of the floor whose side at x = `wall` it runs out of: the four corners to
    go into that side, in the order of rising y."""
    half = way.HOIST["w"] / 2
    end = spot[0] - math.copysign(half + RAIL_OFF, wall - spot[0])
    y = spot[1] + half - RAIL_IN
    return [(wall, y - RAIL_OFF), (end, y - RAIL_OFF), (end, y + RAIL_OFF), (wall, y + RAIL_OFF)]


def set_file(name):
    walk = way.WALKS[name]
    far, near = max(p[1] for p in walk), room.NEAR
    turned = {"tug_bridge": ("out", "s", "back", "s"), "tug_lock": ("out", "s", "back", "s"),
              "ark_lock": ("out", "s", "back", "s")}[name]
    entries = [{"id": turned[0], "at": room.at(*walk[0]), "facing": turned[1]},
               {"id": turned[2], "at": room.at(*walk[-1]), "facing": turned[3]}]
    objects, behinds, actors = [], [], []
    if name in RIDES:
        spot = way.WALKS[name][-1 if name == "tug_bridge" else 0]
        objects.append({"id": "hoist", "sprite": "boarding_hoist_" + name, "at": room.at(*spot),
                        "baseline": hoist_line((way.HOIST["x"], way.HOIST["y"]) if name == "tug_bridge" else way.LANDED)})
        objects.append({"id": "hoist_floor", "sprite": "boarding_hoist_%s_floor" % name, "baseline": 1,
                        "states": {"here": {"tag": "here"}, "away": {"tag": "away"},
                                   "going": {"tag": "going", "next": "away"}, "coming": {"tag": "coming", "next": "here"}},
                        "state": "here"})
    for door, d in DOORS.items():
        if d["room"] != name:
            continue
        states = {s: {"tag": s} for s in ("shut", "open")}
        states.update({"opening": {"tag": "opening", "next": "open"}, "shutting": {"tag": "shutting", "next": "shut"}})
        line = int(round(room.seen(0, d["wall"])[1]))
        objects.append({"id": door, "sprite": "boarding_" + door, "baseline": 2, "states": states, "state": "shut"})
        objects.append({"id": door + "_over", "sprite": "boarding_%s_over" % door, "baseline": line, "states": states, "state": "shut"})
    pilot = {"id": "pilot", "costume": room.PILOTS[0], "at": room.at(*walk[0]), "facing": "s", "speed": room.PILOT_SPEED, "pilot": True}
    if name == "tug_bridge":
        floor = [{"outline": [room.at(*p) for p in ((-5.6, 1.0), (2.2, 1.0), (2.2, 2.1), (-5.6, 2.1))]}]
        # Who goes down by the hoist passes behind the sill of the back wall.
        x, half, y = way.HOIST["x"], way.HOIST["w"] / 2 + 0.3, way.REAR - 0.12
        sill = [(x - half - 0.4, y, -0.02), (x + half, y, -0.02), (x + half, y, 0.16), (x + half, y + 0.24, 0.16),
                (x - half - 0.4, y + 0.24, 0.16)]
        behinds.append({"poly": [[int(round(v)) for v in room.seen(*p)] for p in sill], "baseline": room.HEIGHT})
        # And so does who walks near that wall: the rest of the sill, and its two posts there, stand before their feet.
        long = way.SIDE + 0.3 - (x + half)
        rest = room.solid_box(x + half + long / 2, y + 0.06, 0, long, 0.36, 0.16)
        behinds.append({"poly": room.hull(rest), "baseline": room.HEIGHT})
        behinds += [{"poly": room.hull(room.solid_box(post, way.REAR, 0.02, 0.34, 0.3, 0.24)), "baseline": room.HEIGHT}
                    for post in (-2.1, 2.1)]
    elif name == "tug_lock":
        x = way.LOCK["x"]
        objects += suit_locker()
        floor = [{"outline": [room.at(*p) for p in ((x - 0.7, -4.0), (5.2, -4.0), (5.2, 0.8), (x + 0.4, 0.8), (x + 0.4, 7.8), (x - 0.7, 7.8))]}]
    else:
        x = way.CAR["x"]
        floor = [{"outline": [room.at(*p) for p in ((x - 0.4, 0.4), (8.2, 0.4), (8.2, 3.6), (0.5, 3.6), (0.5, 11.4), (-0.5, 11.4), (-0.5, 3.6),
                                                    (x + 0.4, 3.6), (x + 0.4, 5.6), (x - 0.4, 5.6))],
                  "holes": [[room.at(bx + sx * (room.BIN["w"] / 2 + 0.06), by + sy * (room.BIN["d"] / 2 + 0.1))
                             for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for bx, by in way.BINS]}]
        line = room.at(0, way.CRATES[0][1])[1]
        behinds += [{"poly": p, "baseline": line} for p in crates()]
        behinds += [{"poly": room.hull(room.solid_box(bx, by, 0, room.BIN["w"], room.BIN["d"], room.BIN["h"])),
                     "baseline": room.at(0, by + room.BIN["d"] / 2)[1]} for bx, by in way.BINS]
        fetch, slow = room.at(*way.PORTER[0]), room.AUTOMATON_SPEED
        actors = [{"id": "part", "costume": "automaton_part", "at": fetch, "facing": "e"},
                  {"id": "porter", "costume": "automaton_porter", "at": fetch, "facing": "e", "speed": slow},
                  {"id": "fitter", "costume": "automaton_fitter", "at": room.at(*way.FITTER[0]), "facing": "n", "speed": slow}]
    out = {"format": 3, "made_by": "tools/boarding_sheets.py", "made_print": room.NO_PRINT, "space": [room.WIDTH, room.HEIGHT],
           "backdrop": name + "_room", "outline": False, "seed": 5, "objects": objects, "entries": entries, "walkable": floor}
    if name == "tug_bridge":
        out["format"], out["windows"] = 4, [window for window, _ in way.windows().values()]
    if behinds:
        out["walk_behinds"] = behinds
    out["scale"] = {"far": [int(round(room.seen(0, far)[1])), int(round(100 * room.unit(far) / room.unit(near)))],
                    "near": [int(round(room.seen(0, near)[1])), 100]}
    out["actors"] = [pilot] + actors
    return out


def suit_locker():
    """The suit locker's two sprites (tools/suit_locker.py), over the picture of the tug's airlock room."""
    line = room.at(0, way.LOCKER["y"])[1]
    return [{"id": "locker_floor", "sprite": "suit_locker_floor", "baseline": 1},
            {"id": "locker", "sprite": "suit_locker", "baseline": line}]


BY_LOCKER = (3.95, 1.45)      # where the pilot stands to change
# The floor there: from the hoist to the back wall, round the crate, beside the rack of bottles, before the locker.
# (On the hoist's side of the room the floor goes in round the rail at the back of the platform.)
BELOW = [(-2.65, -4.0), (5.1, -4.0), *rail_notch(way.LANDED, 5.1), (5.1, 1.3), (3.4, 1.9), (3.1, 2.6), (-0.1, 3.3), (-3.6, 3.3), (-3.6, -1.4),
         (-2.65, -1.7)]
SEAT = (0.15, 2.45)           # the pilot's seat on the bridge (boarding_rooms.tug_bridge)
BY_SEAT = (1.35, 1.6)         # and where the pilot stands up from it: the walk's own first place


def below():
    """The set file of the tug's airlock room where the pilot is the player's: the walk's own room with its hatch shut."""
    out = set_file("tug_lock")
    landed = room.at(*way.LANDED)
    floor, locker = suit_locker()
    out["objects"] = [
        dict(out["objects"][0], name="The hoist", walk_to=landed, facing="s"),
        out["objects"][1], floor,
        dict(locker, name="The suit locker", walk_to=room.at(*BY_LOCKER), facing="n")]
    out["entries"] = [{"id": "down", "at": landed, "facing": "s"}]
    out["walkable"] = [{"outline": [room.at(*p) for p in BELOW]}]
    cx, cy, w, d, h, turn = way.CRATE
    a = math.radians(turn)
    crate = [(cx + u * w / 2 * math.cos(a) - v * d / 2 * math.sin(a), cy + u * w / 2 * math.sin(a) + v * d / 2 * math.cos(a), z)
             for u in (-1, 1) for v in (-1, 1) for z in (0, h)]
    out["walk_behinds"] = [{"poly": room.hull(crate), "baseline": room.at(0, cy)[1]}]
    out["actors"][0]["player"] = True
    # A wisp of steam (content/particles.json) from the farthest of the air bottles, at the red wheel of its valve: whoever
    # stands nearer than the bottle hides it.
    x, y, _ = way.BOTTLES
    valve = (x + 0.42, y + 0.6)
    out["format"] = 5
    out["emitters"] = [{"id": "valve", "effect": "valve_steam", "at": [int(round(v)) for v in room.seen(*valve, 1.98)],
                        "facing": [1, -3], "baseline": room.at(0, valve[1])[1]}]
    return out


def cockpit():
    """The set file of the tug's bridge where the pilot is the player's: the seat and the console lead back to the helm."""
    out = set_file("tug_bridge")
    landed, by_seat = room.at(*way.WALKS["tug_bridge"][-1]), room.at(*BY_SEAT)
    x, y = SEAT
    console = [(-4.75, 3.98, 0.1), (-4.85, 3.85, 0.95), (-4.85, 4.8, 2.2), (4.85, 4.8, 2.2), (4.85, 3.85, 0.95), (4.75, 3.98, 0.1),
               (x + 1.0, 3.98, 0.1), (x + 0.75, y, 0.0), (x - 0.6, y, 0.0), (x - 0.7, 3.98, 0.1)]
    out["objects"] = [
        dict(out["objects"][0], name="The hoist", walk_to=landed, facing="s"), out["objects"][1],
        {"id": "controls", "sprite": "tug_chair", "baseline": room.at(0, y)[1], "name": "The helm", "walk_to": by_seat, "facing": "nw",
         "area": {"poly": [[int(round(v)) for v in room.seen(*p)] for p in console]}}]
    out["entries"] = [{"id": "seat", "at": by_seat, "facing": "s"}, {"id": "hoist", "at": landed, "facing": "s"}]
    far = 3.3
    # (The rail at the back of the hoist's platform, out of the floor's left side.)
    rail = rail_notch((way.HOIST["x"], way.HOIST["y"]), -5.6)
    out["walkable"] = [{"outline": [room.at(*p) for p in ((-5.6, 1.0), (4.6, 1.0), (4.6, far), (-5.6, far), *reversed(rail))],
                        "holes": [[room.at(x + u, y + v) for u, v in ((-0.95, -0.65), (0.95, -0.65), (0.95, 0.5), (-0.95, 0.5))]]}]
    out["scale"]["far"] = [int(round(room.seen(0, far)[1])), int(round(100 * room.unit(far) / room.unit(room.NEAR)))]
    out["actors"][0]["player"] = True
    return out


def written():
    """The files that need no renders, by path."""
    out = {"rooms/%s.json" % n: room.stamped(room.text(set_file(n)) + "\n") for n in way.WALKS}
    out["rooms/tug_cockpit.json"] = room.stamped(room.text(cockpit()) + "\n")
    out["rooms/tug_below.json"] = room.stamped(room.text(below()) + "\n")
    out["scripts/boarding_places.lua"] = place_file()
    return out


# ---------------------------------------------------------------------------------------------

def draw(src, game, only=None):
    import numpy as np
    from PIL import Image
    from scipy import ndimage
    import boarding_clip as clip
    import full_colour as F
    rooms = clip.Rooms(src, only=only)

    def lit(steps, k):
        """The render's own colours, evened out so that its grain is no change."""
        with Image.open(os.path.join(src, "%s.%d.png" % (steps, k))) as pic:
            pic = np.asarray(pic.convert("RGB").resize((room.WIDTH, room.HEIGHT), Image.LANCZOS), dtype=np.float32)
        return ndimage.uniform_filter(pic, (5, 5, 1))

    def without_specks(mask):
        """What changes, without the lone points that would only make its cut wider."""
        near, count = ndimage.label(ndimage.binary_dilation(mask, iterations=4))
        if not count:
            return mask
        return mask & (ndimage.sum_labels(mask, near, np.arange(count + 1)) >= SPECK)[near]

    def sprite(name, cuts, tags):
        """A sheet of the pictures `cuts` ({key: (pixels, left, top)}) and its description; `tags`, {tag: [(key, ticks)]}."""
        def laid(wide):
            """The cuts in rows no wider than `wide`: where each is, and the sheet's width and height."""
            at, x, y, tall, used = {}, 0, 0, 0, 0
            for key in sorted(cuts, key=lambda k: -cuts[k][0].shape[0]):
                h, w = cuts[key][0].shape[:2]
                if x + w > wide:
                    x, y, tall = 0, y + tall, 0
                at[key], tall = (x, y, w, h), max(tall, h)
                x += w
                used = max(used, x)
            return at, used, y + tall

        widest = max(c[0].shape[1] for c in cuts.values())
        tries = [t for t in map(laid, range(widest, max(WIDEST, widest) + 1, 16)) if max(t[1:]) <= WIDEST]
        if not tries:
            raise SystemExit("%s: its pictures are more than one sheet holds (%d each way)." % (name, WIDEST))
        at, wide, high = min(tries, key=lambda t: t[1] * t[2])
        sheet = np.zeros((high, wide, 4), dtype=np.uint8)
        for key, (x, y, w, h) in at.items():
            sheet[y:y + h, x:x + w] = cuts[key][0]
        F.write(os.path.join(game, "sprites", name + ".png"), sheet)
        frames, lines = [], []
        for tag, run in tags.items():
            once = ', "repeat": 1' if len(run) > 1 else ""
            lines.append('"%s": {"from": %d, "to": %d%s}' % (tag, len(frames), len(frames) + len(run) - 1, once))
            frames += [json.dumps({"cut": list(at[k]), "origin": [-cuts[k][1], -cuts[k][2]], "ticks": n}) for k, n in run]
        with open(os.path.join(game, "sprites", name + ".json"), "w", encoding="utf-8") as f:
            f.write('{\n  "format": 1,\n  "sheet": "%s.png",\n  "frames": [\n    %s\n  ],\n  "tags": {\n    %s\n  },\n  "hit": "box"\n}\n'
                    % (name, ",\n    ".join(frames), ",\n    ".join(lines)))
        print(name, "%d x %d" % sheet.shape[1::-1], flush=True)

    for name in only or way.WALKS:
        back = rooms.hoist[name].gone if name in rooms.hoist else rooms.at[name][0]
        F.write_room(os.path.join(game, "pictures", name + "_room.png"), back)
        if name in rooms.hoist:
            h = rooms.hoist[name]
            pic, x, y = F.trimmed(h.sprite)
            # (Its place is where the pilot stands on it.)
            sx, sy = room.at(*way.WALKS[name][-1 if name == "tug_bridge" else 0])
            sprite("boarding_hoist_" + name, {0: (pic, x - sx, y - sy)}, {"idle": [(0, TICKS)]})
            steps = {k: F.trimmed(F.over(np.zeros_like(back), h.shadow * (1 - k / SHADOW))) for k in range(SHADOW + 1)}
            run = [(k, SHADOW_TICKS) for k in range(SHADOW + 1)]
            sprite("boarding_hoist_%s_floor" % name, steps,
                   {"here": [(0, TICKS)], "away": [(SHADOW, TICKS)], "going": run, "coming": run[::-1]})
    for door, d in DOORS.items():
        if only and d["room"] not in only:
            continue
        steps, through = rooms.at[d["steps"]], rooms.through[d["steps"]]
        # Where the picture stands before whoever is beyond the wall: as far as they are seen there.
        x0 = y0 = 9999
        x1 = y1 = 0
        beyond = way.WALKS[d["room"]][d["end"]]
        for spot in (beyond, (beyond[0], d["wall"])):
            k, (sx, sy) = room.unit(spot[1]) / room.unit(room.NEAR), room.seen(*spot)
            x0, x1 = min(x0, sx - 160 * k), max(x1, sx + 160 * k)
            y0, y1 = min(y0, sy - 390 * k), max(y1, sy + 70 * k)
        near = np.zeros_like(through[0])
        near[max(0, int(y0)):int(y1) + 1, max(0, int(x0)):int(x1) + 1] = True
        under, over, unlit = {}, {}, lit(d["steps"], 0)
        for k in range(STEPS + 1):
            before = near & ~through[k]
            over[k] = F.trimmed(F.over(steps[k], ndimage.gaussian_filter(before.astype(np.float32), 0.7)))
            # (What changes goes on a little way under what stands before it, whose edge is soft.)
            light = np.abs(lit(d["steps"], k) - unlit).max(axis=2)
            kept = without_specks(light >= FAINT) & ~ndimage.binary_erosion(before, iterations=3)
            share = np.maximum(F.between(light, FAINT / 2, FAINT * 1.5), F.between(np.abs(steps[k] - steps[0]).max(axis=2), 0.03, 0.12))
            under[k] = F.trimmed(F.over(steps[k], share * F.between(ndimage.gaussian_filter(kept.astype(np.float32), 2), 0.05, 0.6)))
        each = [d["ticks"] // STEPS + (1 if i < d["ticks"] % STEPS else 0) for i in range(STEPS)]
        tags = {"shut": [(0, TICKS)], "open": [(STEPS, TICKS)], "opening": list(zip(range(STEPS), each)),
                "shutting": list(zip(range(STEPS, 0, -1), each))}
        sprite("boarding_" + door, under, tags)
        sprite("boarding_%s_over" % door, over, tags)


def main():
    game = sys.argv[-1]
    if sys.argv[1] == "--check":
        wrong = 0
        for name, want in written().items():
            path = os.path.join(game, name)
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != want:
                print("%s is not what tools/boarding_sheets.py writes. Run python3 tools/boarding_sheets.py --places ." % name)
                wrong = 1
        return wrong
    for name, want in written().items():
        with open(os.path.join(game, name), "w", encoding="utf-8") as f:
            f.write(want)
    if sys.argv[1] != "--places":
        draw(sys.argv[1], game, sys.argv[3].split(",") if sys.argv[2] == "--only" else None)
    return 0


if __name__ == "__main__":
    sys.exit(main())
