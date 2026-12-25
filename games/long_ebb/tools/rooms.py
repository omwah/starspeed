"""Builds and renders the game's rooms and backdrops in Blender, all in code.

    blender --background --factory-startup --python tools/rooms.py -- <name,...|all> <out dir> [--quick N] [--flat] [--gpu]

A name may be a pattern (`bridge_*`). Each room is written as <out dir>/<name>.png (colour, with alpha where the room is clear; room_fans as
<name>.<fan>.<frame>.png, each fan's square of the engine room with its blades turned a step); the
terrains also as <name>.shimmer.png (where their cycled colours go) and the speakers as
<name>.<frame>.png (as many frames as vellid.py, orrow.py and sesh.py, which build them, say; the
Warden's are warden_body/call_warden.py's). tools/pictures.py turns these into the game's indexed pictures.
The panels trade_back and room_back are reliefs seen square on, laid out in the units of the screens
they lie under, so the wells are where the layouts put things. The cockpit, the hornet_panel and the
frame are seen from the seat, with a vanishing point (cockpit_art.py), and keep their wells' places
by sinking each along the lines of sight through its rectangle. With --flat a room is rendered in one
grey with its wells' floors black and written as <name>.flat.png: its shapes alone, to judge its
silhouette by, and (the cockpit's) for tools/silhouette.py to hold against the places. With --gpu the graphics
card renders (much sooner; its grain is another than the processor's, so the ledger's command says which was used).
"""
import fnmatch
import math
import os
import random
import sys

sys.dont_write_bytecode = True

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blend as B  # noqa: E402
from blend import pal  # noqa: E402
import cockpit_art  # noqa: E402
import machines  # noqa: E402
import places  # noqa: E402

R = math.radians


def common_mats():
    return {
        "paint": B.mat("paint", pal("paint", 8), 0.55, 0.0, wear=pal("steel", 6), wscale=5.0, wamount=0.56, bump=0.25,
                       bscale=40, grain=0.35),
        "paint_dark": B.mat("paint_dark", pal("paint", 5), 0.6, wear=pal("steel", 4), wscale=7.0, wamount=0.55,
                            bump=0.2, grain=0.3),
        "steel": B.mat("steel", pal("steel", 9), 0.45, 0.45, bump=0.12, bscale=60, grain=0.25),
        "steel_dark": B.mat("steel_dark", pal("steel", 6), 0.55, 0.35, bump=0.15, bscale=50, grain=0.3),
        "steel_light": B.mat("steel_light", pal("steel", 12), 0.35, 0.5, grain=0.15),
        "black": B.mat("black", (8, 9, 12), 0.8),
        "rubber": B.mat("rubber", pal("grey", 3), 0.9, bump=0.3, bscale=80),
        "brass": B.mat("brass", pal("glow", 19), 0.4, 0.6, grain=0.2),
        "stripe": B.mat("stripe", pal("mark", 0), 0.6, wear=pal("grey", 2), wscale=9.0, wamount=0.6),
    }


def rivets(P, m, pts, z, r=2.2):
    for x, y in pts:
        P.stud(x, y, z, r, m)


def stripes(P, x, y, w, h, z, m_a, m_b, step=8):
    """A hazard band: slanted bars over a dark plate."""
    P.box(x, y, w, h, z, 2, m_b, 0.3)
    n = int(w // step)
    for i in range(n):
        if i % 2 == 0:
            cx, cy, _ = P.at(x + i * step + step / 2, y + h / 2)
            B.box((cx, cy, (z + 0.3) * P.s), (step * 0.55 * P.s, h * 1.25 * P.s, 0.6 * P.s), m_a, rot=(0, 0, R(-35)))


# ---------------------------------------------------------------------------------------------
# The panels


def cockpit():
    """The tug's cockpit from the seat: built in cockpit_art.py."""
    return cockpit_art.cockpit(common_mats())


def hornet_panel():
    """The launched craft's panel: built in cockpit_art.py."""
    return cockpit_art.hornet_panel(common_mats())


def trade_back():
    L = places.TRADE
    P = B.Panel(960, 540)
    M = common_mats()
    deck = B.mat("deck", pal("steel", 5), 0.7, 0.2, bump=0.3, bscale=25, grain=0.4)
    crate = B.mat("crate", pal("paint", 6), 0.7, wear=pal("paint", 3), wscale=4, wamount=0.5, bump=0.3, grain=0.4)
    slab = P.box(0, 0, 960, 540, 0, 10, deck, 0)
    # deck seams
    for i in range(1, 12):
        P.box(i * 80 - 1, 0, 2, 540, 0.2, 1, M["black"], 0)
    # the two docks: raised platforms with a sunk bed where the lists are written
    for key in ("left_list", "right_list"):
        x, y, w, h = L[key]
        dock = P.box(x - 22, y - 26, w + 44, h + 58, 12, 12, M["paint"], 2.5)
        P.well(dock, x - 6, y - 6, w + 12, h + 12, 12, 9)
        P.box(x - 7, y - 7, w + 14, h + 14, 4.5, 2, M["black"], 0)
        rivets(P, M["steel_light"], [(x - 14 + i * (w + 28) / 6, y - 16) for i in range(7)], 12)
        rivets(P, M["steel_light"], [(x - 14 + i * (w + 28) / 6, y + h + 22) for i in range(7)], 12)
        # bollards and crates on the dock's outer edge
        ox = x - 34 if key == "left_list" else x + w + 34
        for by in (y + 20, y + h / 2, y + h - 20):
            a = P.at(ox, by, 6)
            B.cyl(a, 9 * P.s, 14 * P.s, M["steel"], verts=20, bevel=1.5 * P.s)
        stripes(P, x - 22, y + h + 34, w + 44, 9, 0.5, M["stripe"], M["black"], 9)
    # the scale: a post, a beam, two chains each side, two pans (offer and request)
    px = L["table_line_x"]
    P.box(px - 4, 78, 8, 330, 14, 14, M["steel"], 3.0)
    a = P.at(px, 92, 20)
    B.cyl(a, 20 * P.s, 12 * P.s, M["brass"], verts=32, bevel=2 * P.s)
    B.cyl((a[0], a[1], a[2] + 5 * P.s), 7 * P.s, 8 * P.s, M["steel_dark"], verts=20, bevel=1 * P.s)
    P.box(px - 152, 86, 304, 12, 19, 6, M["brass"], 2.5)
    for key in ("offer", "request"):
        x, y, w, h = L[key]
        for cx_ in (x + 12, x + w - 12):
            P.bar(cx_, 96, cx_, y - 4, 16, 1.6, M["steel_light"])
            for ly in range(100, int(y) - 4, 7):
                a = P.at(cx_, ly, 16)
                B.torus(a, 2.6 * P.s, 0.9 * P.s, M["steel_light"], rot=(R(90), 0, R(90) if (ly // 7) % 2 else 0))
        pan = P.box(x - 4, y - 6, w + 8, h + 12, 13, 8, M["brass"], 3.0)
        P.well(pan, x - 2, y - 2, w + 4, h + 4, 13, 7)
        P.box(x - 3, y - 3, w + 6, h + 6, 7, 2, M["black"], 0)
    # the value bar: the scale's own dial, under the pans
    x, y, w, h = L["value_bar"]
    dial = P.box(x - 14, y - 12, w + 28, h + 26, 16, 8, M["steel"], 2.5)
    P.well(dial, x - 2, y - 4, w + 4, h + 8, 16, 6)
    P.box(x - 3, y - 5, w + 6, h + 10, 11, 2, M["black"], 0)
    for i in range(L["marker_places"]):
        P.box(x + 6 + i * L["marker_step"] + 9, y + h + 6, 2, 5, 16.3, 1, M["brass"], 0)
    # the shelf of buttons and the caption's strip
    x, y, w, h = L["button_shelf"]
    shelf = P.box(x, y, w, h, 10, 10, M["steel_dark"], 2.5)
    for bx, by, bw, bh in L["buttons"]:
        P.well(shelf, bx - 3, by - 3, bw + 6, bh + 6, 10, 5)
    x, y, w, h = L["caption"]
    cap = P.box(x - 10, y - 5, w + 20, h + 10, 8, 8, M["paint_dark"], 2.0)
    P.well(cap, x, y, w, h, 8, 5)
    P.box(x - 1, y - 1, w + 2, h + 2, 3.5, 1, M["black"], 0)
    x, y, w, h = L["title"]
    ttl = P.box(x - 12, y - 6, w + 24, h + 12, 9, 9, M["paint_dark"], 2.0)
    P.well(ttl, x, y, w, h, 9, 6)
    P.box(x - 1, y - 1, w + 2, h + 2, 3.5, 1, M["black"], 0)
    P.camera()
    P.lights(3.0, 0.8)
    B.lamp(P.at(480, 250, 200), 60, pal("glow", 22), radius=1.5)
    return dict(width=1920, height=1080, samples=48)


def room_back():
    """The engine room: its machines are built in machines.py."""
    return machines.engine_room(common_mats(), stripes)


def room_fans():
    """The engine room's fans, turning: built in machines.py, which renders each fan's pictures itself."""
    return machines.engine_room_fans(common_mats, stripes, sum(b"room_back"))


def frame():
    """The window pages' frame, a screen deep in a bulkhead: built in cockpit_art.py."""
    return cockpit_art.frame(common_mats())


def chart_table():
    """The star chart's table: built in chart_table.py."""
    import chart_table as table
    return table.relief(B, pal, common_mats(), rivets)


SCENES = {"cockpit": cockpit, "hornet_panel": hornet_panel, "trade_back": trade_back, "room_back": room_back,
          "room_fans": room_fans,
          "frame": frame, "chart_table": chart_table}

try:
    import views  # the scenes seen in perspective
    SCENES.update(views.SCENES)
except ImportError:
    pass
try:
    import systems  # the seven places of the system page
    SCENES.update(systems.SCENES)
except ImportError:
    pass
try:
    import cabins  # the three peoples' ships from inside
    SCENES.update(cabins.SCENES)
except ImportError:
    pass
try:
    import bridge_room  # the ark's bridge as a room, the Warden and the pilot's stand-in in it
    SCENES.update(bridge_room.SCENES)
except ImportError:
    pass


# The materials a flat render keeps black: the floors of the wells and the hull behind a view.
FLAT_BLACK = ("well", "black", "screen", "screen_dim")


def flatten():
    """Makes the scene one grey clay under white lights, the wells' floors black: its shapes alone."""
    import bpy
    clay = B.mat("clay", (150, 150, 150), 0.9)
    floor = B.glow("clay_floor", (0, 0, 0), 0.0)
    for o in bpy.context.scene.objects:
        if o.type not in ("MESH", "CURVE"):
            continue
        names = [m.name.split(".")[0] for m in o.data.materials if m is not None]
        dark = bool(names) and names[0] in FLAT_BLACK
        o.data.materials.clear()
        o.data.materials.append(floor if dark else clay)
    for o in bpy.context.scene.objects:
        if o.type == "LIGHT":
            o.data.color = (1.0, 1.0, 1.0)
    B.world((255, 255, 255), 0.35)


def use_gpu():
    """Has the graphics card render, by OptiX or else CUDA; the processor does where there is neither."""
    import bpy
    cycles = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            cycles.compute_device_type = kind
        except TypeError:
            continue
        cycles.get_devices()
        found = [d for d in cycles.devices if d.type == kind]
        if found:
            for d in cycles.devices:
                d.use = d.type == kind
            bpy.context.scene.cycles.device = "GPU"
            return
    print("no graphics card to render with: the processor renders")


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    name, out = args[0], os.path.abspath(args[1])
    quick = int(args[args.index("--quick") + 1]) if "--quick" in args else 1
    flat = "--flat" in args
    names = [n for n in SCENES if any(name == "all" or fnmatch.fnmatchcase(n, one) for one in name.split(","))]
    for one in name.split(","):
        if name != "all" and not fnmatch.filter(SCENES, one):
            sys.exit("no room is named %s" % one)
    for n in names:
        # (a picture that is another's with something changed is rendered with that one's seed)
        B.reset(seed=sum(getattr(globals().get("systems"), "SEED_OF", {}).get(n, n).encode()))
        if "--gpu" in args:
            use_gpu()
        made = SCENES[n]()
        if flat and not made.get("rendered"):
            flatten()
            B.render(os.path.join(out, n + ".flat.png"), made["width"], made["height"], made["samples"],
                     made.get("clear", False), quick, made.get("border"))
            continue
        if made.get("rendered"):
            made["rendered"](out, quick)
            continue
        B.render(os.path.join(out, n + ".png"), made["width"], made["height"], made["samples"], made.get("clear", False),
                 quick, made.get("border"))
        if made.get("shimmer"):
            B.render_shimmer(os.path.join(out, n + ".shimmer.png"), made["width"], made["height"], quick)


if __name__ == "__main__":
    main()
