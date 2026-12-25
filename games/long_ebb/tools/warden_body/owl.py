"""The Warden's owl-like faces: a mask with a dished disc about each eye, a small beak and no lips. Three kinds (KINDS); the
head's own space, as tools/warden.py has it (it looks along -y; a unit is figure.HEAD metres)."""
import math

import numpy as np

KINDS = {
    # one heart-shaped dish, plain and pale; dark eyes; a slim ivory beak
    "heart": dict(R=.139, drop=.42, rim=.010, vanes=0, vane=0.0, rings=0, brow=.012, eye=.070, sink=.054, beak=(.030, .066, .222), look="owl_dark"),
    # two round dishes of enamel vanes laid like feathers; a brass beak; soft arched brows
    "feather": dict(R=.150, drop=.10, rim=.008, vanes=22, vane=.0085, rings=0, brow=.026, eye=.072, sink=.040, beak=(.036, .070, .238), look="owl_warm"),
    # two round dishes in steps, brass-rimmed and riveted, like an instrument; amber about a big pupil
    "rings": dict(R=.144, drop=0.0, rim=.004, vanes=0, vane=0.0, rings=3, brow=.016, eye=.074, sink=.050, beak=(.033, .062, .245), look="owl_amber"),
}
# The head's shape. wide, low, high: half the width, and how far the chin and the crown are from the middle; full: how full the
# sides are below (1 an ellipse, less is squarer); taper: how much narrower the chin; chin: how far it stands out; crown: how
# much it goes in under the cap's band; cx, r, eye: where the dishes are and how large, the last two as parts of the kind's
SHAPES = {
    "round": dict(wide=.300, low=.335, high=.40, full=1.0, taper=0.0, chin=0.0, crown=.24, cx=.143, r=1.0, eye=1.0, aim=.20, seam=.195),
    "oval": dict(wide=.268, low=.410, high=.40, full=.95, taper=.06, chin=.012, crown=.12, cx=.127, r=.88, eye=.93, aim=.26, seam=.200),
    "jaw": dict(wide=.274, low=.420, high=.40, full=.70, taper=.36, chin=.034, crown=.13, cx=.128, r=.88, eye=.93, aim=.26, seam=.200),
    "square": dict(wide=.264, low=.392, high=.40, full=.30, taper=.10, foot=3.4, chin=.030, crown=.10, cx=.126, r=.87, eye=.93, aim=.26, seam=.200),
    # the square one with a smaller jaw, by two amounts
    "square1": dict(wide=.264, low=.362, high=.40, full=.34, taper=.20, foot=3.2, chin=.024, crown=.10, cx=.126, r=.87, eye=.93, aim=.26, seam=.198),
    "square2": dict(wide=.264, low=.334, high=.40, full=.38, taper=.30, foot=3.0, chin=.018, crown=.10, cx=.126, r=.87, eye=.93, aim=.26, seam=.195),
}
SHAPE = "round"
CX, CZ = .143, .362                 # an eye's middle, across and up
WIDE, LOW, HIGH = .300, .335, .40
AIM = .20                           # how far a dish faces outward
K = H = SEAM = None
# The glaze: face, its stains, the dishes, the dishes' bars and rim, the pale spots, the jaw, the cracks, the limbs; metal; the
# beak (None: the kind's). Spotted and barred as an owl's feathers are.
COLOURS = {
    "slate": dict(face=(66, 86, 108), stain=(44, 58, 76), dish=(158, 176, 186), bar=(100, 122, 142), rim=(34, 44, 60), spot=(186, 200, 206), jaw=(120, 140, 156),
                  crack=(26, 32, 42), limb=(78, 98, 118), metal=0.0, beak=None),
    "copper": dict(face=(146, 80, 46), stain=(90, 46, 28), dish=(220, 158, 104), bar=(164, 96, 56), rim=(62, 34, 24), spot=(236, 184, 130), jaw=(190, 122, 76),
                   crack=(66, 116, 100), limb=(146, 84, 50), metal=.60, beak=(52, 54, 60)),
    "verdigris": dict(face=(46, 96, 84), stain=(30, 62, 58), dish=(150, 188, 164), bar=(82, 134, 114), rim=(24, 48, 46), spot=(190, 212, 180), jaw=(106, 154, 132),
                      crack=(92, 58, 32), limb=(60, 108, 94), metal=0.0, beak=None),
    "tawny": dict(face=(118, 72, 40), stain=(78, 46, 28), dish=(228, 200, 154), bar=(176, 128, 80), rim=(58, 34, 22), spot=(240, 218, 176), jaw=(200, 158, 106),
                  crack=(50, 30, 20), limb=(128, 80, 46), metal=0.0, beak=None),
}
COLOUR = None                       # None: the white enamel
MADE = None


def use(kind):
    global K, H, CX, WIDE, LOW, HIGH, AIM, SEAM, MADE
    H, K = SHAPES[SHAPE], dict(KINDS[kind])
    CX, WIDE, LOW, HIGH, AIM = H["cx"], H["wide"], H["low"], H["high"], H["aim"]
    K["R"] *= H["r"]
    K["eye"] *= H["eye"]
    SEAM = -math.asin(H["seam"] / LOW) / 1.25                     # (the seam is so far below the middle, under the beak)
    MADE = kind, SHAPE


def g(x, s):
    return math.exp(-(x / s) ** 2)


def step(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def reach(a):
    """How far a dish reaches at an angle (0 to the temple, 90 degrees up): drawn down to the beak's foot."""
    c = max(0.0, math.cos(a - math.radians(-128)))
    return K["R"] * (1 + K["drop"] * c ** 4)


def half(z):
    """Half the face's width at a height."""
    s = min(1.0, abs(z - .37) / (HIGH if z > .37 else LOW))
    c = math.sqrt(1 - s * s)
    if z > .37:
        return WIDE * (1 - H["crown"] * step(.45, .57, z)) * max(c, 1e-4)
    return WIDE * max(c, 1e-4) ** H["full"] * (1 - H["taper"] * step(.36, .37 - .92 * LOW, z))


def egg(x, z):
    """The plain front of the face, without its features: how far forward (y)."""
    k = max(0.0, 1 - (x / half(z)) ** 2) * max(0.0, 1 - ((z - .37) / (HIGH if z > .37 else LOW)) ** 2)
    return .045 - .305 * k ** .40 - H["chin"] * g(z - .37 + .80 * LOW, .085) * g(x, .085)


DEEP = None


def plane(x, z):
    """The flat bottom of a dish (x from the middle, 0 or more)."""
    return egg(CX, CZ) + K["sink"] + (x - CX) * AIM + (z - CZ) * .02


def surface(x, z):
    ax = abs(x)
    y = egg(x, z)
    dx, dz = ax - CX, z - CZ
    r, a = math.hypot(dx, dz), math.atan2(dz, dx)
    R = reach(a)
    q = r / R
    if q < 1.6:
        # the rim, a soft round edge, and above it the brow: an arch, lower at the temple than by the nose
        up = step(math.radians(12), math.radians(60), a) * (1 - step(math.radians(125), math.radians(160), a))
        y -= K["rim"] * g(r - R, .013) + K["brow"] * up * g(r - R - .016, .017)
        y -= .010 * g(x, .030) * step(CZ - .10, CZ, z) * (1 - step(CZ + .06, CZ + .14, z))       # the ridge between
    if q < 1:
        t = max(0.0, (r - K["eye"] * 1.10) / (R - K["eye"] * 1.10))
        w = t ** 1.55
        if K["rings"]:
            s = t * K["rings"]
            i = math.floor(s)
            w = min(1.0, (i + step(.62, 1.0, s - i)) / K["rings"])
        y = plane(ax, z) * (1 - w) + y * w
        if K["vanes"]:                               # vanes, each lying over the next, in two rows
            for lo, hi, n, off in ((.0, .62, K["vanes"], 0.0), (.42, 1.02, K["vanes"] * 1.35, .5)):
                n = round(n)
                edge = 1 - step(.82, .93, ax / half(z))
                f = (a / (2 * math.pi) * n + off) % 1.0
                tip = hi - .16 * abs(2 * f - 1) ** 2.2
                if lo <= t <= tip:
                    y -= K["vane"] * edge * (.35 + .65 * f) * step(lo, lo + .10, t) * step(0, .10, f) * (1 - .8 * step(.90, 1.0, f)) * (1 - step(tip - .05, tip, t))
    return y


def uv(x, z):
    """The mask's own coordinates of a place."""
    psi = math.asin(max(-1, min(1, (z - .37) / (HIGH if z > .37 else LOW))))
    return math.asin(max(-1, min(1, x / half(z)))) / 1.5, psi / 1.25


def face_point(u, v, rise=0.0):
    psi = v * 1.25
    z = .37 + (HIGH if v > 0 else LOW) * math.sin(psi)
    x = half(z) * math.sin(u * 1.5)
    e = 1e-3
    y = surface(x, z)
    if rise:
        n = np.array(((surface(x + e, z) - y) / e, -1.0, (surface(x, z + e) - y) / e))
        n = np.clip(n, -1.6, 1.6)
        n /= np.linalg.norm(n)
        return x + n[0] * rise, y + n[1] * rise, z + n[2] * rise
    return x, y, z


def in_eye(u, v):
    psi = v * 1.25
    z = .37 + (HIGH if v > 0 else LOW) * math.sin(psi)
    x = half(z) * math.sin(abs(u) * 1.5)
    return math.hypot(x - CX, z - CZ) < K["eye"] * 1.06


def seam(u):
    """Between mask and jaw: lowest under the beak, rising evenly to the pins."""
    return SEAM + (-.10 - SEAM) * min(1.0, abs(u) / .86) ** 2.6


def foot(u):
    """The lower edge of the jaw: round, or flat across the chin."""
    n = H.get("foot", 2.0)
    return -.04 - .99 * max(0.0, 1 - (abs(u) / .93) ** n) ** (1 / n)


def pin():
    """How far out the jaw's pins stand."""
    return half(.31) * .955 + .007


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def lin(c):
    return np.array([v / 255 / 12.92 if v / 255 <= .04045 else ((v / 255 + .055) / 1.055) ** 2.4 for v in c[:3]])


def flecks(P, gap, wide, tall, seed, uneven=.30):
    """How near each place is to a fleck: 0 in its middle, 1 at its edge. They stand in staggered rows, a little out of line."""
    rng = np.random.default_rng(seed)
    x = np.arctan2(P[:, 0], np.maximum(.09 - P[:, 1], .02)) * .27    # (along the face's curve)
    at = np.array([(i * gap + (j % 2) * gap / 2, j * gap * .95) for j in range(-1, int(.95 / gap)) for i in range(-int(.5 / gap), int(.5 / gap) + 1)])
    at = at + rng.uniform(-uneven, uneven, at.shape) * gap
    size = rng.uniform(.70, 1.15, len(at))
    near = np.full(len(P), 9.0)
    for (ax, az), k in zip(at, size):
        dx, dz = (x - ax) / (wide * k), (P[:, 2] - az) / (tall * k)
        d = np.hypot(dx * (1 + .35 * np.clip(dz, -1, 1)), dz)     # a drop: narrower at its top
        near = np.minimum(near, d)
    return near


def tint(o):
    """Lays the glaze's colours on a part of the mask: pale barred dishes with dark rims, pale spots about them, bars at the
    brow, dark flecks down the jaw."""
    if not COLOUR:
        return
    C = {k: lin(c) for k, c in COLOURS[COLOUR].items() if isinstance(c, tuple)}
    P = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", P)
    P = P.reshape(-1, 3).astype(float)
    c = np.repeat(C["face"][None], len(P), 0)

    def lay(colour, amount):
        nonlocal c
        c = c + (C[colour] - c) * np.clip(amount, 0, 1)[:, None]

    def breast(amount):                                           # a middle tone, with round pale spots, each dark at its lower edge
        lay("jaw", .42 * amount * (1 - .6 * smooth(.12, .23, np.abs(P[:, 0]))))
        v = np.arcsin(np.clip((P[:, 2] - .37) / LOW, -1, 1)) / 1.25
        line = SEAM + (-.10 - SEAM) * np.minimum(1, np.arcsin(np.clip(np.abs(P[:, 0]) / WIDE, 0, 1)) / 1.5 / .86) ** 2.6
        free = amount * smooth(.075, .125, line - v)                # (none by the seam: there they look like teeth)
        lay("stain", .50 * amount * (1 - free) * (1 - smooth(.6, 1.1, flecks(P, .026, .0036, .0056, 8, .42))))
        Q = P + np.array((0, 0, .0045))
        lay("rim", .85 * free * (1 - smooth(.80, 1.10, flecks(Q, .037, .0128, .0125, 5, .20))))
        lay("spot", free * (1 - smooth(.80, 1.02, flecks(P, .037, .0098, .0092, 5, .20))))
    if o.name.startswith("jaw"):
        breast(np.ones(len(P)))
    elif not o.name.startswith("side_plate"):
        dx, dz = np.abs(P[:, 0]) - CX, P[:, 2] - CZ
        r, a = np.hypot(dx, dz), np.arctan2(dz, dx)
        t = r / (K["R"] * (1 + K["drop"] * np.maximum(0, np.cos(a - math.radians(-128))) ** 4))
        e = t + (.030 * np.cos(a * K["vanes"]) if K["vanes"] else 0)
        below = smooth(.02, .09, -dz) * (1 - smooth(.17, .23, np.abs(P[:, 0])))
        breast(below)                                             # (no pale spots by the seam: they look like teeth)
        out = smooth(1.08, 1.20, e) * (1 - smooth(.02, .06, -dz))
        f = flecks(P, .036, .0095, .0115, 3, .2)                      # pale drops, each in a darker ring
        lay("rim", .65 * out * (1 - smooth(1.25, 1.75, f)))
        lay("spot", out * (1 - smooth(.75, 1.05, f)))
        brow = smooth(math.radians(25), math.radians(50), a) * (1 - smooth(math.radians(150), math.radians(172), a))
        ring = smooth(1.00, 1.04, e) * (1 - smooth(1.16, 1.22, e))
        lay("rim", (1 - .25 * below) * smooth(.86, .97, e) * (1 - smooth(1.03 - .02 * below, 1.20 - .10 * below, e)))
        lay("spot", .9 * brow * ring * smooth(.35, .75, np.cos(a * 30)))                     # the brow's short pale bars
        dish = 1 - smooth(.84, .92, e)
        lay("dish", dish)
        bars = .5 + .5 * np.cos(2 * math.pi * (e - .50) / .15)
        lay("bar", .85 * dish * smooth(.45, .9, bars) * smooth(.52, .62, e))
        f = flecks(P, .021, .0034, .0052, 11, .42)                # and fine dark flecks over the pale of them
        lay("rim", .55 * dish * smooth(.50, .60, t) * (1 - smooth(.6, 1.1, f)))
    out = np.ones((len(P), 4), np.float32)
    out[:, :3] = c
    at = o.data.attributes.get("tint") or o.data.attributes.new("tint", "FLOAT_COLOR", "POINT")
    at.data.foreach_set("color", out.ravel())


def glaze(name):
    """The coloured enamel: `tint`, darker in stains, finely crazed."""
    import bpy
    import blend as B
    import sdf as S
    N, C = S.Nodes(name), COLOURS[COLOUR]
    nt = N.nt
    at = nt.nodes.new("ShaderNodeAttribute")
    at.attribute_name = "tint"
    base = N.mix(N.math("MULTIPLY", N.ramp(N.noise(5.0, 5), .50, .78), .45), at.outputs["Color"], B.lin(C["stain"]))
    v = nt.nodes.new("ShaderNodeTexVoronoi")
    v.feature = "DISTANCE_TO_EDGE"
    v.inputs["Scale"].default_value = 24.0
    nt.links.new(N.co, v.inputs["Vector"])
    base = N.mix(N.math("MULTIPLY", N.ramp(v.outputs["Distance"], .020, 0.0), .45), base, B.lin(C["crack"]))
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    N.put(b.inputs["Base Color"], base)
    b.inputs["Roughness"].default_value = .36 if C["metal"] else .30
    b.inputs["Metallic"].default_value = C["metal"]
    b.inputs["Coat Weight"].default_value, b.inputs["Coat Roughness"].default_value = .3, .10
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], out.inputs[0])
    return N.m


def rim_line(side, n=96, lift=.004, k=1.0):
    out = []
    for i in range(n):
        a = 2 * math.pi * i / n
        r = reach(a) * k
        x = max(.004, CX + r * math.cos(a))
        out.append(face_point(*uv(side * x, CZ + r * math.sin(a)), lift))
    return out


def fittings(B, pal, enamel, brass, gold, steel, mend=.0075):
    """The beak, the rims' brass and the old mend."""
    wide, out, tip = K["beak"]
    slim = K["look"] == "owl_dark"
    horn = B.mat("horn", pal("paint", 13) if slim else pal("paint", 11), .3 if slim else .34, 0.0 if slim else 1.0, bump=.05, bscale=50,
                 wear=pal("paint", 9) if slim else pal("paint", 5), wscale=7, wamount=.62, grain=.15)
    if COLOUR and COLOURS[COLOUR]["beak"]:
        horn = B.mat("horn", COLOURS[COLOUR]["beak"], .32, .9, bump=.05, bscale=50, grain=.15)
    top, rows, P = CZ + .035, 40, []
    m = 25
    base = np.array([surface(0, max(top + (tip - top) * i / (rows - 1), .20)) for i in range(-12, rows + 12)])
    base = np.convolve(base, np.ones(25) / 25, "valid")               # (smooth over the vanes)
    for i in range(rows):
        t = i / (rows - 1)
        z = top + (tip - top) * (1 - (1 - t) ** 1.15)
        w = wide * (.30 + .70 * step(0, .55, t)) * math.sqrt(max(0.0, 1 - max(0.0, (t - .52) / .48) ** 2.2)) + .0006
        y0 = base[i] + .004
        h = .010 + out * (step(0, .72, t) ** 1.2) * (1 - .30 * step(.72, 1.0, t))
        for j in range(m):
            b = math.pi * j / (m - 1)
            P.append((-w * math.cos(b), y0 - h * math.sin(b) ** .85, z - .012 * math.sin(b) * step(.6, 1, t)))
    F = [(i * m + j, i * m + j + 1, (i + 1) * m + j + 1, (i + 1) * m + j) for i in range(rows - 1) for j in range(m - 1)]
    B.poly(P, F, horn, name="beak", smooth=True)
    for side in (-1, 1):                                          # two small nostrils, as a rivet's holes
        i = int(rows * .50)
        x, y, z = P[i * m + (m // 2) + side * 7]
        B.ball((x, y - .001, z), .0042, B.mat("hole", (20, 13, 10), .8), segs=12)
    for side in (-1, 1):
        if K["rings"]:
            B.tube(rim_line(side, 120, .013), .0066, brass, cyclic=True)
            for i in range(12):
                a = math.radians(15 + 30 * i)
                r = K["R"] * .865
                B.ball(face_point(*uv(side * (CX + r * math.cos(a)), CZ + r * math.sin(a)), .012), .0066, steel, segs=12)
        elif slim:
            line = [p for p, i in zip(rim_line(side, 160, .012), range(160)) if abs(p[0]) > .012]
            k = max(range(len(line)), key=lambda i: math.dist(line[i], line[i - 1]))
            B.tube(line[k:] + line[:k], .0055, brass)
    # it broke once, from the rim of one dish across the cheek, and was mended
    paths = (((.200, .305), (.212, .290), (.214, .268), (.232, .252), (.236, .236)), ((.214, .268), (.198, .256)))
    for path in paths:
        path = [(CX + (x - .143) * H["r"], CZ + (z - .362) * H["r"]) for x, z in path]
        B.tube([face_point(*uv(x, z), .014) for x, z in path], mend, brass)
