"""The three rooms walked through to board the ark, for the owner to look at (nothing of the game reads them yet).

    blender --background --factory-startup --python tools/boarding_rooms.py -- <out dir> <name,...|all> [--quick N]

writes <out dir>/<name>.png, in this order: `out_ahead`, `out_side`, `out_port` (what the tug's windows show, docked: the
ark's own model from where the tug lies at her airlock), then `tug_bridge`, `tug_lock.<k>` and `ark_lock.<k>`, the hatch
opening from 0 (closed) to STEPS (open). tools/boarding_clip.py puts them on the palette and has the pilot walk them.

The rooms are made as the ark's bridge is (bridge_room.py): the same camera, light and measure (a unit is about 0.75 of a
metre), so that its pilots and its automatons fit them as they are.

Which way the rooms look. The tug lies at the ark's right side, nose to her stern, its own right side to her
(ark_mk2.dock()). Its bridge is seen looking ahead; the way to the hatch is off to the right. The room with the hatch is
seen looking to the right, at the ark, so the pilot comes in at the left and goes in at the back. The ark's room is seen
looking back at the tug: the pilot comes out of its back wall."""
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bridge_room as room  # noqa: E402

R = math.radians
STEPS = 12                # how many pictures the hatches open in
OUT = {}                  # (where the renders are: main())

# ---------------------------------------------------------------------------------------------
# The measures

FRONT = 6.0               # the tug's bridge: the wall its window is in
SIDE = 6.3                # and its two sides
PASSAGE = 1.0             # where the right side ends, and the way aft and to the hatch begins
GLASS = [(-5.1, 1.7), (-5.35, 3.2), (-5.1, 4.55), (-4.5, 5.1), (4.5, 5.1), (5.1, 4.55), (5.35, 3.2), (5.1, 1.7)]
PANE = (-5.6, 5.6, 1.5, 5.3)                      # the picture behind the window (x, x, z, z), a little beyond it
SIDE_PANE = (2.3, 5.3, 1.6, 4.7)                  # and behind the side windows (y, y, z, z)
STOOD = (0.0, -0.5, 2.6)                          # who the view is drawn for
LOCK = dict(y=4.2, x=1.0, w=1.9, h=3.3)           # the tug's hatch, in the back wall of its room
PORT = dict(x=5.0, z=2.95, r=0.62)                # the round port beside it
CHAMBER = 6.3                                     # how deep the tug's airlock goes, and where the ark's hatch closes it
SEAL = 7.5
ARK_WALL = 6.0                                    # the ark's room: the wall her airlock is in
GATE = dict(z=2.2, half=2.2, frame=3.05)          # her hatch: an octagon, its middle's height and half its width; its collar's

# Where the pilot walks (x, y on the floor), for the clip; the floor each may be walked on is all round these.
WALKS = {
    "tug_bridge": [(1.35, 1.6), (3.2, -0.6), (10.2, -0.6)],
    "tug_lock": [(-10.0, 0.6), (LOCK["x"], 0.6), (LOCK["x"], 1.45), (LOCK["x"], 6.6)],   # (clear of the hatch as it swings)
    "ark_lock": [(0.0, 9.4), (0.0, 3.4), (-3.2, 1.6), (room.HATCH["x"], 2.6), (room.HATCH["x"], 3.4)],
}


def glow(name, col, power):
    """A lit thing: no brighter than its colour is, or it would be written as white."""
    import blend as B
    return B.glow(name, col, min(power, 1.05))


def sky(light=0.6, col=("steel", 4)):
    """The dust and the stars for whoever looks out; what it throws into a room, or on a hull, is a plain dim blue (its own
    violet would come out of the palette in patches)."""
    import blend as B
    from blend import pal
    nt = B.world(pal("dust", 2), 1.0, dust=pal("dust", 6), dust2=pal("dust", 10), scale=2.2, stars=3.0, seed=9.0).node_tree
    out = next(n for n in nt.nodes if n.type == "OUTPUT_WORLD")
    seen = next(n for n in nt.nodes if n.type == "BACKGROUND")
    dim = nt.nodes.new("ShaderNodeBackground")
    dim.inputs[0].default_value, dim.inputs[1].default_value = B.lin(pal(*col)), light
    who = nt.nodes.new("ShaderNodeLightPath")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(who.outputs["Is Camera Ray"], mix.inputs[0])
    nt.links.new(dim.outputs[0], mix.inputs[1])
    nt.links.new(seen.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])


# ---------------------------------------------------------------------------------------------
# What the tug's windows show

def outside(which):
    """The ark's model seen from the tug as it lies docked. The room's own right, ahead and up are the model's axes as
    Blender reads it in (her stern lies along +y, and the tug's nose is to her stern)."""
    import bpy
    import blend as B
    import ark_mk2
    from blend import pal
    body = ark_mk2.BODY["body_radius"]
    dock = ark_mk2.dock()["at"]
    metre = (ark_mk2.TUG["ahead"] + ark_mk2.TUG["behind"]) / 43.5
    ahead, up = {"out_port": (13.2, 1.6)}.get(which, (19.5, 6.3))       # the hatch's place on the tug, or the wheelhouse's
    bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "..", "models", "ark.glb"))
    for m in bpy.data.materials:                      # her lamps burn; her plate has its own colour
        for n in m.node_tree.nodes if m.node_tree else ():
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Roughness"].default_value = 0.6
                if n.inputs["Emission Strength"].default_value and max(n.inputs["Emission Color"].default_value[:3]) > 0.1:
                    n.inputs["Emission Strength"].default_value = 0.95
                    n.inputs["Base Color"].default_value = (0, 0, 0, 1)
                    n.inputs["Emission Color"].default_value = B.lin(pal("glow", 27))
    eye = (-dock[0] / body, (-dock[1] + ahead * metre) / body, (dock[2] + up * metre) / body)
    if which == "out_ahead":
        far, (u0, u1, v0, v1), turn = FRONT + 0.35 - STOOD[1], PANE, 0.0
        u0, u1 = u0 - STOOD[0], u1 - STOOD[0]
    elif which == "out_side":
        far, turn = SIDE + 0.35 - STOOD[0], -90.0     # (to the right: what is farther ahead lies to the left)
        u0, u1, v0, v1 = STOOD[1] - SIDE_PANE[1], STOOD[1] - SIDE_PANE[0], SIDE_PANE[2], SIDE_PANE[3]
    else:
        far, turn, (u0, u1, v0, v1) = 0.62, -90.0, (-1.0, 1.0, STOOD[2] - 1.0, STOOD[2] + 1.0)
    v0, v1 = v0 - STOOD[2], v1 - STOOD[2]
    wide = u1 - u0
    cam = B.camera(eye, rot=(R(90), 0, R(turn)), lens=36.0 * far / wide)
    cam.data.sensor_fit, cam.data.clip_start = "HORIZONTAL", 0.0005
    cam.data.shift_x, cam.data.shift_y = (u0 + u1) / 2 / wide, (v0 + v1) / 2 / wide
    # Harbour's sun, from where the game has it: off her stern to her left and below her, so behind her from here.
    a, low = R(137), R(15)
    way = (math.sin(a) * math.cos(low), -math.cos(a) * math.cos(low), -math.sin(low))
    from mathutils import Vector
    B.sun((-Vector(way)).to_track_quat("-Z", "Y").to_euler(), 5.0, pal("glow", 26))
    sky(1.0, ("grey", 8))
    # (what little light her shaded side has: the lamps of the tug lying there)
    B.lamp((eye[0] - 0.01, eye[1] - 0.004, eye[2] + 0.02), 0.022, pal("grey", 15), radius=0.004)
    B.lamp((eye[0] - 0.05, eye[1] + 0.2, eye[2] + 0.12), 0.35, pal("grey", 15), radius=0.03)
    width = 1600
    return dict(width=width, height=int(round(width * (v1 - v0) / wide)), samples=96)


def pane(name, corners):
    """A picture of what lies outside, hung behind a window: its corners from the lower left round by the right."""
    import bpy
    import blend as B
    o = B.poly(corners, [(0, 1, 2, 3)], name=name)
    uv = o.data.uv_layers.new(name="uv")
    for i, c in enumerate(((0, 0), (1, 0), (1, 1), (0, 1))):
        uv.data[i].uv = c
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    picture = nt.nodes.new("ShaderNodeTexImage")
    picture.image = bpy.data.images.load(os.path.join(OUT["dir"], name + ".png"))
    e = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(picture.outputs[0], e.inputs[0])
    nt.links.new(e.outputs[0], nt.nodes.new("ShaderNodeOutputMaterial").inputs[0])
    o.data.materials.append(m)


# ---------------------------------------------------------------------------------------------
# What the tug is made of (the colours of its cockpit: rust paint, gun metal, brass pipe, hazard yellow)

def tug_materials():
    import blend as B
    from blend import pal
    return dict(
        paint=B.mat("t_paint", pal("paint", 8), 0.55, wear=pal("steel", 6), wscale=2.6, wamount=0.62, bump=0.2, bscale=30, grain=0.35),
        rust=B.mat("t_rust", pal("paint", 5), 0.65, wear=pal("steel", 4), wscale=3.0, wamount=0.6, bump=0.2, grain=0.3),
        gun=B.mat("t_gun", pal("steel", 5), 0.5, 0.4, wear=pal("steel", 8), wscale=2.4, wamount=0.68, bump=0.2, bscale=30, grain=0.3),
        gun_low=B.mat("t_gun_low", pal("steel", 3), 0.6, 0.3, bump=0.2, bscale=30, grain=0.3),
        trim=B.mat("t_trim", pal("steel", 9), 0.4, 0.7, grain=0.2),
        floor=B.mat("t_floor", pal("steel", 4), 0.55, 0.4, bump=0.3, bscale=40, wear=pal("paint", 5), wscale=0.9, wamount=0.64, grain=0.35),
        brass=B.mat("t_brass", pal("paint", 11), 0.32, 0.9, wear=pal("paint", 6), wscale=6, wamount=0.62, grain=0.2),
        black=B.mat("t_black", pal("grey", 1), 0.75),
        pad=B.mat("t_pad", pal("steel", 2), 0.9, bump=0.5, bscale=60, wear=pal("paint", 5), wscale=5, wamount=0.66, grain=0.3),
        white=B.mat("t_white", pal("grey", 13), 0.5, wear=pal("steel", 6), wscale=3.5, wamount=0.64, grain=0.25),
        hazard=B.mat("t_hazard", pal("glow", 20), 0.6, wear=pal("steel", 3), wscale=6, wamount=0.62, grain=0.15),
        tank=B.mat("t_tank", pal("ice", 8), 0.4, 0.2, wear=pal("steel", 5), wscale=4, wamount=0.63, grain=0.2),
        screen=B.mat("t_screen", pal("signal", 1), 0.2),
        line=glow("t_line", pal("signal", 9), 1.3),
        red=B.mat("t_red", pal("stop", 3), 0.5, wear=pal("steel", 4), wscale=5, wamount=0.62, grain=0.2),
    )


def hazard(M, x0, x1, y, z, tall, step=0.26, flat=False, deep=0.03):
    """A band of slanted yellow bars on black, upright on a wall at y, or (flat) lying on the floor, `tall` across."""
    import blend as B
    size = (x1 - x0, tall, 0.012) if flat else (x1 - x0, deep, tall)
    B.box(((x0 + x1) / 2, y, z), size, M["black"])
    for i in range(int((x1 - x0) / step)):
        x = x0 + (i + 0.5) * step
        if flat:
            B.box((x, y, z + 0.006), (step * 0.42, tall * 1.02, 0.012), M["hazard"], rot=(0, 0, R(-28)))
        else:
            B.box((x, y - deep * 0.6, z), (step * 0.42, deep * 0.5, tall * 0.98), M["hazard"], rot=(0, R(24), 0))


def bolts(m, points, y, r=0.035):
    import blend as B
    for x, z in points:
        B.cyl((x, y, z), r, 0.03, m, rot=(R(90), 0, 0), verts=8)


def plate(x, y, z, w, h, m, M, deep=0.06):
    """A plate bolted on a wall that faces the eye: its middle, its size."""
    import blend as B
    B.box((x, y, z), (w, deep, h), m, 0.03)
    bolts(M["brass"], [(x + a * (w / 2 - 0.09), z + b * (h / 2 - 0.09)) for a in (-1, 1) for b in (-1, 1)], y - deep / 2 - 0.01)


def dial(x, y, z, r, needle, M):
    import blend as B
    from blend import pal
    B.cyl((x, y, z), r, 0.1, M["brass"], rot=(R(90), 0, 0), verts=32, bevel=0.02)
    B.cyl((x, y - 0.052, z), r * 0.84, 0.02, B.mat("t_face", pal("grey", 13), 0.6, emit=0.3), rot=(R(90), 0, 0), verts=32)
    a = R(needle)
    B.box((x + r * 0.32 * math.sin(a), y - 0.07, z + r * 0.32 * math.cos(a)), (r * 0.09, 0.012, r * 0.75), M["red"], rot=(0, a, 0))


def tug_floor(M, y0=-17.0, y1=10.0):
    """Its deck: small plates of chequer, a stud at each corner."""
    import blend as B
    B.box((0, (y0 + y1) / 2, -0.05), (34, y1 - y0, 0.1), M["floor"])
    for i in range(-10, 11):
        B.box((i * 1.2, (y0 + y1) / 2, 0.003), (0.04, y1 - y0, 0.01), M["black"])
    for k in range(-5, 7):
        B.box((0, k * 1.2, 0.003), (34, 0.04, 0.01), M["black"])
        for i in range(-10, 11):
            B.cyl((i * 1.2 + 0.12, k * 1.2 + 0.12, 0.012), 0.03, 0.02, M["trim"], verts=8)


def roof(m):
    """Overhead, never seen: it keeps the sky's light off the floor."""
    import blend as B
    o = B.box((0, 0, 7.4), (34, 34, 0.2), m)
    o.visible_camera = False


# ---------------------------------------------------------------------------------------------
# 1. The tug's bridge

class Slope:
    """A sloping face: u across, v up along it, out of it `up`."""

    def __init__(self, y, z, lean):
        self.y, self.z, self.a = y, z, R(lean)

    def at(self, u, v, up=0.0):
        s, c = math.sin(self.a), math.cos(self.a)
        return (u, self.y + v * s - up * c, self.z + v * c + up * s)

    def box(self, u, v, w, h, m, up=0.0, thick=0.05, bevel=0.0):
        import blend as B
        return B.box(self.at(u, v, up), (w, thick, h), m, bevel, rot=(-self.a, 0, 0))

    def cyl(self, u, v, r, thick, m, up=0.0, bevel=0.0):
        import blend as B
        return B.cyl(self.at(u, v, up), r, thick, m, rot=(R(90) - self.a, 0, 0), verts=32, bevel=bevel)


def console(M):
    """The console under the window: the cockpit's own, piece for piece from left to right (pictures/cockpit.png)."""
    import blend as B
    from blend import pal
    F = Slope(3.85, 0.98, 52)
    high, wide = 1.5, 4.75

    def u(px):
        return (px - 480) / 480.0 * wide

    def v(py):
        return (535 - py) / 190.0 * high

    def part(x, y, w, h, m, up, thick=0.05, bevel=0.0):
        return F.box(u(x + w / 2), v(y + h / 2), w / 480.0 * wide, h / 190.0 * high, m, up, thick, bevel)

    def framed(x, y, w, h):
        part(x - 3, y - 3, w + 6, h + 6, M["line"], 0.075, 0.03)
        part(x, y, w, h, M["screen"], 0.095, 0.03)
    B.box((0, 4.6, 0.5), (2 * wide - 0.3, 1.2, 1.0), M["gun_low"], 0.05)
    B.box((0, 4.45, 0.07), (2 * wide, 1.3, 0.14), M["black"], 0.03)
    for i in range(-4, 5):
        plate(i * 1.02, 3.98, 0.52, 0.92, 0.62, M["paint"] if i % 3 == 0 else M["gun"], M)
    F.box(0, high / 2, 2 * wide + 0.2, high + 0.1, M["gun"], 0.0, 0.14, 0.03)
    F.box(0, high + 0.02, 2 * wide + 0.3, 0.12, M["pad"], 0.06, 0.2, 0.05)
    framed(150, 353, 660, 20)                                                # the message's strip
    for x, n in ((20, 2), (880, 2)):                                         # the bars at each end
        part(x - 6, 372, 72, 140, M["gun_low"], 0.09, 0.06, 0.02)
        for i in range(n):
            part(x + i * 32, 380, 26, 122, M["screen"], 0.125, 0.02)
    for i in range(13):
        part(882, 494 - i * 9, 22, 6, glow("t_power", pal("stop", 5), 1.6), 0.14, 0.02)
    for i in range(9):
        part(22, 494 - i * 9, 22, 6, glow("t_fuel", pal("glow", 17), 1.5), 0.14, 0.02)
    for i in range(6):
        part(54, 494 - i * 9, 22, 6, glow("t_ice", pal("signal", 9), 1.0), 0.14, 0.02)
    for x in (98, 765):                                                      # the two rust-painted boards
        part(x, 382, 97, 146, M["paint"], 0.09, 0.07, 0.02)
    for x, y, r in ((144, 418, 0.33), (122, 500, 0.19), (166, 500, 0.19)):
        F.cyl(u(x), v(y), r, 0.09, M["brass"], 0.13, 0.015)
        F.cyl(u(x), v(y), r * 0.85, 0.02, M["screen"], 0.185)
        F.box(u(x) + r * 0.2, v(y) + r * 0.25, 0.03, r * 0.8, glow("t_needle", pal("glow", 24), 2.0), 0.2, 0.01)
    for y, h in ((396, 44), (450, 28), (504, 18)):
        part(778, y, 76, h, M["screen"], 0.135, 0.03)
    for i in range(6):
        part(784 + i * 11, 414 + (i * 7) % 13, 7, 22 - (i * 7) % 13, glow("t_go", pal("go", 5), 1.2), 0.155, 0.01)
    part(782, 508, 58, 9, glow("t_hull", pal("go", 5), 1.4), 0.155, 0.01)
    for k, col in enumerate((pal("ice", 14), pal("glow", 24), pal("stop", 1), pal("ice", 14))):
        F.cyl(u(792 + k * 17), v(388), 0.045, 0.05, glow("t_lamp%d" % k, col, 2.2), 0.14)
    framed(199, 399, 202, 120)                                               # the display and the radar
    framed(559, 399, 202, 120)
    ring = glow("t_ring", pal("signal", 7), 1.1)
    for r in (0.18, 0.34, 0.5):
        o = B.torus(F.at(u(660), v(459), 0.115), r, 0.007, ring, rot=(R(90) - F.a, 0, 0))
        o.scale = (1.5, 0.86, 1)
    F.box(u(660), v(459), 1.7, 0.012, ring, 0.115, 0.01)
    F.box(u(660), v(459), 0.012, 0.86, ring, 0.115, 0.01)
    part(690, 425, 60, 12, glow("t_ark", pal("glow", 24), 1.6), 0.12, 0.01)     # the ark, close on the right
    for i, w in enumerate((120, 88, 150, 60, 104)):                          # the display: a list
        part(212, 410 + i * 20, w, 7, glow("t_words", pal("signal", 11 if i else 14), 1.0), 0.115, 0.01)
        part(376, 410 + i * 20, 12, 7, glow("t_words2", pal("glow", 22), 1.0), 0.115, 0.01)
    part(412, 392, 136, 140, M["gun"], 0.1, 0.08, 0.03)                      # between them: lamps, keys, switches
    for i in range(5):
        F.cyl(u(432 + i * 24), v(407), 0.045, 0.05, glow("t_warn%d" % i, pal("stop", 5) if i == 4 else pal("stop", 1), 2.0 if i == 4 else 0.6), 0.16)
        for k in range(4):
            part(424 + i * 23, 420 + k * 11, 19, 8, M["trim"], 0.15, 0.03, 0.005)
    for i in range(6):
        F.box(u(428 + i * 21), v(478), 0.035, 0.12, M["trim"], 0.18, 0.07, 0.01)
    part(420, 492, 120, 20, M["screen"], 0.145, 0.03)
    part(424, 498, 74, 7, glow("t_words3", pal("glow", 20), 1.1), 0.165, 0.01)
    B.lamp((0, 3.0, 2.6), 26, pal("signal", 12), radius=0.5)


def chair(x, y, turn, M):
    """The pilot's seat, swung round as it was left."""
    import blend as B
    c, s = math.cos(turn), math.sin(turn)

    def put(u, v, z, size, m, bevel=0.0, tip=0.0):
        B.box((x + u * c - v * s, y + u * s + v * c, z), size, m, bevel, rot=(tip, 0, turn))
    B.cyl((x, y, 0.05), 0.46, 0.1, M["gun_low"], verts=32, bevel=0.02)
    B.cyl((x, y, 0.36), 0.1, 0.6, M["trim"], verts=20)
    put(0, 0, 0.66, (0.86, 0.86, 0.1), M["gun"], 0.03)
    put(0, 0, 0.8, (0.78, 0.8, 0.2), M["pad"], 0.08)
    put(0, -0.42, 1.36, (0.82, 0.12, 1.16), M["paint"], 0.06, R(-8))
    put(0, -0.34, 1.36, (0.7, 0.14, 1.06), M["pad"], 0.07, R(-8))
    put(0, -0.5, 2.08, (0.48, 0.18, 0.3), M["pad"], 0.07, R(-8))
    for e in (-1, 1):
        put(e * 0.48, 0.02, 1.08, (0.12, 0.66, 0.09), M["pad"], 0.03)
        put(e * 0.48, -0.2, 0.86, (0.06, 0.08, 0.4), M["trim"], 0.01)
        put(e * 0.2, -0.5, 1.4, (0.09, 0.03, 0.9), M["black"], 0.01, R(-8))
        put(e * 0.48, 0.34, 1.22, (0.08, 0.08, 0.22), M["black"], 0.03)


def side_wall(s, near, M):
    """A side of the wheelhouse from the window's wall to `near`, glazed over a coaming as the tug's model is."""
    import blend as B
    x = s * (SIDE + 0.15)
    y0, y1, z0, z1 = 2.6, 5.0, 1.75, 4.55
    mid, long = (near + FRONT) / 2, FRONT - near
    B.box((x, mid, z0 / 2), (0.3, long, z0), M["gun"], 0.02)
    B.box((x, mid, (z1 + 7.4) / 2), (0.3, long, 7.4 - z1), M["gun"], 0.02)
    B.box((x, (y1 + FRONT) / 2, (z0 + z1) / 2), (0.3, FRONT - y1, z1 - z0), M["gun"])
    B.box((x, (near + y0) / 2, (z0 + z1) / 2), (0.3, y0 - near, z1 - z0), M["gun"])
    inner = s * (SIDE - 0.02)
    for y, z, dy, dz in (((y0 + y1) / 2, z0, y1 - y0 + 0.4, 0.2), ((y0 + y1) / 2, z1, y1 - y0 + 0.4, 0.2),
                         (y0, (z0 + z1) / 2, 0.2, z1 - z0), (y1, (z0 + z1) / 2, 0.2, z1 - z0)):
        B.box((inner, y, z), (0.16, dy, dz), M["paint"], 0.03)
    B.box((inner, mid, 0.14), (0.1, long, 0.28), M["black"], 0.02)
    B.tube([(inner - s * 0.12, near + 0.1, 1.35), (inner - s * 0.12, mid, 1.35), (inner - s * 0.12, FRONT - 0.2, 1.35)], 0.05, M["brass"])
    for y in (near + 0.5, (near + FRONT) / 2, FRONT - 0.7):
        B.box((inner - s * 0.08, y, 1.35), (0.2, 0.12, 0.2), M["trim"], 0.02)


def tug_bridge():
    import blend as B
    import cockpit_art as C
    from blend import pal
    M = tug_materials()
    tug_floor(M)
    # the window: the cockpit's, a rust-painted reveal in a gun-metal wall, a brass pipe round it
    def loop(points, y):
        return [(x, y, z) for x, z in points]
    big = [(-6.6, 0.0), (-6.6, 3.2), (-6.6, 7.6), (-4.5, 7.6), (4.5, 7.6), (6.6, 7.6), (6.6, 3.2), (6.6, 0.0)]
    grown = [(x * 1.055, z + (0.25 if z > 4 else -0.02)) for x, z in GLASS]
    C.ring(loop(big, FRONT), loop(grown, FRONT), loop(grown, FRONT + 0.3), loop(big, FRONT + 0.3), M["gun"], 0.02)
    C.ring(loop(grown, FRONT - 0.1), loop(GLASS, FRONT + 0.05), loop(GLASS, FRONT + 0.4), loop(grown, FRONT + 0.4), M["paint"], 0.02)
    B.box((0, FRONT + 0.8, 3.7), (13.1, 0.1, 7.6), M["black"])
    B.box((0, FRONT - 0.04, 0.85), (12.4, 0.2, 1.7), M["gun_low"], 0.03)
    B.box((0, FRONT - 0.2, 1.66), (11.0, 0.5, 0.12), M["trim"], 0.03)
    y = FRONT + 0.36
    pane("out_ahead", [(PANE[0], y, PANE[2]), (PANE[1], y, PANE[2]), (PANE[1], y, PANE[3]), (PANE[0], y, PANE[3])])
    B.tube([(-5.85, FRONT - 0.14, 1.7), (-5.95, FRONT - 0.14, 3.2), (-5.85, FRONT - 0.14, 5.0), (-5.0, FRONT - 0.14, 5.58), (-3.0, FRONT - 0.14, 5.6),
            (-1.1, FRONT - 0.14, 5.6)], 0.055, M["brass"])
    B.tube([(5.85, FRONT - 0.14, 1.7), (5.95, FRONT - 0.14, 3.2), (5.85, FRONT - 0.14, 5.0), (5.0, FRONT - 0.14, 5.58), (3.0, FRONT - 0.14, 5.6),
            (1.1, FRONT - 0.14, 5.6)], 0.055, M["brass"])
    for s in (-1, 1):
        for z in (2.2, 3.9):
            B.box((s * 5.9, FRONT - 0.12, z), (0.3, 0.14, 0.12), M["trim"], 0.02)
        for x in (4.2, 2.4):
            B.box((s * x, FRONT - 0.12, 5.6), (0.12, 0.14, 0.3), M["trim"], 0.02)
        for i in range(6):                            # the hazard marks each side of the window
            B.box((s * 5.42, FRONT - 0.14, 2.0 + i * 0.17), (0.17, 0.04, 0.085), M["hazard"] if i % 2 == 0 else M["black"], rot=(0, R(24 * s), 0))
        plate(s * 5.95, FRONT - 0.06, 5.35, 0.42, 0.42, M["paint"], M)
        for i in range(9):
            B.box((s * (1.75 + i * 0.13), FRONT - 0.03, 5.92), (0.06, 0.06, 0.16), M["black"])
    B.box((0, FRONT - 0.2, 5.55), (2.1, 0.4, 0.34), M["gun"], 0.05)          # the lamp over the window
    for i in range(7):
        B.box((-0.75 + i * 0.25, FRONT - 0.42, 5.52), (0.21, 0.04, 0.2), glow("t_tube", pal("grey", 15), 2.6), 0.01)
    B.lamp((0, FRONT - 1.0, 5.3), 90, pal("grey", 15), radius=0.5)
    side_wall(-1, -9.0, M)
    side_wall(1, PASSAGE, M)
    x = SIDE + 0.4
    a, b, z0, z1 = SIDE_PANE
    pane("out_side", [(x, b, z0), (x, a, z0), (x, a, z1), (x, b, z1)])
    console(M)
    chair(0.15, 2.55, R(-38), M)
    # the way out to the right: the side ends in a post, and the passage's own wall runs on behind it
    B.box((SIDE + 0.15, PASSAGE - 0.05, 3.7), (0.55, 0.4, 7.4), M["trim"], 0.06)
    B.box((SIDE + 3.6, PASSAGE + 0.1, 3.7), (6.4, 0.3, 7.4), M["gun"], 0.03)
    B.box((SIDE + 3.6, PASSAGE - 0.1, 0.16), (6.4, 0.1, 0.32), M["black"], 0.02)
    for i in range(12):
        B.box((SIDE - 0.12, PASSAGE - 0.29, 0.5 + i * 0.2), (0.12, 0.03, 0.1), M["hazard"] if i % 2 == 0 else M["black"], rot=(0, R(24), 0))
    plate(SIDE + 1.35, PASSAGE - 0.12, 1.2, 1.3, 1.3, M["paint"], M)
    B.box((SIDE + 1.3, PASSAGE - 0.14, 3.0), (1.15, 0.12, 0.5), M["gun_low"], 0.04)       # the sign: this way to the hatch
    go = glow("t_sign", pal("go", 6), 2.6)
    B.box((SIDE + 1.2, PASSAGE - 0.22, 3.0), (0.56, 0.03, 0.08), go)
    for e in (-1, 1):
        B.box((SIDE + 1.47, PASSAGE - 0.22, 3.0 + e * 0.085), (0.3, 0.03, 0.08), go, rot=(0, R(e * 42), 0))
    B.lamp((SIDE + 1.3, PASSAGE - 0.9, 3.0), 9, pal("go", 6), radius=0.2)
    B.lamp((SIDE + 2.0, PASSAGE - 2.0, 4.4), 90, pal("grey", 15), radius=0.4)
    for i, r in enumerate((0.09, 0.06)):
        B.tube([(SIDE + 0.5, PASSAGE - 0.16, 4.2 + i * 0.25), (SIDE + 3, PASSAGE - 0.16, 4.2 + i * 0.25), (SIDE + 6, PASSAGE - 0.16, 4.2 + i * 0.25)], r, M["brass" if i else "trim"])
    B.box((SIDE - 0.0, -1.8, 0.02), (0.1, 5.2, 0.04), M["trim"], 0.01)
    for i in range(10):
        B.box((SIDE - 0.16, 0.45 - i * 0.5, 0.03), (0.34, 0.2, 0.012), M["hazard"], rot=(0, 0, R(28)))
    # along the left side: the lockers, and what is kept on them
    for i in range(3):
        y = 1.35 - i * 1.25
        B.box((-SIDE + 0.45, y, 0.72), (0.86, 1.18, 1.44), M["gun"], 0.04)
        B.box((-SIDE + 0.9, y, 0.72), (0.06, 1.0, 1.2), (M["paint"], M["gun_low"], M["paint"])[i], 0.03)
        B.box((-SIDE + 0.95, y - 0.34, 0.8), (0.05, 0.07, 0.3), M["brass"], 0.01)
    B.box((-SIDE + 0.45, 0.1, 1.48), (0.94, 3.8, 0.08), M["trim"], 0.02)
    B.torus((-SIDE + 0.45, 0.9, 1.6), 0.3, 0.07, M["pad"])                   # a coil of line, a tin mug, a lamp, a crate
    B.torus((-SIDE + 0.45, 0.9, 1.7), 0.28, 0.07, M["pad"])
    B.cyl((-SIDE + 0.6, 0.12, 1.62), 0.09, 0.2, M["white"], verts=20)
    B.torus((-SIDE + 0.72, 0.12, 1.62), 0.055, 0.014, M["white"], rot=(R(90), 0, 0))
    B.cyl((-SIDE + 0.45, -0.55, 1.59), 0.17, 0.14, M["gun_low"], verts=20, bevel=0.03)
    B.cyl((-SIDE + 0.45, -0.55, 1.78), 0.11, 0.26, glow("t_hand_lamp", pal("glow", 27), 1.0), verts=20)
    B.cyl((-SIDE + 0.45, -0.55, 1.95), 0.17, 0.09, M["gun_low"], verts=20, bevel=0.03)
    B.torus((-SIDE + 0.45, -0.55, 2.02), 0.13, 0.02, M["trim"], rot=(R(90), 0, R(60)))
    room._crate(-5.05, -3.3, 0, 1.25, 0.95, 0.85, M["paint"], dict(M, line=M["hazard"]), turn=R(12))
    for i, (y, r) in enumerate(((1.0, 0.2), (0.35, 0.2), (-0.3, 0.2))):      # three bottles of air on the wall over them
        B.cyl((-SIDE + 0.24, y, 2.75), r, 1.15, M["tank"], verts=24, bevel=0.07)
        B.cyl((-SIDE + 0.24, y, 3.4), 0.07, 0.2, M["brass"], verts=12)
    for z in (2.4, 3.05):
        B.box((-SIDE + 0.26, 0.35, z), (0.46, 1.9, 0.08), M["black"], 0.02)
    # a hatch in the deck, shut: down to the engine room
    x, y = 3.6, -2.75
    B.box((x, y, 0.02), (1.7, 1.35, 0.05), M["trim"], 0.02)
    B.box((x, y, 0.045), (1.46, 1.12, 0.04), M["paint"], 0.02)
    for s in (-1, 1):
        B.box((x + s * 0.45, y + 0.5, 0.075), (0.24, 0.14, 0.05), M["brass"], 0.01)
    B.torus((x, y - 0.32, 0.075), 0.12, 0.022, M["trim"])
    B.lamp((-3.8, 0.4, 4.4), 110, pal("grey", 15), radius=0.4)
    B.lamp((2.6, 1.0, 5.2), 110, pal("grey", 15), radius=0.6)
    roof(M["gun"])
    sky()
    room.light()
    B.camera(room.EYE, rot=(R(90 - room.DOWN), 0, 0), lens=room.LENS)
    return dict(width=room.WIDTH, height=room.HEIGHT, samples=128)


# ---------------------------------------------------------------------------------------------
# The ark's hatch: used by the ark's own room, and seen shut at the end of the tug's airlock

def eight(half, z):
    r = half / math.cos(math.pi / 8)
    return [(r * math.cos(R(22.5 + 45 * k)), z + r * math.sin(R(22.5 + 45 * k))) for k in range(8)]


def leaves(y, way, slid, M, z=None, half=None):
    """The four leaves of her hatch, shut (slid 0) or drawn back into the wall (1). They face -y (way 1) or +y."""
    import blend as B
    import cockpit_art as C
    z, half = GATE["z"] if z is None else z, GATE["half"] if half is None else half
    corners = eight(half + 0.05, 0.0)
    for k in range(4):
        # (a leaf: the middle, the end of one seam, the hatch's corners between, the end of the next)
        ends = [(0.012, 0.012), (half + 0.05, 0.012), corners[0], corners[1], (0.012, half + 0.05)]
        c, s = math.cos(R(90 * k)), math.sin(R(90 * k))
        d = slid * (half + 0.35)
        dx, dz = d * math.cos(R(45 + 90 * k)), d * math.sin(R(45 + 90 * k))
        flat = [(p[0] * c - p[1] * s + dx, z + p[0] * s + p[1] * c + dz) for p in ends]
        C.mesh([(x, y, h) for x, h in flat] + [(x, y + 0.22 * way, h) for x, h in flat],
               [tuple(range(5)), tuple(range(9, 4, -1))] + [(i, (i + 1) % 5, (i + 1) % 5 + 5, i + 5) for i in range(5)], M["leaf"], 0.02)
        for r0, r1 in ((0.32, 0.4), (0.62, 0.7)):     # its ribs, and the bolt that holds it by the middle
            a, b = R(45 + 90 * k - 24), R(45 + 90 * k + 24)
            pts = [(half * rr * math.cos(t) + dx, z + half * rr * math.sin(t) + dz) for rr, t in ((r0, a), (r1, a), (r1, b), (r0, b))]
            C.mesh([(x, y - 0.05 * way, h) for x, h in pts] + [(x, y + 0.02 * way, h) for x, h in pts],
                   [(0, 1, 2, 3), (7, 6, 5, 4)] + [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)], M["wall_low"], 0.01)
        t = R(45 + 90 * k)
        B.cyl((half * 0.17 * math.cos(t) + dx, y - 0.05 * way, z + half * 0.17 * math.sin(t) + dz), 0.13, 0.12, M["brass"], rot=(R(90), 0, 0), verts=20)


def collar(y, way, M, lit=True, z=None, k=1.0):
    """The eight-sided dark frame about her hatch with a lamp along each side of it, as her model has it."""
    import blend as B
    import cockpit_art as C
    from blend import pal
    z = GATE["z"] if z is None else z
    outer, inner = eight(GATE["frame"] * k, z), eight(GATE["half"] * k, z)
    C.ring([(x, y - 0.22 * way, h) for x, h in outer], [(x, y - 0.22 * way, h) for x, h in inner],
           [(x, y + 0.15 * way, h) for x, h in inner], [(x, y + 0.15 * way, h) for x, h in outer], M["collar"], 0.03)
    lamp = glow("dock_lamp", pal("glow", 27), 2.6)
    r = (GATE["frame"] + GATE["half"]) / 2 * k
    for i in range(8):
        a = R(45 * i)
        x, h = r * math.cos(a), z + r * math.sin(a)
        if h < 0.05:
            continue
        B.box((x, y - 0.24 * way, h), (0.2 * k, 0.06, 1.2 * k), lamp, 0.02, rot=(0, -a, 0))
        if lit:
            B.lamp((x, y - 0.8 * way, h), 14, pal("glow", 28), radius=0.25)


def ark_materials():
    import blend as B
    from blend import pal
    M = room._materials()
    M["leaf"] = B.mat("a_leaf", pal("steel", 8), 0.5, 0.45, bump=0.2, bscale=20, wear=pal("steel", 5), wscale=2.0, wamount=0.6, grain=0.3)
    M["collar"] = B.mat("a_collar", pal("warden", 2), 0.55, 0.4, bump=0.2, bscale=24, grain=0.3)
    return M


# ---------------------------------------------------------------------------------------------
# 2. The tug's airlock room

def tug_lock(k=0):
    """`k` of STEPS: the hatch's wheel turns, then it swings into the room, to its left."""
    import blend as B
    import cockpit_art as C
    from blend import pal
    M = tug_materials()
    share = k / STEPS
    turned, swung = min(1.0, share / 0.25), max(0.0, (share - 0.25) / 0.75)
    swung = swung * swung * (3 - 2 * swung)
    tug_floor(M)
    y, x, w, h = LOCK["y"], LOCK["x"], LOCK["w"], LOCK["h"]
    top = 7.6
    # the wall, open where the hatch is and where the port is
    left, right = -14.0, 14.0
    B.box(((left + x - w / 2) / 2, y + 0.2, top / 2), (x - w / 2 - left, 0.4, top), M["gun"])
    p = PORT
    cut = 2 * p["r"]
    for x0, x1, z0, z1 in ((x + w / 2, p["x"] - cut / 2, 0, top), (p["x"] + cut / 2, right, 0, top),
                           (p["x"] - cut / 2, p["x"] + cut / 2, 0, p["z"] - cut / 2), (p["x"] - cut / 2, p["x"] + cut / 2, p["z"] + cut / 2, top),
                           (x - w / 2, x + w / 2, h, top)):
        B.box(((x0 + x1) / 2, y + 0.2, (z0 + z1) / 2), (x1 - x0, 0.4, z1 - z0), M["gun"])
    B.box((0, y - 0.05, 0.17), (28, 0.12, 0.34), M["black"], 0.02)
    B.box((x, y - 0.06, 0.17), (w + 0.4, 0.2, 0.36), M["gun_low"], 0.02)
    # rust-painted sheathing to the height of a man, and seams above
    for x0, x1 in ((-9.6, -6.75), (-6.6, -4.35), (-4.2, -1.85), (-1.7, x - w / 2 - 0.5), (x + w / 2 + 0.5, 3.9), (6.2, 9.4)):
        B.box(((x0 + x1) / 2, y - 0.03, 1.32), (x1 - x0, 0.1, 1.9), M["paint"], 0.03)
        bolts(M["brass"], [(x0 + 0.1, 0.48), (x1 - 0.1, 0.48), (x0 + 0.1, 2.16), (x1 - 0.1, 2.16)], y - 0.09)
    B.box((p["x"], y - 0.03, 1.02), (2.0, 0.1, 1.3), M["paint"], 0.03)
    B.box(((left + x - w / 2 - 0.4) / 2, y - 0.08, 2.36), (x - w / 2 - 0.4 - left, 0.1, 0.12), M["trim"], 0.02)
    B.box(((right + x + w / 2 + 0.4) / 2 + 2.6, y - 0.08, 4.0), (right - x - w / 2 - 0.4, 0.1, 0.1), M["trim"], 0.02)
    for i in range(-6, 7):
        B.box((i * 2.25 + 0.4, y - 0.02, 5.4), (0.1, 0.08, 4.0), M["gun_low"], 0.02)
    # the hatch's frame, the hazard lintel over it (as over the crew's lock on the tug's model), its lamp
    for s in (-1, 1):
        B.box((x + s * (w / 2 + 0.16), y - 0.1, h / 2 + 0.05), (0.34, 0.34, h + 0.3), M["trim"], 0.06)
    B.box((x, y - 0.1, h + 0.15), (w + 0.66, 0.34, 0.32), M["trim"], 0.06)
    hazard(M, x - w / 2 - 0.35, x + w / 2 + 0.35, y - 0.16, h + 0.5, 0.3, step=0.26, deep=0.12)
    lamp = pal("go", 5) if k else pal("stop", 5)
    B.box((x, y - 0.1, h + 0.92), (0.86, 0.26, 0.3), M["black"], 0.05)
    B.box((x, y - 0.24, h + 0.92), (0.62, 0.06, 0.14), glow("lock_lamp", lamp, 4.0), 0.02)
    B.lamp((x, y - 0.9, h + 0.9), 34, lamp, radius=0.15)
    # the hatch
    import bpy
    from mathutils import Matrix, Vector
    before = set(bpy.data.objects)
    face = y - 0.08
    B.box((x, face, h / 2 + 0.04), (w - 0.06, 0.2, h - 0.1), M["white"], 0.1)
    if not k:
        B.box((x, y + 0.45, h / 2), (w + 0.4, 0.04, h + 0.4), M["black"])     # (shut, no light shows round it)
    B.box((x, face - 0.11, h / 2 + 0.04), (w - 0.42, 0.06, h - 0.5), M["gun"], 0.08)
    B.box((x, face + 0.12, h / 2 + 0.04), (w - 0.4, 0.06, h - 0.5), M["gun_low"], 0.06)
    for z in (0.62, h - 0.6):
        B.box((x, face - 0.17, z), (w - 0.3, 0.1, 0.16), M["trim"], 0.03)
    centre = Vector((x, face - 0.36, 1.72))
    wheel = set(bpy.data.objects)
    B.torus(centre, 0.4, 0.05, M["hazard"], rot=(R(90), 0, 0))
    for a in range(0, 180, 60):
        B.box(centre, (0.78, 0.045, 0.055), M["hazard"], 0.01, rot=(0, R(a + 15), 0))
    wheel = set(bpy.data.objects) - wheel
    B.cyl((x, face - 0.25, 1.72), 0.1, 0.34, M["trim"], rot=(R(90), 0, 0), verts=20)
    B.cyl((x, face - 0.13, h - 0.98), 0.2, 0.06, M["brass"], rot=(R(90), 0, 0), verts=28)
    B.cyl((x, face - 0.15, h - 0.98), 0.155, 0.06, glow("lock_eye", pal("glow", 24 if k else 14), 0.8), rot=(R(90), 0, 0), verts=28)
    door = set(bpy.data.objects) - before
    turn = Matrix.Translation(centre) @ Matrix.Rotation(R(-150 * turned), 4, "Y") @ Matrix.Translation(-centre)
    hinge = Vector((x - w / 2 - 0.02, y - 0.24, 0))
    swing = Matrix.Translation(hinge) @ Matrix.Rotation(R(-118 * swung), 4, "Z") @ Matrix.Translation(-hinge)
    bpy.context.view_layer.update()
    for o in door:
        o.matrix_world = swing @ (turn if o in wheel else Matrix()) @ o.matrix_world
    for z in (0.7, h - 0.7):
        B.cyl((hinge[0], hinge[1] - 0.05, z), 0.085, 0.4, M["brass"], verts=16)
        B.box((x + w / 2 + 0.05, y - 0.3, z), (0.3, 0.12, 0.13), M["brass"], 0.03)
    # beyond it: the airlock, small and lit, then the seal the tug holds the ark by, then her own hatch, shut
    wide = 2.7
    for s in (-1, 1):
        B.box((x + s * (wide / 2 + 0.15), (y + 0.4 + CHAMBER) / 2, 2.3), (0.3, CHAMBER - y - 0.4, 4.6), M["paint"], 0.02)
        for i in range(3):
            B.box((x + s * (wide / 2 - 0.03), y + 0.75 + i * 0.6, 2.3), (0.14, 0.14, 4.6), M["trim"], 0.02)
        B.tube([(x + s * (wide / 2 - 0.12), y + 0.5, 1.4), (x + s * (wide / 2 - 0.12), y + 1.2, 1.4), (x + s * (wide / 2 - 0.12), CHAMBER, 1.4)], 0.045, M["hazard"])
        B.box((x + s * (wide / 2 + 0.5), CHAMBER, 2.3), (1.0, 0.3, 4.6), M["gun"], 0.03)
    for i in range(9):                                # its floor is a grating
        B.box((x, y + 0.5 + i * 0.22, 0.02), (wide, 0.1, 0.05), M["trim"], 0.01)
    for i in range(3):                                # the seal: hoops, and the dark rubber between
        yy = CHAMBER + 0.25 + i * 0.4
        B.torus((x, yy, 1.5), 1.72, 0.09, M["trim"], rot=(R(90), 0, 0))
        B.torus((x, yy + 0.2, 1.5), 1.84, 0.13, M["pad"], rot=(R(90), 0, 0))
    B.box((x, (CHAMBER + SEAL) / 2, 0.0), (2.3, SEAL - CHAMBER + 0.2, 0.06), M["gun_low"])
    A = ark_materials()
    before = set(bpy.data.objects)
    collar(SEAL, 1, A, lit=False)
    leaves(SEAL + 0.05, 1, 0.0, A)
    bpy.context.view_layer.update()
    for o in set(bpy.data.objects) - before:          # (her hatch stands where the tug lies, not in the room's middle)
        o.matrix_world = Matrix.Translation((x, 0, 0)) @ o.matrix_world
    B.box((x, SEAL - 0.35, 0.06), (1.5, 0.16, 0.05), glow("dock_lamp3", pal("glow", 27), 2.4), 0.01)   # the lamp at its foot
    # (shut in there with the hatch closed: nothing of these gets out)
    B.lamp((x, y + 1.3, 3.4), 110, pal("grey", 15), radius=0.3)
    B.lamp((x, SEAL - 0.75, 2.5), 80, pal("grey", 15), radius=0.3)
    B.box((x, y + 2.3, 4.7), (6, 5, 0.1), M["black"])
    # beside the hatch: the airlock's board, a gauge, a lever, two lamps
    bx = x - w / 2 - 1.75
    B.box((bx, y - 0.14, 2.05), (0.9, 0.16, 1.35), M["gun_low"], 0.05)
    dial(bx, y - 0.26, 2.42, 0.25, 40 if k else -70, M)
    for i in range(3):
        on = i == 2 if k else i == 0
        B.box((bx - 0.24 + i * 0.24, y - 0.25, 1.98), (0.14, 0.06, 0.14), glow("lock_b%d" % i, pal(*(("stop", 5), ("glow", 20), ("go", 5))[i]), 3.0 if on else 0.12), 0.01)
    B.box((bx, y - 0.24, 1.62), (0.5, 0.05, 0.14), M["black"])
    B.cyl((bx + (0.12 if k else -0.12), y - 0.36, 1.62), 0.05, 0.26, M["red"], rot=(R(90), 0, 0), verts=16, bevel=0.01)
    # the round port, and the ark through it
    pane("out_port", [(p["x"] - 0.8, y + 0.42, p["z"] - 0.8), (p["x"] + 0.8, y + 0.42, p["z"] - 0.8), (p["x"] + 0.8, y + 0.42, p["z"] + 0.8), (p["x"] - 0.8, y + 0.42, p["z"] + 0.8)])
    round_, square = [], []
    for i in range(32):
        a = R(i * 360 / 32 + 45)
        c, s = math.cos(a), math.sin(a)
        n = max(abs(c), abs(s))
        round_.append((p["x"] + p["r"] * 0.86 * c, p["z"] + p["r"] * 0.86 * s))
        square.append((p["x"] + (p["r"] + 0.12) * c / n, p["z"] + (p["r"] + 0.12) * s / n))
    C.ring([(a, y - 0.06, b) for a, b in square], [(a, y - 0.06, b) for a, b in round_], [(a, y + 0.3, b) for a, b in round_],
           [(a, y + 0.1, b) for a, b in square], M["gun_low"])
    B.torus((p["x"], y - 0.08, p["z"]), p["r"] * 0.95, 0.09, M["brass"], rot=(R(90), 0, 0))
    bolts(M["trim"], [(p["x"] + p["r"] * 0.95 * math.cos(R(a)), p["z"] + p["r"] * 0.95 * math.sin(R(a))) for a in range(0, 360, 45)], y - 0.18, 0.04)
    # under it a bench with lockers in it, and gear laid down
    B.box((p["x"] + 0.2, y - 0.55, 0.42), (3.4, 0.8, 0.72), M["gun_low"], 0.03)
    for i in range(3):
        plate(p["x"] - 0.9 + i * 1.1, y - 0.96, 0.44, 0.96, 0.52, M["gun"], M)
    B.box((p["x"] + 0.2, y - 0.55, 0.84), (3.5, 0.88, 0.14), M["pad"], 0.05)
    B.torus((p["x"] + 1.25, y - 0.55, 0.98), 0.28, 0.07, M["hazard"])
    B.torus((p["x"] + 1.25, y - 0.55, 1.08), 0.26, 0.07, M["hazard"])
    # left of the hatch: hooks with a spare suit's empty helmet and its tethers, then the air bottles in their rack
    for i in range(4):
        cx = -8.1 + i * 0.62
        B.cyl((cx, y - 0.42, 0.95), 0.25, 1.6, M["tank"], verts=28, bevel=0.1)
        B.cyl((cx, y - 0.42, 1.84), 0.08, 0.22, M["brass"], verts=14)
        B.box((cx, y - 0.42, 1.98), (0.26, 0.06, 0.06), M["red"], 0.01)
    for z in (0.5, 1.4):
        B.box((-7.17, y - 0.42, z), (2.6, 0.6, 0.09), M["black"], 0.02)
    B.box((-7.17, y - 0.42, 0.07), (2.7, 0.7, 0.14), M["gun_low"], 0.03)
    B.box((-3.75, y - 0.2, 3.0), (2.5, 0.36, 0.1), M["trim"], 0.02)
    B.ball((-4.45, y - 0.3, 3.36), 0.33, M["white"], segs=32)
    B.ball((-4.45, y - 0.44, 3.36), 0.27, M["screen"], scale=(1, 0.9, 0.75), segs=32)
    B.torus((-4.45, y - 0.3, 3.09), 0.24, 0.05, M["trim"])
    B.box((-3.45, y - 0.24, 3.22), (0.62, 0.34, 0.32), M["red"], 0.05)
    for i in range(3):
        cx = -4.5 + i * 0.75
        B.box((cx, y - 0.16, 2.7), (0.08, 0.2, 0.08), M["brass"], 0.01)
        B.torus((cx, y - 0.24, 2.2), 0.24, 0.045, (M["pad"], M["hazard"], M["pad"])[i], rot=(R(90), 0, 0)).scale = (1, 1.75, 1)
        B.torus((cx + 0.05, y - 0.3, 2.14), 0.22, 0.045, (M["pad"], M["hazard"], M["pad"])[i], rot=(R(90), 0, 0)).scale = (1, 1.75, 1)
    # overhead: the pipes that run the length of the tug
    for i, (r, m, z) in enumerate(((0.13, "brass", 4.75), (0.08, "trim", 5.05), (0.08, "brass", 5.28))):
        B.tube([(-14, y - 0.24, z), (-5, y - 0.24, z), (5, y - 0.24, z), (14, y - 0.24, z)], r, M[m])
    for cx in (-6.4, -2.9, 3.4, 6.9):
        B.box((cx, y - 0.24, 5.0), (0.16, 0.36, 0.86), M["gun_low"], 0.03)
    for cx in (-5.6, 5.2):                            # and two lamps in cages
        B.box((cx, y - 0.24, 4.3), (0.9, 0.24, 0.24), M["gun_low"], 0.05)
        B.box((cx, y - 0.4, 4.27), (0.74, 0.1, 0.13), glow("t_cage", pal("glow", 28), 2.4), 0.03)
        B.lamp((cx, y - 1.1, 4.2), 95, pal("grey", 15), radius=0.35)
    # the deck: the marks before the hatch, a drain; the way in at the left, a crate and a tool box at the right
    hazard(M, x - 1.3, x + 1.3, y - 0.95, 0.014, 0.42, step=0.3, flat=True)
    B.box((-3.2, -0.9, 0.012), (1.5, 0.8, 0.02), M["black"], 0.01)
    for i in range(9):
        B.box((-3.84 + i * 0.16, -0.9, 0.025), (0.06, 0.74, 0.02), M["trim"])
    room._crate(6.9, 0.9, 0, 1.5, 1.15, 0.95, M["paint"], dict(M, line=M["hazard"]), turn=R(-5))
    B.box((6.9, 0.85, 1.12), (0.95, 0.42, 0.32), M["red"], 0.05, rot=(0, 0, R(9)))
    B.tube([(6.55, 0.8, 1.26), (6.65, 0.82, 1.45), (7.15, 0.9, 1.45), (7.25, 0.92, 1.26)], 0.025, M["trim"])
    roof(M["gun"])
    sky()
    room.light()
    B.camera(room.EYE, rot=(R(90 - room.DOWN), 0, 0), lens=room.LENS)
    return dict(width=room.WIDTH, height=room.HEIGHT, samples=128)


# ---------------------------------------------------------------------------------------------
# 3. The ark's side

def open_hand(x, y, z, k, m):
    """Her badge, painted on the wall: an open hand."""
    import blend as B
    B.cyl((x, y, z), 0.42 * k, 0.02, m, rot=(R(90), 0, 0), verts=32)
    B.box((x, y, z + 0.16 * k), (0.8 * k, 0.02, 0.36 * k), m, 0.004)
    for u, long, lean in ((-0.31, 0.62, -9), (-0.105, 0.78, -3), (0.105, 0.74, 3), (0.31, 0.56, 10)):
        a = R(lean)
        mid = (u * k + math.sin(a) * long * k / 2, 0.3 * k + math.cos(a) * long * k / 2)
        B.box((x + mid[0], y, z + mid[1]), (0.165 * k, 0.02, long * k), m, rot=(0, a, 0))
        B.cyl((x + u * k + math.sin(a) * long * k, y, z + 0.3 * k + math.cos(a) * long * k), 0.0825 * k, 0.02, m, rot=(R(90), 0, 0), verts=20)
    a = R(-52)
    B.box((x - 0.52 * k, y, z + 0.1 * k), (0.18 * k, 0.02, 0.6 * k), m, rot=(0, a, 0))
    B.cyl((x - 0.75 * k, y, z + 0.28 * k), 0.09 * k, 0.02, m, rot=(R(90), 0, 0), verts=20)


def ark_lock(k=0):
    """`k` of STEPS: the four leaves draw back into the wall."""
    import blend as B
    import cockpit_art as C
    from blend import pal
    M = ark_materials()
    slid = k / STEPS
    slid = slid * slid * (3 - 2 * slid)
    y = ARK_WALL
    B.box((0, -4, -0.05), (30, 26, 0.1), M["floor"])
    for i in range(-10, 11):                          # the bridge's deck
        B.box((i * 1.5, -4, 0.003), (0.045, 26, 0.01), M["dark"])
        for n in range(11):
            if i == -10:
                B.box((0, -6.5 + n * 1.5, 0.003), (30, 0.045, 0.01), M["dark"])
            B.cyl((i * 1.5 + 0.14, -6.5 + n * 1.5 + 0.14, 0.012), 0.035, 0.02, M["trim"], verts=10)
    # the wall with her hatch in it
    inner = eight(GATE["half"] + 0.06, GATE["z"])
    outer = [(6.4, 3.4), (3.0, 7.6), (-3.0, 7.6), (-6.4, 3.4), (-6.4, -0.6), (-3.0, -0.6), (3.0, -0.6), (6.4, -0.6)]
    C.ring([(a, y, b) for a, b in outer], [(a, y, b) for a, b in inner], [(a, y + 0.1, b) for a, b in inner], [(a, y + 0.1, b) for a, b in outer], M["wall"])
    for s in (-1, 1):
        B.poly([(s * 3.0, y, 7.6), (s * 6.4, y, 3.4), (s * 6.4, y, 7.6)], [(0, 1, 2)], M["wall"])
    collar(y, 1, M)
    leaves(y + 0.16, 1, slid, M)
    if not k:
        B.box((0, y + 0.5, GATE["z"]), (4.6, 0.04, 4.6), M["black"])           # (shut, no light shows at the seams)
    for s in (-1, 1):                                 # the panel of two lamps each side of it
        B.box((s * 4.55, y - 0.06, GATE["z"] + 0.2), (1.0, 0.14, 1.24), M["collar"], 0.04)
        for e in (-1, 1):
            B.box((s * 4.55, y - 0.15, GATE["z"] + 0.2 + e * 0.25), (0.68, 0.05, 0.2), glow("dock_lamp2", pal("glow", 27), 2.4), 0.02)
        B.lamp((s * 4.55, y - 0.9, GATE["z"] + 0.2), 16, pal("glow", 28), radius=0.25)
        B.box((s * 4.75, y - 0.12, 0.2), (3.4, 0.14, 0.4), M["dark"], 0.03)
        B.box((s * 5.6, y - 0.1, 3.8), (0.34, 0.4, 7.6), M["trim"], 0.05)
        for n in range(6):
            B.cyl((s * 5.6, y - 0.32, 0.9 + n * 0.8), 0.045, 0.04, M["brass"], rot=(R(90), 0, 0), verts=10)
    B.box((0, y - 0.3, 0.02), (2.0, 0.9, 0.05), M["collar"], 0.02)            # its sill, and the lamp of the collar's foot in it
    B.box((0, y - 0.45, 0.05), (1.3, 0.2, 0.03), glow("dock_lamp3", pal("glow", 27), 2.2), 0.01)
    # beyond it: the seal, and the tug's hatch at its end, standing open on its lit airlock
    T = tug_materials()
    far = 9.6
    for i in range(6):
        yy = y + 0.75 + i * 0.52
        B.torus((0, yy, 1.75), 2.0, 0.09, T["trim"], rot=(R(90), 0, 0))
        B.torus((0, yy + 0.26, 1.75), 2.16, 0.16, T["pad"], rot=(R(90), 0, 0))
    B.box((0, (y + far) / 2 + 0.2, 0.0), (2.1, far - y, 0.06), T["gun_low"])
    for i in range(10):
        B.box((0, y + 0.5 + i * 0.36, 0.035), (1.9, 0.12, 0.03), T["trim"], 0.01)
    w, h = LOCK["w"] / 2 + 0.05, 2.75
    for s in (-1, 1):
        B.box((s * (w + 1.0), far, 2.5), (2.0, 0.2, 5.0), T["paint"], 0.02)
        B.box((s * (w + 0.1), far - 0.12, h / 2), (0.22, 0.2, h), T["trim"], 0.03)
        B.box((s * 1.5, far + 1.4, 2.0), (0.2, 2.6, 4.0), T["paint"])
    B.box((0, far, 4.0), (2 * w, 0.2, 5.0 - h), T["paint"])
    hazard(T, -w - 0.2, w + 0.2, far - 0.14, h + 0.18, 0.26, step=0.24)
    B.box((0, far + 1.3, 0.0), (3.4, 2.8, 0.08), T["gun_low"])
    B.box((0, far + 2.3, 2.0), (3.4, 0.2, 4.0), T["gun"], 0.02)      # its inner hatch, shut behind the pilot
    B.box((0, far + 2.14, 1.55), (1.7, 0.16, 2.9), T["white"], 0.08)
    B.box((0, far + 2.04, 1.55), (1.32, 0.06, 2.5), T["gun"], 0.06)
    B.torus((0, far + 1.86, 1.5), 0.38, 0.05, T["hazard"], rot=(R(90), 0, 0))
    for a in range(0, 180, 60):
        B.box((0, far + 1.86, 1.5), (0.74, 0.045, 0.055), T["hazard"], 0.01, rot=(0, R(a + 15), 0))
    B.lamp((0, far + 1.2, 2.9), 80, pal("grey", 15), radius=0.3)
    B.lamp((0, 8.2, 3.2), 80, pal("grey", 15), radius=0.3)
    B.box((0, 8.6, 4.9), (6, 4.6, 0.1), M["black"])
    # the bulkheads each side, as on the bridge: at the left the hatch to it, at the right the panel the fitter works at
    for s in (-1, 1):
        B.box((s * (room.BULKHEAD_IN + 3.0), room.BULKHEAD + 0.05, 3.6), (6.0, 0.4, 7.6), M["wall"], 0.04)
        B.box((s * (room.BULKHEAD_IN + 3.0), room.BULKHEAD - 0.17, 0.2), (6.0, 0.1, 0.4), M["dark"], 0.03)
        B.box((s * (room.BULKHEAD_IN + 0.12), room.BULKHEAD - 0.1, 3.6), (0.24, 0.5, 7.6), M["trim"], 0.05)
        B.box((s * (room.BULKHEAD_IN + 0.1), 5.1, 3.6), (0.3, 2.2, 7.6), M["wall"])
        B.box((s * 12.5, -3, 3.6), (0.4, 15, 7.6), M["wall"])
    room._hatch(M)
    room._panel(M)
    # the painted way from the one hatch to the other
    pts = [(0.0, 5.0), (0.0, 1.5), (-3.2, 1.5), (room.HATCH["x"], 2.5), (room.HATCH["x"], 3.2)]
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        B.box(((x0 + x1) / 2, (y0 + y1) / 2, 0.004), (math.hypot(x1 - x0, y1 - y0) + 0.05, 0.07, 0.012), M["line"], rot=(0, 0, math.atan2(y1 - y0, x1 - x0)))
    white = B.mat("a_badge", pal("grey", 11), 0.8, wear=pal("warden", 5), wscale=3.0, wamount=0.56, grain=0.3)
    open_hand(7.55, room.BULKHEAD - 0.17, 4.4, 0.86, white)
    # cargo for below, and the low cases the porter works between; a pot of what the greenhouses grow
    rust = B.mat("crate_rust", pal("paint", 7), 0.6, 0.2, wear=pal("steel", 5), wscale=4.0, wamount=0.58, bump=0.2, grain=0.3)
    blue = B.mat("crate_blue", pal("warden", 7), 0.6, 0.2, wear=pal("steel", 5), wscale=4.0, wamount=0.58, bump=0.2, grain=0.3)
    room._crate(-6.4, -1.9, 0, 1.6, 1.2, 1.0, blue, M, turn=R(4))
    room._crate(-6.3, -1.85, 1.0, 1.1, 0.9, 0.66, rust, M, turn=R(-6))
    room._crate(6.9, -2.6, 0, 1.4, 1.1, 0.95, rust, M, turn=R(-4))
    room._crate(4.55, 4.6, 0, 1.5, 0.9, 0.85, blue, M)
    for (x, yy), body in zip(BINS, (rust, blue)):
        room._crate(x, yy, 0, room.BIN["w"], room.BIN["d"], room.BIN["h"], body, M, strap=False)
    B.box((-4.5, 5.35, 0.5), (1.7, 0.6, 0.14), M["seat"], 0.04)               # a bench nobody sits on
    for s in (-1, 1):
        B.box((-4.5 + s * 0.62, 5.35, 0.22), (0.12, 0.5, 0.44), M["trim"], 0.02)
    saved = room.PLANTER, room.POTS
    room.PLANTER, room.POTS = dict(x=5.75, y=2.95, r=0.34), ()
    plant(M)
    room.PLANTER, room.POTS = saved
    # lamps overhead on the wall: one burns, one is dead
    for s in (-1, 1):
        B.box((s * 4.55, y - 0.2, 4.9), (1.2, 0.3, 0.26), M["dark"], 0.05)
        B.box((s * 4.55, y - 0.38, 4.88), (1.0, 0.06, 0.14), glow("a_wall%d" % s, pal("glow", 26), 2.4) if s > 0 else M["black"], 0.02)
    B.lamp((4.55, y - 1.2, 4.7), 70, pal("glow", 26), radius=0.3)
    roof(M["wall"])
    sky()
    room.light()
    B.camera(room.EYE, rot=(R(90 - room.DOWN), 0, 0), lens=room.LENS)
    return dict(width=room.WIDTH, height=room.HEIGHT, samples=128)


BINS = ((3.35, 1.0), (6.6, 1.75))                 # where the porter fetches a part from and sets it down
FITTER = room.FITTER
PORTER = [(BINS[0][0] - 0.65, BINS[0][1]), (BINS[1][0] - 0.65, BINS[1][1])]


def plant(M):
    """One pot of the bridge's plants (bridge_room._plants makes every one of its own at once)."""
    import random
    import blend as B
    from blend import pal
    x, y, r = room.PLANTER["x"], room.PLANTER["y"], room.PLANTER["r"]
    leaf = B.mat("harbour_leaf", pal("go", 3), 0.6, wear=pal("orrow", 9), wscale=6.0, wamount=0.52, grain=0.2)
    pale = B.mat("harbour_pale", pal("sesh", 9), 0.6, wear=pal("go", 4), wscale=7.0, wamount=0.5, grain=0.2)
    tin = B.mat("coolant_tin", pal("steel", 9), 0.45, 0.6, wear=pal("paint", 7), wscale=4.0, wamount=0.55, grain=0.25)
    B.cyl((x, y, 0.3), r, 0.6, tin, verts=32, bevel=0.02)
    B.cyl((x, y, 0.31), r + 0.008, 0.18, M["line"], verts=32)
    rnd = random.Random(8)
    for ring, (count, lean, long, wide, m) in enumerate(((7, 1.0, 0.62, 0.2, leaf), (6, 0.6, 0.82, 0.19, leaf), (4, 0.24, 1.0, 0.15, pale))):
        for i in range(count):
            room._leaf((x, y, 0.6), i * 2 * math.pi / count + ring * 0.5 + rnd.uniform(-.15, .15), lean, long * rnd.uniform(.88, 1.1), wide, m)


def main():
    import blend as B
    import bpy
    import rooms
    args = sys.argv[sys.argv.index("--") + 1:]
    quick = int(args[args.index("--quick") + 1]) if "--quick" in args else 1
    OUT["dir"] = os.path.abspath(args[0])
    names = ["out_ahead", "out_side", "out_port", "tug_bridge"] + ["%s.%d" % (n, k) for n in ("tug_lock", "ark_lock") for k in range(STEPS + 1)]
    if args[1] != "all":
        names = args[1].split(",")
    for name in names:
        what, _, k = name.partition(".")
        B.reset(seed=sum(what.encode()))
        rooms.use_gpu()
        bpy.context.scene.cycles.samples = 64
        made = outside(what) if what.startswith("out_") else tug_bridge() if what == "tug_bridge" else globals()[what](int(k or 0))
        B.render(os.path.join(OUT["dir"], name + ".png"), made["width"], made["height"], made["samples"], False, quick if not what.startswith("out_") else 1)
        print("made", name, flush=True)


if __name__ == "__main__":
    main()
