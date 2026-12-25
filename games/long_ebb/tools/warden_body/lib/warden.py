"""The Warden of the Patient Hand, built in code for Blender: the ark's old steward at its chart desk.

views.py calls `build(frame)` after the bridge is built, so the figure is lit by the bridge's own
lamps; rooms.py renders each frame as warden.<frame>.png, pictures.py packs them (it reads FRAMES
and COLUMNS from here) and speaker_sprites.py keeps the frames of LOOP whose jaw is shut, which it
plays both while it speaks and while it is silent: the Warden's mouth is kept shut (it reads LOOP,
TICKS and the poses' jaws). That
is why Blender's modules are only asked for inside the functions that build.

The steward is a machine the first crew built to keep the ark, wearing what the last captain left
it: the cap, and a watch mantle over a buttoned coat. Its face is an enamel mask, cracked across
the brow and mended with brass; the jaw is a puppet's, and drops when it speaks. One arm still has
its sleeve; the other is bare rods and a cable. A lamp at the mantle's clasp rises and falls as it
breathes. Each frame is a pose (POSES); the loop strings them into a long turn of standing,
speaking, counting three on its fingers, bowing its head, looking to the window, bending to the
keys, offering its open hands, and a hand laid on the lamp. The poses with the jaw open are rendered
but not played: on the translator the jaw stays shut.
"""
import math

# What a pose may set; anything a pose does not name is as here.
REST = dict(
    breath=0.0,      # 0 breathed out, 1 breathed in
    lean=0.0,        # the body bent forward at the waist, radians
    sway=0.0,        # the body turned about its upright, radians
    yaw=0.0,         # the head turned (positive: to the picture's right)
    pitch=0.0,       # the head bowed (positive: down)
    roll=0.0,        # the head tilted to its shoulder
    jaw=0.0,         # 0 shut, 1 as wide as it opens
    purse=0.0,       # 0 the mouth its full width, 1 the shutters slid in: the narrow mouth of "oo" and "w"
    lids=0.18,       # 0 wide, 1 shut
    brow=0.0,        # the lids' slant: positive grave (inner ends up), negative stern
    eyes=1.0,        # how bright the eyes burn
    lamp=1.0,        # how bright the clasp's lamp burns
    right="desk",    # the bare arm (at the picture's left): desk, half, three, keys, offer
    left="desk",     # the sleeved arm: desk, keys, offer, heart
    keys=0,          # which of the desk's keys are lit
)

POSES = [
    dict(),                                                                             # 0 standing, breathed out
    dict(breath=0.5, lamp=1.25),                                                        # 1
    dict(breath=1.0, lamp=1.5, keys=1),                                                 # 2 breathed in
    dict(breath=0.5, lids=1.0, eyes=0.0, lamp=1.25),                                    # 3 a blink
    dict(jaw=0.45, breath=0.5, keys=1),                                                 # 4 speaking
    dict(jaw=1.0, pitch=0.05, breath=0.3, roll=-0.03),                                  # 5
    dict(jaw=0.6, roll=0.05, yaw=0.08, breath=0.8, keys=2),                             # 6
    dict(right="half", jaw=0.5, yaw=-0.12, breath=0.6, keys=2),                         # 7 the hand comes up
    dict(right="three", jaw=1.0, yaw=-0.16, roll=-0.05, breath=0.8, keys=2),            # 8 three things
    dict(right="three", yaw=-0.1, roll=-0.03, breath=0.4, lids=0.3, keys=3),            # 9
    dict(pitch=0.3, lids=0.62, brow=0.5, eyes=0.5, lamp=0.5, breath=0.1, keys=3),       # 10 grave: the head bowed
    dict(pitch=0.24, jaw=0.5, lids=0.5, brow=0.5, eyes=0.6, lamp=0.55, breath=0.3,
         keys=3),                                                                       # 11 grave, speaking
    dict(yaw=-0.62, pitch=-0.04, sway=-0.12, lids=0.35, brow=0.4, eyes=0.7, lamp=0.6,
         breath=0.5, keys=4),                                                           # 12 looking to the window
    dict(lean=0.2, pitch=0.16, jaw=0.9, right="keys", left="keys", brow=-0.5, lids=0.1,
         eyes=1.3, breath=0.7, keys=5),                                                 # 13 hurried: at the keys
    dict(lean=0.16, pitch=0.3, jaw=0.25, right="keys", left="desk", brow=-0.5, lids=0.3,
         yaw=-0.14, eyes=1.3, breath=0.3, keys=6),                                      # 14
    dict(right="offer", left="offer", pitch=-0.08, jaw=0.6, lids=0.05, eyes=1.2,
         lamp=1.4, breath=0.9, keys=7),                                                 # 15 the hand-over
    dict(left="heart", pitch=-0.14, roll=0.1, yaw=0.06, lids=0.42, brow=0.25, eyes=1.1,
         lamp=2.2, breath=1.0, keys=7),                                                 # 16 relieved
    dict(left="heart", pitch=-0.08, roll=0.06, jaw=0.5, lids=0.3, brow=0.25, eyes=1.1,
         lamp=1.9, breath=0.6, keys=0),                                                 # 17 relieved, speaking
]
FRAMES = len(POSES)
COLUMNS = 6     # how many frames lie side by side in sprites/warden.png
TICKS = 10      # steps of the talk's scene each entry of the loop is shown for (about 1.1 s)


def _loop():
    breathe = [0, 0, 0, 1, 1, 2, 2, 2, 1, 1]
    blink = [0, 0, 1, 3, 2, 2, 2, 1, 1, 0]
    speak = [4, 5, 6, 4, 0, 5, 4, 6, 5, 4, 1]
    out = breathe + blink
    out += speak + [2, 2, 1]                                              # the briefing
    out += [7, 8, 8, 9, 8, 9, 9, 8, 9, 9, 7] + speak[:6] + [1, 0]         # three things, each from one people
    out += breathe[:5] + [3, 2, 1]
    out += [10, 10, 10, 10, 11, 10, 11, 11, 10, 10, 10, 10]               # what it costs
    out += [12] * 12 + [1, 3, 1, 0]                                       # the dust beyond the window
    out += [14, 13, 14, 13, 13, 14, 13, 14, 14, 13, 14] + [4, 5, 0]       # the days run out
    out += breathe + blink[:6]
    out += [15, 15, 15, 5, 15, 15, 4, 15, 15, 15]                         # all three, on my deck
    out += [1, 16, 16, 16, 16, 17, 16, 17, 17, 16, 16, 16, 16, 16, 1]     # I did not think I would see it
    out += breathe + [0, 0]
    return out


LOOP = _loop()


def _g(x, s):
    return math.exp(-(x / s) ** 2)


def _step(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def _mouth(u):
    """The height of the mouth's line across the face: the corners hang."""
    return -0.42 - 0.035 * (u / 0.3) ** 2


FACE = None                         # one of owl.KINDS: an owl-like face in place of the first


def _owl():
    import owl
    if owl.MADE != (FACE, owl.SHAPE):
        owl.use(FACE)
    return owl


def _relief(u, v):
    """How far the mask stands out of an egg at a place of the face (u across, v up, each -1 to
    1): brow, the eyes' hollows, nose, cheekbones, lips and chin."""
    au = abs(u)
    d = 0.026 * _g(v - 0.33, 0.10) * _g(au - 0.34, 0.3)
    d -= 0.045 * _g(v - 0.08, 0.14) * _g(au - 0.40, 0.21)
    t = max(0.0, min(1.0, (0.32 - v) / 0.48))
    window = _step(-0.27, -0.17, v) * (1 - _step(0.3, 0.42, v))
    d += (0.034 + 0.12 * t ** 1.4) * _g(u, 0.075 + 0.085 * t) * window
    d += 0.04 * _g(v + 0.02, 0.17) * _g(au - 0.56, 0.2)
    d -= 0.03 * _g(v + 0.25, 0.14) * _g(au - 0.42, 0.14)
    m = v - _mouth(u)
    d += 0.03 * _g(m - 0.035, 0.06) * _g(u, 0.26)
    d += 0.026 * _g(m + 0.045, 0.05) * _g(u, 0.2)
    d -= 0.03 * _g(m, 0.016) * _g(u, 0.27)
    d -= 0.014 * _g(m + 0.15, 0.05) * _g(u, 0.2)
    d += 0.04 * _g(v + 0.76, 0.13) * _g(u, 0.24)
    return d


def face_point(u, v, rise=0.0):
    """A place of the mask in the head's own space (the head's pivot is the top of the neck; it
    looks along -y)."""
    if FACE:
        return _owl().face_point(u, v, rise)
    phi, psi = u * 1.5, v * 1.25
    wide = 0.265 * (1 - 0.3 * max(0.0, -v) ** 1.6 - 0.06 * max(0.0, v) ** 2)
    d = _relief(u, v) + rise
    cp = math.cos(psi)
    return (wide * math.sin(phi) * cp * (1 + d / 0.265), 0.03 - (0.3 + d) * math.cos(phi) * cp,
            0.37 + (0.4 + 0.3 * d) * math.sin(psi))


EYE = (0.41, 0.055, 0.180, 0.155)     # where an eye's opening is in the mask (u, v) and its half sizes


def _in_eye(u, v):
    if FACE:
        return _owl().in_eye(u, v)
    return ((abs(u) - EYE[0]) / EYE[2]) ** 2 + ((v - EYE[1]) / EYE[3]) ** 2 < 1.0


# The jaw: a piece of its own below the mouth, that turns about two pins before the ears.
MOUTH = 0.27                    # half the mouth's width across the face (u)
PIN_U, PIN_V = 0.86, -0.1       # where a pin stands in the mask
PIN = (-0.035, 0.31)            # the pins' axis in the head's own space (y, z)
OPEN = 0.36                     # how far the jaw turns when wide open, radians
GAP = 0.013                     # the seam's width (v)


def _seam(u):
    """The height of the seam between mask and jaw: the mouth's line, then from the mouth's corner a
    curve along the cheek and up to the pin."""
    if FACE:
        return _owl().seam(u)
    au = abs(u)
    if au <= MOUTH:
        return _mouth(u)
    t = min(1.0, (au - MOUTH) / (PIN_U - MOUTH))
    # (a cubic: it leaves the corner a little downward, runs low along the jowl and rises steeply to the pin)
    p0, p1, p2, p3 = _mouth(MOUTH), _mouth(MOUTH) - 0.075, -0.59, PIN_V
    return p0 * (1 - t) ** 3 + 3 * p1 * t * (1 - t) ** 2 + 3 * p2 * t * t * (1 - t) + p3 * t ** 3


def _foot(u):
    """The height of the mask's lower edge."""
    if FACE:
        return _owl().foot(u)
    return -0.04 - 0.99 * math.sqrt(max(0.0, 1 - (u / 0.93) ** 2))


def jaw_point(u, v, rise=0.0):
    """A place of the jaw when shut: the mask's surface, with a rolled lip, a set chin and a groove
    that follows the seam along the cheek."""
    if FACE:                                                     # (no lip and no chin: one smooth plate, its edge a little rolled)
        return face_point(u, v, rise + 0.006 * _g(_seam(u) - v - 0.05, 0.035))
    au, below = abs(u), _seam(u) - v
    rise += 0.012 * _g(below - 0.04, 0.028) * (1 - _step(0.16, 0.3, au))
    rise -= 0.006 * _g(below - 0.085, 0.014) * _step(0.3, 0.42, au) * (1 - _step(0.7, 0.8, au))
    rise += 0.016 * (1 - _step(0.13, 0.25, au)) * _step(-0.92, -0.84, v) * (1 - _step(-0.72, -0.62, v))
    return face_point(u, v, rise)


def _in_mask(u, v):
    return (u / 0.93) ** 2 + ((v + 0.04) / 0.99) ** 2 < 1.0


def _lid_line(u, lids, brow):
    """The height of a lid's edge across its eye."""
    inner = (EYE[0] - abs(u)) / EYE[2]   # 1 at the nose's side, -1 at the temple's
    return EYE[1] + EYE[3] * (1.05 - 2.1 * lids) + 0.045 * brow * inner


# ---------------------------------------------------------------------------------------------
# Everything below is run by Blender.


def build(frame):
    """Builds the Warden and its desk in pose `frame` (a number of POSES, or a pose) in the scene Blender has open."""
    import bpy
    from mathutils import Matrix, Vector

    import blend as B
    from blend import pal

    pose = dict(REST)
    pose.update(frame if isinstance(frame, dict) else POSES[frame])
    # The figure is made in a space of its own and then set in the bridge's, a little larger.
    size, shift = 1.15, Vector((0.0, -0.02, -0.75))
    start = set(bpy.data.objects)

    def own(p):
        """A place of the bridge, in the figure's own space."""
        return (Vector(p) - shift) / size

    # ---- materials
    def cloth(name, col, worn, weave=70.0, amount=0.6):
        m = B.mat(name, col, 0.92, bump=0.55, bscale=weave, wear=worn, wscale=5.5, wamount=amount, grain=0.35)
        b = [n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"][0]
        if "Sheen Weight" in b.inputs:
            b.inputs["Sheen Weight"].default_value = 0.12
            b.inputs["Sheen Roughness"].default_value = 0.6
        return m

    def enamel(name, col, stain, crack):
        """Glazed white, crazed with fine dark lines and stained in patches."""
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        b = nt.nodes.new("ShaderNodeBsdfPrincipled")
        nt.links.new(b.outputs[0], out.inputs[0])
        b.inputs["Roughness"].default_value = 0.22
        if "Coat Weight" in b.inputs:
            b.inputs["Coat Weight"].default_value = 0.35
            b.inputs["Coat Roughness"].default_value = 0.08
        co = nt.nodes.new("ShaderNodeTexCoord")
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = 4.5
        n.inputs["Detail"].default_value = 5.0
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
        r = nt.nodes.new("ShaderNodeValToRGB")
        r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = 0.42, B.lin(col)
        r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = 0.74, B.lin(stain)
        nt.links.new(n.outputs[0], r.inputs[0])
        v = nt.nodes.new("ShaderNodeTexVoronoi")
        v.feature = "DISTANCE_TO_EDGE"
        v.inputs["Scale"].default_value = 24.0
        nt.links.new(co.outputs["Object"], v.inputs["Vector"])
        cr = nt.nodes.new("ShaderNodeValToRGB")
        cr.color_ramp.elements[0].position, cr.color_ramp.elements[0].color = 0.0, (1, 1, 1, 1)
        cr.color_ramp.elements[1].position, cr.color_ramp.elements[1].color = 0.028, (0, 0, 0, 1)
        nt.links.new(v.outputs["Distance"], cr.inputs[0])
        mx = nt.nodes.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        nt.links.new(cr.outputs[0], mx.inputs[0])
        nt.links.new(r.outputs[0], mx.inputs[6])
        mx.inputs[7].default_value = B.lin(crack)
        nt.links.new(mx.outputs[2], b.inputs["Base Color"])
        return m

    coat = cloth("coat", pal("steel", 6), pal("steel", 8), 60.0, 0.6)
    mantle_m = cloth("mantle", pal("warden", 2), pal("warden", 4), 48.0, 0.66)
    lining = cloth("lining", pal("orrow", 5), pal("orrow", 3), 90.0)
    cap_m = cloth("cap", pal("warden", 2), pal("warden", 5), 80.0, 0.66)
    mask_m = enamel("enamel", pal("vellid", 14), pal("paint", 13), pal("paint", 8))
    lid_m = enamel("lid", pal("vellid", 11), pal("paint", 10), pal("paint", 3))
    if FACE and _owl().COLOUR:
        bpy.data.materials.remove(mask_m)
        mask_m = lid_m = _owl().glaze("enamel")
    throat = B.mat("throat", (5, 5, 7), 0.95)
    brass = B.mat("wbrass", pal("paint", 11), 0.36, 1.0, bump=0.12, bscale=50, wear=pal("paint", 5), wscale=7,
                  wamount=0.6, grain=0.25)
    gold = B.mat("wgold", pal("glow", 26), 0.3, 1.0)
    steel = B.mat("wsteel", pal("steel", 10), 0.38, 0.9, bump=0.15, bscale=45, wear=pal("steel", 5), wscale=8,
                  wamount=0.6, grain=0.3)
    iron = B.mat("wiron", pal("grey", 3), 0.5, 0.8, bump=0.2, bscale=40, grain=0.3)
    rubber = B.mat("wrubber", pal("grey", 2), 0.85, bump=0.3, bscale=60)
    patent = B.mat("patent", pal("grey", 1), 0.16, 0.0, wear=pal("grey", 4), wscale=9, wamount=0.66)
    desk_m = B.mat("wdesk", pal("steel", 7), 0.5, 0.55, bump=0.22, bscale=24, wear=pal("steel", 3), wscale=4.0,
                   wamount=0.6, grain=0.35)
    desk_dark = B.mat("wdeskdark", pal("steel", 3), 0.6, 0.5, bump=0.2, bscale=30, grain=0.3)
    board_m = B.mat("wboard", pal("grey", 2), 0.42, 0.3, bump=0.1, bscale=60, grain=0.2)

    # ---- small makers
    def seg(a, b, r1, r2=None, m=None, verts=20):
        """A round bar, or a cone, from one place to another."""
        a, b = Vector(a), Vector(b)
        d = b - a
        o = B.cyl((a + b) / 2, r1, d.length, m, verts=verts, r2=r2 if r2 is not None and r2 != r1 else None)
        o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
        return o

    def turned(o, x, y, z, at):
        """Stands an object made about the origin on three axes at a place."""
        mw = Matrix((x, y, z)).transposed().to_4x4()
        mw.translation = at
        o.matrix_world = mw
        return o

    def loft(rings, m, closed=True, solid=0.0, level=1, name="loft"):
        """A skin over rings of as many points each; smooth, optionally thickened."""
        n = len(rings[0])
        pts = [p for ring in rings for p in ring]
        faces = []
        for i in range(len(rings) - 1):
            for j in range(n if closed else n - 1):
                k = (j + 1) % n
                faces.append((i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j))
        o = B.poly(pts, faces, m, solid=solid, name=name, smooth=True)
        if level:
            s = o.modifiers.new("smooth", "SUBSURF")
            s.levels = s.render_levels = level
        return o

    # ---- the body's bend: everything above the waist goes through here
    waist = Vector((0.0, 0.12, 0.95))
    bend = Matrix.Rotation(-pose["lean"], 4, "X") @ Matrix.Rotation(pose["sway"], 4, "Z")
    breath = pose["breath"]

    def body(p):
        return waist + bend @ (Vector(p) - waist)

    KEYS = ((0.6, 0.6, 0.37, 0.12), (1.2, 0.6, 0.38, 0.12), (1.72, 0.66, 0.41, 0.1), (2.02, 0.72, 0.385, 0.1),
            (2.2, 0.66, 0.33, 0.11), (2.3, 0.4, 0.27, 0.12), (2.37, 0.17, 0.17, 0.12))

    def girth(z):
        """The coat's half width, half depth and middle at a height."""
        for (z0, a0, b0, c0), (z1, a1, b1, c1) in zip(KEYS, KEYS[1:]):
            if z <= z1 or z1 == KEYS[-1][0]:
                t = _step(z0, z1, z)
                return a0 + (a1 - a0) * t, b0 + (b1 - b0) * t, c0 + (c1 - c0) * t
        return KEYS[-1][1:]

    def on_coat(theta, z, off=0.0):
        """A place on the coat: theta round it (-90 degrees is the front), z up, `off` out of it."""
        a, b, c = girth(z)
        swell = 1.0 + 0.035 * breath * _g(z - 1.85, 0.4)
        rise = 0.018 * breath * _step(1.5, 2.2, z)
        return body(((a + off) * math.cos(theta), c + (b * swell + off) * math.sin(theta), z + rise))

    front = -math.pi / 2

    # ---- the coat, its buttons and the placket they sit on
    zs = [0.6 + i * (2.37 - 0.6) / 22 for i in range(23)]
    loft([[on_coat(front + 2 * math.pi * j / 40, z) for j in range(40)] for z in zs], coat, name="coat")
    edge = math.radians(13)
    loft([[on_coat(front - edge + 2 * edge * j / 6, z, 0.012) for j in range(7)] for z in zs[:19]], coat, closed=False,
         solid=0.02, name="placket")
    for i in range(5):
        z = 1.2 + i * 0.185
        at = on_coat(front + math.radians(3), z, 0.03)
        o = B.ball(at, 0.042, brass, scale=(1, 0.45, 1))
        o.rotation_euler = (-pose["lean"], 0, pose["sway"])
        B.torus(at, 0.044, 0.008, iron, rot=(math.pi / 2 - pose["lean"], 0, pose["sway"]))
    # a patch, sewn on beside the placket
    patch = [[on_coat(front + math.radians(34 + 5 * j), 1.32 + 0.07 * i, 0.012) for j in range(4)] for i in range(4)]
    loft(patch, lining, closed=False, solid=0.012, level=0, name="patch")

    # ---- the mantle: a short cape over both shoulders, open in an upturned V under its clasp
    def on_mantle(theta, t, off=0.0):
        """t 0 at the neck, 1 at the hem."""
        z = 2.34 - 0.7 * t ** 1.25
        a = 0.3 + 0.62 * _step(-0.1, 0.42, t) + 0.05 * t
        b = 0.27 + 0.2 * _step(-0.1, 0.5, t) + 0.05 * t
        fold = t ** 0.9 * (0.075 * math.sin(theta * 11 + 0.6) + 0.035 * math.sin(theta * 23 + 2.0))
        hang = 0.06 * t * math.sin(theta * 11 + 2.2)
        k = 1.0 + fold + off
        return body((a * k * math.cos(theta), 0.12 + b * k * math.sin(theta) * (1.0 + 0.03 * breath),
                     z + hang * t + 0.022 * breath))

    rings = []
    for i in range(13):
        t = i / 12
        gap = math.radians(5 + 24 * t ** 1.3)
        rings.append([on_mantle(front + gap + (2 * math.pi - 2 * gap) * j / 144, t) for j in range(145)])
    loft(rings, mantle_m, closed=False, solid=0.03, name="mantle")
    # its hem and its two front edges are piped with tarnished braid
    for ring in (rings[-1], [r[0] for r in rings], [r[-1] for r in rings]):
        B.tube([tuple(p) for p in ring], 0.014, brass)

    # ---- the collar: a tall band standing round the neck, open at the throat
    rings = []
    for i in range(6):
        t = i / 5
        ring = []
        for j in range(41):
            th = front + math.radians(42) + (2 * math.pi - math.radians(84)) * j / 40
            back = 0.5 - 0.5 * math.cos(th - front)          # 0 at the front, 1 behind
            tall = 0.07 + 0.34 * back
            r = 0.255 + 0.1 * t + 0.03 * t * t
            ring.append(body((r * math.cos(th), 0.14 + r * 1.02 * math.sin(th), 2.28 + tall * t + 0.02 * breath)))
        rings.append(ring)
    loft(rings, coat, closed=False, solid=0.028, name="collar")
    B.tube([tuple(p) for p in rings[-1]], 0.012, brass)
    # (its lining is cut low in front, so that the chin has room when the jaw drops)
    loft([[body((0.24 * math.cos(a), 0.14 + 0.24 * math.sin(a), z - cut * _step(0.55, 0.95, -math.sin(a))))
           for a in [2 * math.pi * j / 48 for j in range(48)]] for z, cut in ((2.2, 0.0), (2.4, 0.055))], lining, level=0, name="collar_lining")

    # ---- the clasp: a lamp in a brass ring, that breathes
    clasp = on_coat(front, 2.2, 0.1)
    clasp = clasp + Vector((0, -0.02, 0.0))
    tilt = (math.pi / 2 - 0.25 - pose["lean"], 0, pose["sway"])
    B.torus(clasp, 0.085, 0.022, brass, rot=tilt)
    lamp_m = B.glow("clasp_lamp", pal("glow", 14), 1.2 * pose["lamp"])
    B.ball(clasp, 0.072, lamp_m, scale=(1, 0.5, 1)).rotation_euler = (-0.25 - pose["lean"], 0, pose["sway"])
    B.ball(clasp + Vector((0, -0.03, 0.0)), 0.034, B.glow("clasp_core", pal("glow", 27), 3.0 * pose["lamp"]), scale=(1, 0.5, 1))
    for a in range(0, 360, 60):
        d = Vector((math.cos(math.radians(a)), 0, math.sin(math.radians(a))))
        B.ball(clasp + 0.085 * d + Vector((0, -0.012, 0)), 0.017, steel)
    B.lamp(clasp + Vector((0, -0.25, 0.02)), 5.0 * pose["lamp"], pal("glow", 20), radius=0.08)
    for side in (-1, 1):
        B.tube([tuple(clasp + Vector((side * 0.08, 0.0, 0.0))), tuple(clasp + Vector((side * 0.16, 0.01, -0.03))),
                tuple(on_mantle(front + side * math.radians(16), 0.3, 0.03))], 0.012, brass)

    # ---- the head: built about the top of the neck, then turned as one
    neck = body((0.0, 0.14, 2.36 + 0.02 * breath))
    head = bpy.data.objects.new("head", None)
    bpy.context.scene.collection.objects.link(head)
    head.location = neck

    def facing(pitch):
        return (bend.to_3x3() @ Matrix.Rotation(pose["yaw"], 3, "Z") @ Matrix.Rotation(-pitch, 3, "X")
                @ Matrix.Rotation(pose["roll"], 3, "Y")).to_euler()
    head.rotation_euler = facing(pose["pitch"])
    before = set(bpy.data.objects)

    B.ball((0, 0.1, 0.38), 1.0, iron, scale=(0.225, 0.23, 0.35), name="skull")
    # the back of the head: a brass spine and hoop, riveted, a small grille at the nape
    def on_skull(a, b, off=1.02):
        return (0.225 * off * math.sin(a) * math.cos(b), 0.1 + 0.23 * off * math.cos(a) * math.cos(b), 0.38 + 0.35 * off * math.sin(b))
    for pts in ([on_skull(0, -0.75 + 0.115 * i) for i in range(13)], [on_skull(-1.75 + 0.175 * i, -0.02) for i in range(21)]):
        B.tube(pts, 0.012, brass)
    for i in range(-4, 5):
        if i:
            B.ball(on_skull(i * 0.36, 0.07), 0.011, brass, segs=12)
            B.ball(on_skull(i * 0.36, -0.11), 0.011, brass, segs=12)
    for i in range(4):
        for sx in (-1, 1):
            B.tube([on_skull(sx * (0.2 + 0.09 * j), -0.32 - 0.1 * i, 1.0) for j in range(5)], 0.010, steel)
    for i in range(5):                                           # the neck: stacked rings and two rods
        B.cyl((0, 0.05, -0.2 + i * 0.062), 0.105 - 0.004 * i, 0.04, brass if i % 2 else steel, verts=28, bevel=0.008)
    B.cyl((0, 0.05, -0.08), 0.085, 0.36, rubber, verts=20)
    for sx in (-0.13, 0.13):
        B.cyl((sx, 0.08, -0.06), 0.014, 0.34, steel, verts=10)

    fine = 3 if FACE else 1
    nu, nv = 132 * fine, 150 * fine
    grid = [[(-1 + 2 * i / nu, -1 + 2 * j / nv) for i in range(nu + 1)] for j in range(nv + 1)]

    def sheet(keep, rise, m, solid, name):
        """The part of the face's surface whose places pass `keep`."""
        pts, index, faces = [], {}, []

        def corner(j, i):
            if (j, i) not in index:
                index[(j, i)] = len(pts)
                pts.append(face_point(grid[j][i][0], grid[j][i][1], rise))
            return index[(j, i)]
        for j in range(nv):
            for i in range(nu):
                u, v = grid[j][i][0] + 1.0 / nu, grid[j][i][1] + 1.0 / nv
                if keep(u, v):
                    faces.append((corner(j, i), corner(j, i + 1), corner(j + 1, i + 1), corner(j + 1, i)))
        return B.poly(pts, faces, m, solid=solid, name=name, smooth=True)

    # the mask, down to the seam: above the cheeks its places are the grid's; below, its rows close up
    # so that the lowest lies along the seam
    turn_row, low_rows = 77 * fine, 40 * fine
    top_v = grid[turn_row][0][1]

    def skin(us, rows, at, m, solid, name, keep=lambda u, v: True):
        """A surface over columns `us` whose heights `rows(u)` gives (as many each, None for no place)."""
        pts, index, faces = [], {}, []
        cols = [rows(u) for u in us]

        def corner(i, j):
            if (i, j) not in index:
                index[(i, j)] = len(pts)
                pts.append(at(us[i], cols[i][j]))
            return index[(i, j)]
        for i in range(len(us) - 1):
            for j in range(len(cols[i]) - 1):
                four = (cols[i][j], cols[i + 1][j], cols[i][j + 1], cols[i + 1][j + 1])
                if None not in four and keep((us[i] + us[i + 1]) / 2, sum(four) / 4):
                    faces.append((corner(i, j), corner(i + 1, j), corner(i + 1, j + 1), corner(i, j + 1)))
        o = B.poly(pts, faces, m, solid=solid, name=name, smooth=True)
        if FACE:
            _owl().tint(o)
        return o

    us = [grid[0][i][0] for i in range(nu + 1)]

    def mask_rows(u):
        if abs(u) > 0.915:
            return [None] * (low_rows + nv - turn_row + 1)
        low = [_seam(u) + (top_v - _seam(u)) * j / low_rows for j in range(low_rows)]
        return low + [grid[j][0][1] for j in range(turn_row, nv + 1)]
    skin(us, mask_rows, face_point, mask_m, 0.022, "mask",
         lambda u, v: not _in_eye(u, v) and (v < top_v or _in_mask(u, v)))

    across_jaw, down_jaw = (400, 130) if FACE else (160, 50)      # (the owl's spots are painted on its points)
    us_jaw = [-0.9 + 1.8 * i / across_jaw for i in range(across_jaw + 1)]

    def mouth(drop, purse):
        """The jaw, its plates and the voice's grille for one shape of the mouth; returns what it made."""
        made = set(bpy.data.objects)
        # the jaw: built shut, then turned about its pins as one
        fixed = set(bpy.data.objects)

        def jaw_rows(u):
            top, foot = _seam(u) - GAP * (1 - 0.45 * _step(MOUTH, MOUTH + 0.12, abs(u))), _foot(u)
            return [top + (foot - top) * j / down_jaw for j in range(down_jaw + 1)] if foot < top else [None] * (down_jaw + 1)
        skin(us_jaw, jaw_rows, jaw_point, mask_m, 0.03, "jaw")
        # its side plates slide up under the cheeks, so that no hole opens beside the mouth; for a narrow
        # mouth they slide in from the corners
        for side in (-1, 1):
            inner = MOUTH - 0.012 - 0.14 * purse
            across = [side * (inner + (0.83 - inner) * i / 40) for i in range(41)]
            if side < 0:
                across.reverse()
            skin(across, lambda u: [_seam(u) - 0.09 + (0.31 - 0.1 * purse) * j / 20 for j in range(21)],
                 lambda u, v, side=side: face_point(u + side * 0.3 * (v - _seam(u) - 0.08), v, -0.027), lid_m, 0.012, "side_plate")
        # (the mend goes on over the jaw)
        B.tube([jaw_point(u, _seam(u) - d, 0.006) for u, d in ((0.7, 0.03), (0.69, 0.09), (0.66, 0.16))], 0.010 if FACE else 0.013, brass)
        for u, v in ((-0.52, -0.72), (0.5, -0.76)):
            B.ball(jaw_point(u, v, 0.004), 0.016, brass)
        axis = Matrix.Translation((0, PIN[0], PIN[1]))
        turn = axis @ Matrix.Rotation(OPEN * drop * (0.42 if FACE else 1.0), 4, "X") @ axis.inverted()
        for o in set(bpy.data.objects) - fixed:
            o.matrix_basis = turn @ o.matrix_basis
        # inside: the dark of the throat, and deep in it the grille the voice comes through
        voice = B.glow("voice", pal("glow", 18), 0.2 + 0.45 * drop)
        for i in range(0 if FACE else 5):                        # (the owl-like jaw opens to a dark slit only)
            B.tube([(x, -0.118 + 1.6 * x * x, 0.168 - i * 0.019) for x in (-0.085, -0.045, 0.0, 0.045, 0.085)], 0.0035, voice)
        return set(bpy.data.objects) - made
    B.ball((0, 0.0, 0.17), 1.0, throat, scale=(0.17, 0.08, 0.1), name="throat")
    for sx in (-1, 1):                                           # the pins: a brass boss with a steel head
        B.cyl((sx * (_owl().pin() if FACE else 0.258), PIN[0], PIN[1]), 0.042, 0.03, brass, rot=(0, math.pi / 2, 0), verts=28, bevel=0.006)
        B.cyl((sx * (_owl().pin() + 0.014 if FACE else 0.272), PIN[0], PIN[1]), 0.02, 0.022, steel, rot=(0, math.pi / 2, 0), verts=20, bevel=0.004)
    parts = mouth(pose["jaw"], pose["purse"])

    def again(drop, purse, pitch):
        """Another shape of the mouth, and another nod, on the figure that stands: all else stays."""
        for o in list(parts):
            bpy.data.objects.remove(o)
        parts.clear()
        parts.update(mouth(drop, purse))
        for o in parts:
            o.parent = head
        head.rotation_euler = facing(pitch)
    global remouth
    remouth = again

    before_eyes = set(bpy.data.objects)
    # the eyes: a lens in each hollow, and a lid cut from the same surface that closes over it
    lens = B.glow("lens", pal("glow", 23), 9.0 * pose["eyes"] + 0.05)
    dim = B.mat("eyeglass", pal("paint", 2), 0.1, 0.0)
    for side in (-1, 1):
        c = Vector(face_point(side * EYE[0], EYE[1], -0.052))
        B.ball(c, 0.07, dim, scale=(1, 0.6, 0.8))
        B.ball(c + Vector((0, -0.03, 0)), 0.04, lens, scale=(1, 0.5, 1))
        B.torus(c + Vector((0, -0.036, 0)), 0.05, 0.008, brass, rot=(math.pi / 2, 0, 0))
        if pose["eyes"] > 0:
            B.lamp(c + Vector((0, -0.1, 0)), 0.7 * pose["eyes"], pal("glow", 22), radius=0.03)
    shut = [sheet(lambda u, v: _in_eye(u, v) and v > _lid_line(u, pose["lids"], pose["brow"]), -0.006, lid_m, 0.012, "lids")]

    def lids_again(lids, brow):
        bpy.data.objects.remove(shut[0])
        shut[0] = sheet(lambda u, v: _in_eye(u, v) and v > _lid_line(u, lids, brow), -0.006, lid_m, 0.012, "lids")
        shut[0].parent = head
    global relid
    relid = lids_again
    global eye_parts
    eye_parts = set(bpy.data.objects) - before_eyes
    # the mend: the mask broke once, from the brow across the left eye's corner to the cheek
    for path in (((0.12, 0.74), (0.2, 0.52), (0.24, 0.40), (0.42, 0.34), (0.62, 0.29), (0.70, 0.08), (0.74, -0.17),
                  (0.7, _seam(0.7) + 0.03)),
                 ((0.73, -0.12), (0.64, -0.17)), ((0.2, 0.52), (0.36, 0.56))) if not FACE else ():
        B.tube([face_point(u, v, 0.006) for u, v in path], 0.013, brass)
    if FACE:
        _owl().fittings(B, pal, mask_m, brass, gold, steel)
    for u, v in ((-0.78, 0.2), (0.8, 0.26)) if not FACE else ():  # the mask's rivets
        B.ball(face_point(u, v, 0.004), 0.016, brass)

    # the cap: a band, a crown that stands higher in front, a patent peak, the ark's badge
    def cap_ring(z, r, rise=0.0, ry=1.14, n=48):
        return [(r * math.cos(2 * math.pi * j / n),
                 0.045 + r * ry * math.sin(2 * math.pi * j / n) + 0.03 * rise,
                 z - rise * 0.5 * (math.sin(2 * math.pi * j / n) * min(1.0, r / 0.36) - 0.25) + 0.06 * (z - 0.56)) for j in range(n)]
    loft([cap_ring(0.555, 0.262), cap_ring(0.6, 0.265), cap_ring(0.655, 0.27)], patent, level=0, name="band")
    loft([cap_ring(0.65, 0.268), cap_ring(0.7, 0.3, 0.03), cap_ring(0.775, 0.385, 0.12), cap_ring(0.8, 0.395, 0.14),
          cap_ring(0.825, 0.36, 0.15), cap_ring(0.84, 0.2, 0.15), cap_ring(0.842, 0.02, 0.15)], cap_m, level=1,
         name="crown")
    B.tube([p for p in cap_ring(0.784, 0.4, 0.125)], 0.011, brass, cyclic=True)
    cord = [(0.272 * math.cos(a), 0.045 + 0.272 * 1.14 * math.sin(a), 0.625 + 0.012 * math.sin(a * 22))
            for a in [math.radians(-168 + 3 * k) for k in range(53)]]
    B.tube(cord, 0.012, gold)
    peak = []
    for i in range(4):
        t = i / 3
        row = []
        for j in range(25):
            a = math.radians(-162 + 144 * j / 24)
            reach = (0.19 * t) * math.sin(math.radians(180 * j / 24)) ** 0.7
            r = 0.262 + reach
            row.append((r * math.cos(a), 0.045 + r * 1.14 * math.sin(a), 0.57 - 0.42 * reach - 0.3 * reach * reach))
        peak.append(row)
    loft(peak, patent, closed=False, solid=0.018, name="peak")
    B.tube(peak[-1], 0.008, brass)
    badge = Vector((0.0, -0.375, 0.745))
    lean_back = math.radians(-22)
    B.cyl(badge, 0.062, 0.016, brass, rot=(math.pi / 2 + lean_back, 0, 0), verts=24)
    # (the ark's badge is an open hand: a palm and five fingers)
    by, bz = Vector((0, -0.93, 0.37)), Vector((0, 0.37, 0.93))
    B.ball(badge + by * 0.012 - bz * 0.012, 0.022, gold, scale=(1, 0.5, 1))
    for k, (dx, ln) in enumerate(((-0.024, 0.026), (-0.009, 0.034), (0.006, 0.036), (0.02, 0.03))):
        seg(badge + by * 0.012 + Vector((dx, 0, 0)), badge + by * 0.012 + Vector((dx * 1.3, 0, 0)) + bz * ln, 0.0058, None,
            gold, 8)
    seg(badge + by * 0.012 + Vector((0.02, 0, 0)) - bz * 0.014, badge + by * 0.012 + Vector((0.04, 0, 0)) + bz * 0.006,
        0.0062, None, gold, 8)

    for o in set(bpy.data.objects) - before:
        o.parent = head
    head.scale = (1.35, 1.35, 1.35)
    hm = Matrix.Translation(neck) @ head.rotation_euler.to_matrix().to_4x4()

    # the cables that feed it come down from the ark behind its back (the bridge's part of them is
    # the terrain's): two run from the nape into the collar
    for sx in (-1, 1):
        nape = hm @ Vector((sx * 0.1, 0.27, 0.2))
        B.tube([tuple(nape), tuple(nape + Vector((sx * 0.06, 0.14, -0.1))), tuple(body((sx * 0.2, 0.46, 2.3))),
                tuple(body((sx * 0.16, 0.44, 2.0)))], 0.03, rubber)

    # ---- the hands: brass bones on steel knuckles
    def hand(wrist, f, n, side, curls, spread=0.0, thumb=0.3):
        """A hand at `wrist` whose fingers lie along f and whose palm faces n; `curls` bends each
        of the four fingers (radians at the knuckle), `spread` fans them, `thumb` folds the thumb."""
        wrist, f, n = Vector(wrist), Vector(f).normalized(), Vector(n)
        n = (n - f * n.dot(f)).normalized()
        x = f.cross(n).normalized() * side                       # towards the thumb
        B.ball(wrist, 0.07, brass)
        turned(B.cyl((0, 0, 0), 0.062, 0.05, steel, verts=20, bevel=0.008), x, n, f, wrist + f * 0.045)
        turned(B.box((0, 0, 0), (0.2, 0.06, 0.2), iron, 0.02), x, n, f, wrist + f * 0.16)
        turned(B.box((0, 0, 0), (0.15, 0.02, 0.13), brass, 0.008), x, n, f, wrist + f * 0.16 - n * 0.035)
        turned(B.cyl((0, 0, 0), 0.04, 0.27, steel, verts=16, bevel=0.01), n, f, x, wrist + f * 0.285)
        for k in range(4):
            u = (k - 1.5)
            base = wrist + f * 0.3 - x * u * 0.066 - n * 0.004
            seg(wrist + f * 0.07 - n * 0.045 - x * u * 0.03, base - n * 0.03, 0.007, None, iron, 8)
            fan = spread * u * -0.22
            along = (f * math.cos(fan) + x * math.sin(fan)).normalized()
            scale = (1.0, 1.1, 1.02, 0.82)[k]
            c, p = curls[k], base
            for length, r, more in ((0.135, 0.031, 0.0), (0.095, 0.027, 0.9 * c + 0.12), (0.075, 0.023, 0.7 * c + 0.1)):
                c += more
                d = along * math.cos(c) + n * math.sin(c)
                B.ball(p, r + 0.006, steel, segs=16)
                q = p + d * length * scale
                seg(p, q, r, r - 0.004, brass, 12)
                p = q
            B.ball(p, 0.021, brass, segs=12)
        p = wrist + f * 0.1 + x * 0.12 + n * 0.01
        d = (x * 0.8 + f * 0.55 + n * (0.15 + thumb)).normalized()
        for length, r, more in ((0.13, 0.036, 0.0), (0.1, 0.03, thumb)):
            d = (d + n * more * 0.6 - x * more * 0.3).normalized()
            B.ball(p, r + 0.006, steel, segs=16)
            q = p + d * length
            seg(p, q, r, r - 0.004, brass, 12)
            p = q
        B.ball(p, 0.027, brass, segs=12)

    def elbow(s, w, l1, l2, pole):
        """Where the elbow is, for a shoulder, a wrist, the two bones' lengths and the side it
        bends to. Returns the elbow and the wrist (drawn in if it was out of reach)."""
        s, w = Vector(s), Vector(w)
        d = w - s
        if d.length > (l1 + l2) * 0.995:
            d = d.normalized() * (l1 + l2) * 0.995
            w = s + d
        a = (l1 * l1 - l2 * l2 + d.length_squared) / (2 * d.length)
        h = math.sqrt(max(0.0, l1 * l1 - a * a))
        pole = Vector(pole)
        pole = (pole - d * pole.dot(d) / d.length_squared).normalized()
        return s + d.normalized() * a + pole * h, w

    # Where a hand goes in each pose: the wrist, the way the fingers lie, the way the palm faces,
    # the fingers' curl (index first), their spread and the thumb's fold. Given for the arm at the
    # picture's right; the other arm's are mirrored.
    slope = math.radians(30)
    bx, by_ = Vector((1, 0, 0)), Vector((0, -math.cos(slope), -math.sin(slope)))
    bz_ = Vector((0, -math.sin(slope), math.cos(slope)))

    def on_board(x, d, rise=0.0):
        """A place on the desk's board: x across, d down its slope from the top edge, `rise` out of it."""
        return Vector((x, -0.42, 0.98)) + by_ * d + bz_ * rise

    ARMS = {
        "desk": (own(on_board(0.84, 0.16, 0.1)), -0.8 * bx + 0.6 * by_, -bz_, (0.2, 0.26, 0.32, 0.42), 0.5, 0.1),
        "keys": (own(on_board(0.5, 0.2, 0.2)), -0.35 * bx + 0.8 * by_ - 0.5 * bz_, -bz_ - 0.5 * by_, (0.05, 0.8, 0.9, 0.95),
                 0.3, 0.5),
        "offer": ((0.56, -0.86, 1.62), (-0.18, -0.95, 0.1), (0.1, 0.0, 1.0), (0.3, 0.36, 0.44, 0.55), 0.7, -0.1),
        "heart": ((0.36, -0.36, 2.02), (-0.95, -0.1, 0.24), (0.1, 1.0, 0.0), (0.3, 0.36, 0.4, 0.46), 0.5, 0.1),
        "half": ((1.0, -0.62, 1.74), (-0.1, -0.5, 0.9), (-0.5, -0.9, -0.3), (0.5, 0.6, 0.7, 0.9), 0.4, 0.4),
        "three": ((1.04, -0.5, 2.2), (0.06, -0.14, 1.0), (-0.3, -1.0, -0.1), (0.0, 0.0, 0.05, 1.5), 1.0, 1.3),
    }

    def arm(side, name):
        w, f, n, curls, spread, thumb = ARMS[name]
        mirror = Vector((side, 1, 1))
        # (a hand on the desk does not move with the body; one in the air does)
        loose = name in ("offer", "heart", "half", "three")
        w = Vector(w) * mirror
        if loose:
            w = body(w)
        f, n = Vector(f) * mirror, Vector(n) * mirror
        shoulder = body((side * 0.7, 0.1, 2.14 + 0.03 * breath))
        e, w = elbow(shoulder, w, 0.72, 0.74, (side * 1.0, 0.25, -0.55) if name != "three" else (side * 0.7, 0.1, -0.8))
        along = (w - e).normalized()
        if side > 0:                                             # the sleeved arm
            B.ball(shoulder, 0.18, coat)
            seg(shoulder, e, 0.17, 0.148, coat, 28)
            B.ball(e, 0.15, coat)
            seg(e, w - along * 0.1, 0.148, 0.125, coat, 28)
            seg(w - along * 0.2, w - along * 0.03, 0.142, 0.135, mantle_m, 28)
            for t in (0.2, 0.035):
                B.torus(w - along * t, 0.14, 0.012, brass).rotation_euler = along.to_track_quat("Z", "Y").to_euler()
            for i in range(3):                                   # three service stripes above the cuff
                B.torus(w - along * (0.3 + 0.045 * i), 0.142 + 0.006 * i, 0.009,
                        gold).rotation_euler = along.to_track_quat("Z", "Y").to_euler()
        else:                                                    # the bare arm
            up = (e - shoulder).normalized()
            out = up.cross(along).normalized()
            B.ball(shoulder, 0.15, steel)
            seg(shoulder, e, 0.05, None, steel, 16)
            seg(shoulder + up * 0.12, shoulder + up * 0.5, 0.085, 0.075, brass, 20)
            for k in (-1, 1):
                seg(shoulder + up * 0.1 + out * k * 0.085, e - up * 0.04 + out * k * 0.085, 0.018, None, iron, 8)
            turned(B.cyl((0, 0, 0), 0.105, 0.2, brass, verts=28, bevel=0.012), up, along.cross(out), out, e)
            turned(B.cyl((0, 0, 0), 0.06, 0.24, steel, verts=20, bevel=0.01), up, along.cross(out), out, e)
            seg(e, w, 0.085, 0.058, steel, 24)
            for t in (0.18, 0.5):
                B.torus(e + along * t, 0.087 - 0.03 * t, 0.014,
                        brass).rotation_euler = along.to_track_quat("Z", "Y").to_euler()
            side_way = along.cross(out).normalized()
            seg(e + along * 0.06 + side_way * 0.085, w - along * 0.1 + side_way * 0.065, 0.016, None, iron, 8)
            mid = (e + w) / 2
            B.tube([tuple(e - side_way * 0.08), tuple(mid - side_way * 0.17 + Vector((0, 0, -0.06))),
                    tuple(w - along * 0.14 - side_way * 0.09), tuple(w - along * 0.04 - side_way * 0.05)], 0.02, rubber)
        hand(w, f, n, side, curls, spread, thumb)

    arm(-1, pose["right"])
    arm(1, pose["left"])

    # ---- the figure is set in the bridge
    root = bpy.data.objects.new("warden", None)
    bpy.context.scene.collection.objects.link(root)
    for o in set(bpy.data.objects) - start:
        if o.parent is None and o is not root:
            o.parent = root
    root.location, root.scale = shift, (size, size, size)

    global figure_parts
    figure_parts = set(bpy.data.objects) - start
    # ---- the desk: a chart desk whose board slopes to the room
    turned(B.box((0, 0, 0), (3.0, 0.92, 0.12), desk_m, 0.03), bx, by_, bz_, on_board(0, 0.44, -0.06))
    turned(B.box((0, 0, 0), (2.76, 0.72, 0.02), board_m, 0.006), bx, by_, bz_, on_board(0, 0.46, 0.008))
    B.box((0, -0.84, 0.32), (2.7, 0.72, 0.4), desk_m, 0.04)
    B.box((0, -0.62, 0.52), (2.7, 0.3, 0.8), desk_m, 0.04)
    B.box((0, -1.2, 0.32), (2.3, 0.04, 0.32), desk_dark, 0.012)
    B.box((0, -0.9, 0.08), (2.9, 0.82, 0.16), desk_dark, 0.03)
    for i in range(7):                                           # the grilles in the desk's front
        for sx in (-1, 1):
            B.box((sx * (0.42 + i * 0.1), -1.225, 0.32), (0.045, 0.03, 0.22), rubber, 0.008)
    for sx in (-1, 1):
        B.box((sx * 1.25, -1.21, 0.33), (0.12, 0.06, 0.4), desk_m, 0.02)
        for z in (0.2, 0.46):
            B.cyl((sx * 1.25, -1.25, z), 0.026, 0.03, brass, rot=(math.pi / 2, 0, 0), verts=12)
    # the ark's plate on the desk's front: an open hand in a ring
    plate = Vector((0.0, -1.235, 0.33))
    B.cyl(plate, 0.16, 0.03, iron, rot=(math.pi / 2, 0, 0), verts=40, bevel=0.006)
    B.torus(plate + Vector((0, -0.016, 0)), 0.15, 0.018, brass, rot=(math.pi / 2, 0, 0))
    B.box(plate + Vector((0.0, -0.02, -0.05)), (0.085, 0.02, 0.075), gold, 0.01)
    for dx, ln, a in ((-0.034, 0.065, 0.14), (-0.011, 0.08, 0.04), (0.011, 0.084, -0.04), (0.033, 0.068, -0.14)):
        p = plate + Vector((dx, -0.02, -0.01))
        seg(p, p + Vector((-math.sin(a) * ln, 0, math.cos(a) * ln)), 0.0095, None, gold, 10)
    p = plate + Vector((0.042, -0.02, -0.07))
    seg(p, p + Vector((0.045, 0, 0.045)), 0.011, None, gold, 10)
    # the board: three rows of keys, two dials, a chart glass, a lever
    lit = {0: (2, 9, 17), 1: (2, 9, 18, 25), 2: (3, 9, 18, 25), 3: (3, 11, 18), 4: (5, 11, 20), 5: (0, 5, 11, 14, 20, 23),
           6: (1, 6, 12, 15, 21, 26), 7: (2, 9, 13, 17, 22)}[pose["keys"]]
    for row in range(3):
        for i in range(9):
            k = row * 9 + i
            on = k in lit
            col = pal("go", 5) if k % 4 == 1 else pal("stop", 4) if k % 7 == 3 else pal("signal", 11)
            m = B.glow("key%d" % k, col, 5.0 if on else 0.35)
            turned(B.box((0, 0, 0), (0.1, 0.09, 0.035), m, 0.008), bx, by_, bz_,
                   on_board(-0.52 + i * 0.13, 0.4 + row * 0.14, 0.03))
    for sx, col in ((-1.02, pal("signal", 10)), (1.02, pal("glow", 20))):
        c = on_board(sx, 0.58, 0.02)
        turned(B.cyl((0, 0, 0), 0.15, 0.03, brass, verts=32, bevel=0.006), bx, by_, bz_, c)
        turned(B.cyl((0, 0, 0), 0.125, 0.034, B.glow("dial%d" % (sx > 0), col, 1.1), verts=32), bx, by_, bz_, c)
        a = math.radians(40 + 25 * pose["keys"] * (1 if sx > 0 else -1))
        turned(B.box((0, 0, 0), (0.014, 0.12, 0.012), rubber), bx * math.cos(a) + by_ * math.sin(a),
               by_ * math.cos(a) - bx * math.sin(a), bz_, c + bz_ * 0.022 - (by_ * math.cos(a) - bx * math.sin(a)) * 0.05)
    c = on_board(0.0, 0.18, 0.02)
    turned(B.box((0, 0, 0), (1.2, 0.2, 0.03), brass, 0.008), bx, by_, bz_, c)
    turned(B.box((0, 0, 0), (1.14, 0.15, 0.034), B.glow("chart_glass", pal("signal", 7), 1.3)), bx, by_, bz_, c)
    for i in range(8):                                           # the days left, as marks on the glass
        turned(B.box((0, 0, 0), (0.012, 0.09 if i % 4 == 0 else 0.05, 0.036), B.glow("mark%d" % i, pal("signal", 14), 3.0)),
               bx, by_, bz_, c + bx * (-0.49 + i * 0.14))
    B.lamp(on_board(0.0, 0.3, 0.5), 14.0, pal("signal", 12), radius=0.4)
    # a speaking tube and a cable down the desk's side
    B.tube([(1.38, -0.62, 0.83), (1.5, -0.7, 1.13), (1.46, -0.86, 1.31), (1.34, -0.98, 1.29)], 0.03, brass)
    B.cyl((1.32, -1.0, 1.285), 0.06, 0.07, brass, rot=(math.pi / 2 - 0.3, 0, -0.4), r2=0.035, verts=20)
    B.tube([(-1.36, -0.7, 0.8), (-1.5, -0.8, 0.6), (-1.44, -0.95, 0.3), (-1.5, -1.1, 0.035), (-1.56, -1.22, 0.035)], 0.035, rubber)
    B.tube([(-1.36, -0.9, 0.6), (-1.44, -1.0, 0.4), (-1.42, -1.2, 0.03), (-1.5, -1.34, 0.03)], 0.024, rubber)

    global desk_parts
    desk_parts = set(bpy.data.objects) - start - figure_parts
    return
    # ---- its own light: the bridge's work lamp on the mask, and a cold fill from the boards
    B.lamp((-2.6, -4.2, 4.6), 260, pal("glow", 28), kind="AREA", size=2.0,
           rot=(math.radians(52), 0, math.radians(-30)))
    B.lamp((3.4, -3.0, 2.4), 110, pal("warden", 12), kind="AREA", size=3.0,
           rot=(math.radians(80), 0, math.radians(48)))
    B.lamp((-1.8, 3.2, 4.2), 500, pal("glow", 22), kind="AREA", size=1.5,
           rot=(math.radians(-62), 0, math.radians(-150)))
