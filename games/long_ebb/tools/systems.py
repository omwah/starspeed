"""The seven pictures of the system page: each place of the Shoal as the tug arrives at it, built in
Blender, all in code. rooms.py runs these under the names `system_<place>`:

    blender --background --factory-startup --python tools/rooms.py -- system_harbour,system_slag tools/build --quick 2

and pictures.py reduces each render to pictures/systems/<place>.png (864 x 552, on the shared palette).
Every scene has one sun of the place's own colour in a sky of dust, the cold front of the Ebb somewhere
in that sky, and the place itself large before it. The peoples are told apart by their shapes: the
Vellid build soft lanterns, the Orrow angular smoking faces, the Sesh rings and long looping tails.
The camera sits at the origin and looks along +y; a scene is rendered at twice its final size.
"""
import math
import random

import bpy
from mathutils import Euler, Vector, noise as mnoise

import blend as B
from blend import pal

R = math.radians
SIZE = (864, 552)
RENDER = (SIZE[0] * 2, SIZE[1] * 2)
PLACES = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")


# ---------------------------------------------------------------------------------------------
# Node trees, written short


def c(ramp_name, step, k=1.0):
    """A palette colour as Blender's linear colour, `k` times as bright."""
    r, g, b, _ = B.lin(pal(ramp_name, step))
    return (r * k, g * k, b * k, 1.0)


def node(nt, kind, props=None, ins=None):
    """A node with its properties set and its inputs given values or joined to other nodes' outputs."""
    n = nt.nodes.new(kind)
    for k, v in (props or {}).items():
        setattr(n, k, v)
    for k, v in (ins or {}).items():
        if isinstance(v, bpy.types.NodeSocket):
            nt.links.new(v, n.inputs[k])
        elif n.inputs[k].type == "VECTOR" and len(v) == 4:
            n.inputs[k].default_value = v[:3]  # (a colour given where a vector is taken)
        else:
            n.inputs[k].default_value = v
    return n


def calc(nt, op, a, b=None, clamp=False):
    """A sum: `op` of a and b (numbers or outputs), kept within 0 to 1 with `clamp`."""
    ins = {0: a}
    if b is not None:
        ins[1] = b
    return node(nt, "ShaderNodeMath", {"operation": op, "use_clamp": clamp}, ins).outputs[0]


def dot(nt, a, direction):
    """How far the vector `a` lies along a fixed direction."""
    return node(nt, "ShaderNodeVectorMath", {"operation": "DOT_PRODUCT"}, {0: a, 1: tuple(direction)}).outputs["Value"]


def times(nt, colour, k):
    """A colour made `k` times as bright (k a number or an output)."""
    return node(nt, "ShaderNodeVectorMath", {"operation": "SCALE"}, {0: colour, 3: k}).outputs[0]


def plus(nt, a, b):
    """Two colours (or vectors) added."""
    return node(nt, "ShaderNodeVectorMath", {"operation": "ADD"}, {0: a, 1: b}).outputs[0]


def blend(nt, fac, a, b):
    """a where fac is 0, b where it is 1."""
    return node(nt, "ShaderNodeMix", {"data_type": "RGBA"}, {0: fac, 6: a, 7: b}).outputs[2]


def step(nt, value, lo, hi):
    """0 under lo, 1 over hi, smooth between."""
    return node(nt, "ShaderNodeMapRange", {"interpolation_type": "SMOOTHSTEP"},
                {"Value": value, "From Min": lo, "From Max": hi}).outputs[0]


def ramp_node(nt, fac, stops):
    """A colour ramp through (place, colour) stops, in rising order of place."""
    n = node(nt, "ShaderNodeValToRGB", None, {0: fac})
    els = n.color_ramp.elements
    els[0].position, els[0].color = stops[0]
    els[1].position, els[1].color = stops[-1]
    for pos, col in stops[1:-1]:
        els.new(pos).color = col
    return n


def ramp(nt, fac, stops):
    """The colour a ramp through the stops gives for `fac`."""
    return ramp_node(nt, fac, stops).outputs[0]


def tex(nt, vector, scale, detail=6.0, rough=0.6, distort=0.0):
    """Noise, 0 to 1."""
    return node(nt, "ShaderNodeTexNoise", None, {"Vector": vector, "Scale": scale, "Detail": detail,
                                                  "Roughness": rough, "Distortion": distort}).outputs[0]


def moved(nt, vector, by=(0, 0, 0), scale=(1, 1, 1)):
    """The coordinates shifted and stretched."""
    return node(nt, "ShaderNodeMapping", None, {"Vector": vector, "Location": tuple(by), "Scale": tuple(scale)}).outputs[0]


def warp(nt, vector, scale, amount):
    """The coordinates pushed about by noise, so that what is drawn with them is not regular."""
    push = node(nt, "ShaderNodeTexNoise", None, {"Vector": vector, "Scale": scale, "Detail": 3.0}).outputs[1]
    off = node(nt, "ShaderNodeVectorMath", {"operation": "SUBTRACT"}, {0: push, 1: (0.5, 0.5, 0.5)}).outputs[0]
    return plus(nt, vector, times(nt, off, amount))


def unit(v):
    """The direction of v, of length 1."""
    return Vector(v).normalized()


def new_tree(owner):
    """The empty node tree of a material or a world."""
    owner.use_nodes = True
    owner.node_tree.nodes.clear()
    return owner.node_tree


# ---------------------------------------------------------------------------------------------
# The sky, the sun and its light


def sky(sun_dir, sun, base, dust, dust2, seed, scale=1.5, glow=1.0, stars=1.0, strength=1.0, ebb=None,
        wide=5.0, murk=None):
    """Folds of dust lit by the place's sun, stars behind them, and the Ebb. `sun` is (ramp, steps): five
    steps of one ramp of the palette, dark to light, that the haze round the sun runs through, so that
    the lit dust is of the sun's own colour and nothing between. `ebb` is (direction, edge, softness):
    the sky goes cold and starless where it lies further that way than `edge`, in the three colours of
    `murk`, dark to light (None: the Ebb seen from far off, near black)."""
    w = bpy.data.worlds.new("sky")
    bpy.context.scene.world = w
    nt = new_tree(w)
    out = node(nt, "ShaderNodeOutputWorld")
    bg = node(nt, "ShaderNodeBackground", None, {1: strength})
    nt.links.new(bg.outputs[0], out.inputs[0])
    way = node(nt, "ShaderNodeTexCoord").outputs["Generated"]
    at = moved(nt, way, (seed, seed * 0.7, seed * 1.3))
    folds = tex(nt, at, scale, 9.0, 0.62, 1.3)
    col = ramp(nt, folds, [(0.34, base), (0.55, dust), (0.76, dust2)])
    # the sun in the dust: a wide wash that lights the folds, and a tight glare round the disc
    near = calc(nt, "MAXIMUM", dot(nt, way, unit(sun_dir)), 0.0)
    wash = calc(nt, "POWER", near, wide)
    name, steps = sun
    haze = ramp(nt, wash, [(0.0, c(name, steps[0])), (0.35, c(name, steps[1])), (0.7, c(name, steps[2])),
                           (0.93, c(name, steps[3])), (1.0, c(name, steps[4]))])
    # (the dust's own colour is let go dark before the sun's takes over, so that no third colour
    # comes of mixing them)
    col = times(nt, col, calc(nt, "SUBTRACT", 0.62, calc(nt, "MULTIPLY", step(nt, wash, 0.0, 0.3 / glow), 0.5)))
    thick = calc(nt, "ADD", calc(nt, "MULTIPLY", folds, 0.5), 0.6)
    col = blend(nt, calc(nt, "MULTIPLY", step(nt, wash, 0.04, 0.5 / glow), thick, True), col, haze)
    # stars: sparse, of several brightnesses, dimmed behind the thick dust
    cells = node(nt, "ShaderNodeTexVoronoi", None, {"Vector": at, "Scale": 150.0}).outputs["Distance"]
    points = ramp(nt, cells, [(0.0, (1, 1, 1, 1)), (0.045, (0, 0, 0, 1))])
    some = step(nt, tex(nt, at, 55.0, 2.0), 0.48, 0.72)
    clear = calc(nt, "SUBTRACT", 1.0, calc(nt, "MULTIPLY", step(nt, folds, 0.5, 0.8), 0.85))
    col = plus(nt, col, times(nt, points, calc(nt, "MULTIPLY", calc(nt, "MULTIPLY", some, clear), 1.6 * stars)))
    if ebb:
        direction, edge, soft = ebb
        rolls = tex(nt, moved(nt, way, (seed * 2.1, 3.0, seed)), 1.3, 9.0, 0.66, 0.5)
        far = calc(nt, "ADD", dot(nt, way, unit(direction)), calc(nt, "MULTIPLY", calc(nt, "SUBTRACT", rolls, 0.5), 0.42))
        under = step(nt, far, edge - soft, edge + soft)
        low, mid, high = murk or (c("steel", 0, 0.4), c("warden", 0), c("steel", 2))
        murk = ramp(nt, tex(nt, moved(nt, way, (4.0, seed, 9.0)), 3.0, 8.0, 0.7, 2.0), [(0.3, low), (0.6, mid), (0.85, high)])
        col = blend(nt, under, col, murk)
        # the front of the tide: a pale cold lip where the dust piles up before it
        lip = calc(nt, "MULTIPLY", under, calc(nt, "SUBTRACT", 1.0, under))
        col = plus(nt, col, times(nt, c("ice", 7), calc(nt, "MULTIPLY", lip, 0.9)))
    nt.links.new(col, bg.inputs[0])
    return w


def light_from(direction, strength, col, angle=0.03):
    """A sun lamp whose light comes from `direction` (the way to it from the scene)."""
    rot = (-Vector(direction)).to_track_quat("-Z", "Y").to_euler()
    return B.sun(rot, strength, col, angle)


def sun_disc(direction, col, size=0.03, strength=6.0, far=600.0):
    """The sun itself, far off the way `direction`: `size` is its radius over its distance."""
    at = unit(direction) * far
    o = B.ball(tuple(at), far * size, B.glow("sun", col, strength), segs=32)
    o.visible_shadow = False
    return o


def soft_mat(name, col_node_stops, strength, edge=1.5, grain=0.0, gscale=3.0):
    """Light with no hard edge: bright where the surface faces the eye, clear at its rim; the stops are
    (place along the shape, (r, g, b, alpha))."""
    m = bpy.data.materials.new(name)
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    co = node(nt, "ShaderNodeTexCoord")
    along = node(nt, "ShaderNodeSeparateXYZ", None, {0: co.outputs["UV"]}).outputs[0]
    cr = ramp_node(nt, along, col_node_stops)
    facing = node(nt, "ShaderNodeLayerWeight", None, {"Blend": 0.5}).outputs["Facing"]
    alpha = calc(nt, "MULTIPLY", cr.outputs[1], calc(nt, "POWER", calc(nt, "SUBTRACT", 1.0, facing, True), edge * 3.0))
    if grain:
        wisps = tex(nt, co.outputs["Object"], gscale, 5.0, 0.65, 0.6)
        alpha = calc(nt, "MULTIPLY", alpha, step(nt, wisps, 0.5 - grain * 0.5, 0.5 + grain * 0.5))
    mix = node(nt, "ShaderNodeMixShader", None, {0: alpha})
    nt.links.new(node(nt, "ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    nt.links.new(node(nt, "ShaderNodeEmission", None, {0: cr.outputs[0], 1: strength}).outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    return m


def ghost(o):
    """A thing of light only: it throws no shadow and is not seen in reflections."""
    o.visible_shadow = False
    o.visible_glossy = False
    o.visible_diffuse = False
    return o


def halo(loc, radius, col, strength=1.0, edge=2.0, scale=(1, 1, 1), peak=1.0):
    """A soft ball of glow, `peak` of the way to hiding what is in its middle."""
    r, g, b, _ = B.lin(col)
    m = soft_mat("halo", [(0.0, (r, g, b, peak)), (1.0, (r, g, b, peak))], strength, edge)
    return ghost(B.ball(loc, radius, m, scale=scale, segs=32))


def spline(points, count):
    """`count` + 1 places along a smooth curve through the points."""
    p = [Vector(q) for q in points]
    p = [p[0]] + p + [p[-1]]
    spans = len(points) - 1
    out = []
    for i in range(count + 1):
        f = i / count * spans
        k = min(int(f), spans - 1)
        t = f - k
        a, b_, c_, d = p[k:k + 4]
        out.append(0.5 * ((2 * b_) + (c_ - a) * t + (2 * a - 5 * b_ + 4 * c_ - d) * t * t + (3 * b_ - a - 3 * c_ + d) * t ** 3))
    return out


def soft_tube(points, radii, stops, strength=1.0, edge=1.5, grain=0.0, gscale=3.0, count=80, sides=20, name="plume"):
    """A tail, a plume or a beam: a tube through the points whose width follows `radii` and whose
    colour and clearness follow `stops` from its first end to its last."""
    path = spline(points, count)
    spans = len(points) - 1
    verts, faces = [], []
    normal = None
    for i, at in enumerate(path):
        tangent = (path[min(i + 1, count)] - path[max(i - 1, 0)]).normalized()
        normal = tangent.orthogonal() if normal is None else normal - tangent * normal.dot(tangent)
        normal.normalize()
        side = tangent.cross(normal)
        f = i / count * spans
        k = min(int(f), spans - 1)
        radius = radii[k] + (radii[k + 1] - radii[k]) * (f - k)
        for j in range(sides):
            a = 2 * math.pi * j / sides
            verts.append(tuple(at + (normal * math.cos(a) + side * math.sin(a)) * radius))
        if i:
            for j in range(sides):
                p, q = (i - 1) * sides, i * sides
                faces.append((p + j, p + (j + 1) % sides, q + (j + 1) % sides, q + j))
    o = B.poly(verts, faces, soft_mat(name, stops, strength, edge, grain, gscale), name=name, smooth=True)
    uv = o.data.uv_layers.new(name="along")
    for loop in o.data.loops:
        uv.data[loop.index].uv = ((loop.vertex_index // sides) / count, 0.5)
    return ghost(o)


def smoke(base, rise, drift, width, heat, length=1.0, seed=0, strength=1.0):
    """Forge smoke: lit by the fire at its foot, dark and thin as it drifts."""
    rnd = random.Random(seed)
    b, up, d = Vector(base), Vector(rise), Vector(drift)
    pts, radii = [], []
    for k in range(6):
        t = k / 5.0
        wob = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * width * 1.2 * t
        pts.append(tuple(b + up * (t * length) + d * (t * t * length) + wob))
        radii.append(width * (0.5 + 3.6 * t ** 0.8))
    r, g, bl, _ = B.lin(heat)
    dk = B.lin(pal("orrow", 2))
    gy = B.lin(pal("grey", 4))
    stops = [(0.0, (r, g, bl, 0.9)), (0.14, (r * 0.5, g * 0.3, bl * 0.25, 0.8)), (0.4, (dk[0], dk[1], dk[2], 0.6)),
             (1.0, (gy[0] * 0.5, gy[1] * 0.5, gy[2] * 0.5, 0.0))]
    return soft_tube(pts, radii, stops, strength, 1.2, 0.7, 0.9 / width, count=48, sides=16, name="smoke")


def gather(before, at, rot=(0, 0, 0), size=1.0, name="group"):
    """Moves, turns and sizes together everything made since `before` was noted."""
    root = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(root)
    for o in bpy.data.objects:
        if o not in before and o is not root and o.parent is None:
            o.parent = root
    root.location, root.rotation_euler = at, rot
    root.scale = (size, size, size) if isinstance(size, (int, float)) else size
    return root


def no_shadow(root):
    """Stops a gathered thing throwing a shadow on what is behind it."""
    for o in root.children_recursive:
        o.visible_shadow = False
    return root


def upright_on(normal):
    """The turn that stands a thing built along +z along `normal`."""
    return Vector(normal).to_track_quat("Z", "Y").to_euler()


# ---------------------------------------------------------------------------------------------
# Worlds and moons


def body_mat(name, stops, scale=3.0, seed=0.0, stretch=(1, 1, 1), distort=0.6, rough=0.85, bump=0.4, craters=0.0,
             cscale=7.0, metal=0.0, relief=1.0):
    """The ground of a world: folds of the stops' colours, rough, pocked by `craters`. Returns the
    material, its tree, its shader and its coordinates, for a scene to add its own light to."""
    m = bpy.data.materials.new(name)
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    bsdf = node(nt, "ShaderNodeBsdfPrincipled", None, {"Roughness": rough, "Metallic": metal})
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    at = moved(nt, node(nt, "ShaderNodeTexCoord").outputs["Object"], (seed, seed * 1.7, seed * 0.6), stretch)
    folds = tex(nt, at, scale, 9.0, 0.6, distort)
    colour = ramp(nt, folds, stops)
    height = folds
    if craters:
        bent = warp(nt, at, cscale * 0.7, 0.35 / cscale)
        pits = node(nt, "ShaderNodeTexVoronoi", None, {"Vector": bent, "Scale": cscale}).outputs["Distance"]
        small = node(nt, "ShaderNodeTexVoronoi", None, {"Vector": bent, "Scale": cscale * 3.1}).outputs["Distance"]
        floor = calc(nt, "MULTIPLY", step(nt, pits, 0.05, 0.4), step(nt, small, 0.0, 0.5))
        colour = times(nt, colour, calc(nt, "ADD", calc(nt, "MULTIPLY", floor, 0.55), 0.45))
        height = calc(nt, "ADD", calc(nt, "MULTIPLY", folds, 0.5),
                      calc(nt, "ADD", calc(nt, "MULTIPLY", step(nt, pits, 0.0, 0.42), craters),
                           calc(nt, "MULTIPLY", step(nt, small, 0.0, 0.4), craters * 0.4)))
    if bump:
        fine = tex(nt, at, scale * 9.0, 4.0, 0.7)
        height = calc(nt, "ADD", height, calc(nt, "MULTIPLY", fine, 0.12))
        bp = node(nt, "ShaderNodeBump", None, {"Strength": bump, "Distance": relief, "Height": height})
        nt.links.new(bp.outputs[0], bsdf.inputs["Normal"])
    nt.links.new(colour, bsdf.inputs["Base Color"])
    return m, nt, bsdf, at


def night_side(nt, light_dir, lo=0.05, hi=-0.25):
    """1 where a world is turned from its sun, 0 in its day."""
    facing = dot(nt, node(nt, "ShaderNodeNewGeometry").outputs["Normal"], unit(light_dir))
    return calc(nt, "SUBTRACT", 1.0, step(nt, facing, hi, lo))


def air(loc, radius, col, light_dir, strength=1.5, edge=3.0):
    """The thin lit rim of a world's air, on its day side."""
    m = bpy.data.materials.new("air")
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    facing = node(nt, "ShaderNodeLayerWeight", None, {"Blend": 0.5}).outputs["Facing"]
    day = step(nt, dot(nt, node(nt, "ShaderNodeNewGeometry").outputs["Normal"], unit(light_dir)), -0.35, 0.45)
    alpha = calc(nt, "MULTIPLY", calc(nt, "POWER", facing, edge), day, True)
    mix = node(nt, "ShaderNodeMixShader", None, {0: alpha})
    nt.links.new(node(nt, "ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    nt.links.new(node(nt, "ShaderNodeEmission", None, {0: B.lin(col), 1: strength}).outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    return ghost(B.ball(loc, radius, m, segs=96))


def crystal(at, size, m, rot=(0, 0, 0), sides=5, seed=0, squat=1.0):
    """A shard of ice: two unequal points on a crooked waist, flat faced."""
    rnd = random.Random(seed)
    pts = []
    for k in range(sides):
        a = 2 * math.pi * (k + rnd.uniform(-0.25, 0.25)) / sides
        r = rnd.uniform(0.2, 0.34) * squat
        pts.append((r * math.cos(a), r * math.sin(a), rnd.uniform(-0.15, 0.15)))
    pts += [(rnd.uniform(-0.1, 0.1), rnd.uniform(-0.1, 0.1), 1.0), (rnd.uniform(-0.1, 0.1), rnd.uniform(-0.1, 0.1), -0.7)]
    faces = []
    for k in range(sides):
        n = (k + 1) % sides
        faces += [(k, n, sides), (n, k, sides + 1)]
    o = B.poly(pts, faces, m, name="shard")
    o.location, o.rotation_euler, o.scale = at, rot, (size, size, size)
    return o


def ice_mat(name="ice", light=11, dark=6, glint=0.3):
    """Clean ice: pale, glassy, a little light of its own so that its shadowed faces stay blue."""
    m = bpy.data.materials.new(name)
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    at = node(nt, "ShaderNodeTexCoord").outputs["Object"]
    veins = tex(nt, at, 1.6, 4.0, 0.6, 0.3)
    col = ramp(nt, veins, [(0.3, c("ice", dark)), (0.6, c("ice", light)), (0.85, c("ice", 15))])
    bsdf = node(nt, "ShaderNodeBsdfPrincipled", None, {"Base Color": col, "Roughness": 0.2, "Metallic": 0.15,
                                                        "Emission Color": times(nt, col, 1.0), "Emission Strength": glint})
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m


# ---------------------------------------------------------------------------------------------
# What the three peoples build


def lantern_mat(name, lit=1.0, floors=9.0, seed=0.0):
    """A Vellid archive's wall: pale paper with the stacks' lamps showing through it floor by floor."""
    m = bpy.data.materials.new(name)
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    at = node(nt, "ShaderNodeTexCoord").outputs["Object"]
    rows = node(nt, "ShaderNodeTexWave", {"bands_direction": "Z"}, {"Vector": at, "Scale": floors}).outputs[0]
    floor_lit = step(nt, rows, 0.3, 0.55)
    patchy = step(nt, tex(nt, moved(nt, at, (seed, seed, seed), (1.0, 1.0, 4.0)), 2.2, 3.0), 0.3, 0.62)
    posts = step(nt, node(nt, "ShaderNodeTexWave", {"bands_direction": "X"}, {"Vector": at, "Scale": 7.0}).outputs[0], 0.12, 0.3)
    shine = calc(nt, "MULTIPLY", calc(nt, "MULTIPLY", floor_lit, posts), calc(nt, "ADD", calc(nt, "MULTIPLY", patchy, 0.8), 0.2))
    paper = ramp(nt, tex(nt, at, 9.0, 4.0), [(0.3, c("vellid", 10)), (0.7, c("vellid", 14))])
    warm = ramp(nt, shine, [(0.0, c("glow", 12, 0.25)), (0.5, c("glow", 19)), (1.0, c("glow", 26))])
    bsdf = node(nt, "ShaderNodeBsdfPrincipled", None, {"Base Color": paper, "Roughness": 0.7, "Emission Color": warm,
                                                        "Emission Strength": calc(nt, "MULTIPLY", shine, 3.2 * lit)})
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m


def lantern(at, height, rot=(0, 0, 0), tiers=3, lit=1.0, seed=0, plain=False):
    """A Vellid archive tower: lit bulbs of paper, one on another, ribbed and capped like a lantern.
    A `plain` one, for far off, is left without its ribs."""
    before = set(bpy.data.objects)
    dark = B.mat("lantern_rib", pal("vellid", 4), 0.6, 0.2)
    cap = B.mat("lantern_cap", pal("vellid", 7), 0.5, 0.3, grain=0.2)
    paper = lantern_mat("lantern_paper", lit, 9.0, seed * 3.7)
    radii = (0.17, 0.135, 0.1, 0.075)[:tiers]
    B.cyl((0, 0, 0.03), 0.16, 0.06, cap, verts=32, bevel=0.015)
    B.cyl((0, 0, 0.09), 0.07, 0.1, dark, verts=24)
    z = 0.12
    for k, r in enumerate(radii):
        tall = r * 1.45
        mid = z + tall
        B.ball((0, 0, mid), r, paper, scale=(1, 1, 1.45), segs=40)
        for f in () if plain else (-0.62, 0.0, 0.62):
            rr = r * math.sqrt(max(0.0, 1 - f * f)) * 1.01
            B.torus((0, 0, mid + f * tall), rr, r * 0.035, dark)
        for j in range(0 if plain else 6):
            a = j * math.pi / 3 + k * 0.5
            pts = [(r * 1.02 * math.cos(a) * math.sin(t), r * 1.02 * math.sin(a) * math.sin(t), mid - tall * math.cos(t))
                   for t in (0.25, 0.8, 1.57, 2.34, 2.9)]
            B.tube(pts, r * 0.03, dark)
        z = mid + tall * 0.92
        B.cyl((0, 0, z), r * 0.55, r * 0.22, cap, verts=24, bevel=r * 0.05)
        z += r * 0.08
    top = radii[-1]
    B.ball((0, 0, z + top * 0.1), top * 0.75, cap, scale=(1, 1, 0.55), segs=24)
    B.cyl((0, 0, z + top * 1.0), top * 0.1, top * 1.6, dark, r2=0.0, verts=12)
    B.ball((0, 0, z + top * 1.9), top * 0.16, B.glow("lantern_tip", pal("glow", 27), 6.0), segs=12)
    return gather(before, at, rot, height / (z + top * 2.0), "lantern")


def moth_craft(at, size, rot=(0, 0, 0), dihedral=0.5):
    """A Vellid courier: a folded sheet with two wings."""
    paper = B.mat("craft", pal("vellid", 14), 0.7, emit=0.15)
    shade = B.mat("craft_shade", pal("vellid", 9), 0.7)
    before = set(bpy.data.objects)
    for side in (-1, 1):
        B.poly([(0.5, 0, 0), (-0.5, 0, 0), (-0.25, side * 0.9, dihedral), (0.25, side * 0.55, dihedral * 0.6)], [(0, 1, 2, 3)],
               paper if side > 0 else shade, solid=0.02)
    B.poly([(0.6, 0, 0), (-0.55, 0, 0.0), (-0.5, 0, -0.18)], [(0, 1, 2)], shade, solid=0.04)
    B.ball((-0.55, 0, 0), 0.05, B.glow("craft_lamp", pal("glow", 24), 8.0), segs=8)
    return gather(before, at, rot, size, "moth")


def forge(at, size, rot=(0, 0, 0), heat=1.0, plume=None, seed=0, foot=0.4):
    """An Orrow forge-face: a wedge of iron wider at the brow than the chin, two slit eyes and a
    grated mouth lit from the fire inside, and stacks for horns. `plume` is (rise, drift, length)."""
    before = set(bpy.data.objects)
    iron = B.mat("forge_iron", pal("orrow", 5), 0.45, 0.8, bump=0.35, bscale=10, wear=pal("grey", 2), wscale=3.0,
                 wamount=0.52, grain=0.4)
    soot = B.mat("forge_soot", pal("grey", 2), 0.75, 0.4, bump=0.3, bscale=14)
    fire = B.glow("forge_fire", pal("glow", 18), 7.0 * heat)
    hot = B.glow("forge_hot", pal("glow", 24), 9.0 * heat)
    B.cyl((0, 0, 1.0), 0.78, 2.0, iron, verts=4, r2=1.12, rot=(0, 0, R(45)), smooth=False)
    B.box((0, 0.1, -0.12), (1.9, 1.7, 0.3), soot, 0.04)
    B.cyl((0, 0.1, -0.27 - foot / 2), 1.2, foot, iron, verts=4, r2=1.45, rot=(R(180), 0, R(45)), smooth=False)

    def face_y(z):
        """Where the face of the wedge is at height z."""
        return -(0.552 + 0.12 * z) - 0.01

    B.box((0, -0.12, 1.98), (1.86, 1.75, 0.26), soot, 0.03)
    B.box((0, face_y(1.78) - 0.06, 1.78), (1.5, 0.2, 0.16), soot, 0.02)
    for side in (-1, 1):
        B.box((side * 0.36, face_y(1.5) + 0.03, 1.5), (0.46, 0.1, 0.15), hot, rot=(0, side * R(16), 0))
        B.box((side * 0.38, face_y(1.66) - 0.04, 1.66), (0.6, 0.16, 0.1), soot, 0.02, rot=(0, side * R(16), 0))
        B.box((side * 0.62, face_y(1.0) - 0.03, 1.0), (0.14, 0.14, 1.5), soot, 0.02, rot=(0, side * R(-6), 0))
        B.cyl((side * 0.66, 0.2, 2.75), 0.24, 1.4, iron, verts=4, r2=0.15, rot=(0, side * R(8), R(45)), smooth=False)
        B.cyl((side * 0.76, 0.2, 3.46), 0.2, 0.1, soot, verts=4, rot=(0, side * R(8), R(45)), smooth=False)
        B.box((side * 0.76, 0.2, 3.5), (0.2, 0.2, 0.05), fire, rot=(0, side * R(8), 0))
        B.box((side * 1.05, 0.15, 0.55), (0.5, 1.0, 1.1), iron, 0.03, rot=(0, side * R(-18), 0))
    B.box((0, face_y(0.62) + 0.04, 0.62), (0.66, 0.1, 0.6), fire)
    for i in range(5):
        B.box((-0.26 + i * 0.13, face_y(0.62) - 0.02, 0.62), (0.045, 0.08, 0.64), soot)
    B.box((0, face_y(0.24) - 0.1, 0.24), (0.86, 0.3, 0.18), iron, 0.03)
    B.box((0, face_y(1.14) - 0.07, 1.16), (0.2, 0.22, 0.5), iron, 0.03, rot=(R(-10), 0, 0))
    B.cyl((0, 0.55, 3.0), 0.3, 2.2, iron, verts=4, r2=0.2, rot=(0, 0, R(45)), smooth=False)
    B.box((0, 0.55, 4.1), (0.28, 0.28, 0.05), fire)
    B.lamp((0, -1.3, 0.7), 60 * heat, pal("glow", 16), radius=0.3)
    if plume:
        rise, drift, length = plume
        for k, (sx, sy, sz, w) in enumerate(((0.76, 0.2, 3.5, 0.13), (-0.76, 0.2, 3.5, 0.13), (0, 0.55, 4.1, 0.17))):
            smoke((sx, sy, sz), rise, drift, w, pal("glow", 17), length * (1.0 + 0.25 * k), seed * 7 + k, 1.4)
    return gather(before, at, rot, size, "forge")


def riding_ring(at, size, rot=(0, 0, 0), tents=9, seed=0):
    """A Sesh riding-ring: three hoops one inside another, tents and lamps strung round the outer."""
    before = set(bpy.data.objects)
    rnd = random.Random(seed)
    rib = B.mat("ring_rib", pal("ice", 11), 0.4, 0.5, grain=0.2)
    cloth = (B.mat("tent_a", pal("sesh", 8), 0.85, bump=0.4, bscale=30, grain=0.4, emit=0.5, ecol=pal("sesh", 9)),
             B.mat("tent_b", pal("sesh", 10), 0.85, bump=0.4, bscale=30, grain=0.4, emit=0.6, ecol=pal("sesh", 11)),
             B.mat("tent_c", pal("sesh", 12), 0.85, bump=0.4, bscale=30, grain=0.3, emit=0.7, ecol=pal("sesh", 13)))
    lampm = B.glow("ring_lamp", pal("glow", 24), 7.0)
    bead = B.glow("ring_bead", pal("sesh", 15), 4.0)
    B.torus((0, 0, 0), 1.0, 0.022, rib)
    B.torus((0, 0, 0), 0.82, 0.016, rib, rot=(R(58), 0, 0))
    B.torus((0, 0, 0), 0.66, 0.013, rib, rot=(R(-50), R(30), 0))
    for k in range(tents):
        a = 2 * math.pi * (k + 0.2 * rnd.uniform(-1, 1)) / tents
        x, y = math.cos(a), math.sin(a)
        tall = rnd.uniform(0.24, 0.4)
        side = 1 if k % 2 else -1
        B.cyl((x, y, side * tall * 0.5), 0.12, tall, cloth[k % 3], verts=7, r2=0.0, rot=(0 if side > 0 else R(180), 0, a),
              smooth=False)
        B.ball((x * 1.0, y * 1.0, -side * 0.06), 0.03, lampm, segs=8)
    for k in range(24):
        a = 2 * math.pi * k / 24
        B.ball((0.82 * math.cos(a), 0.82 * math.sin(a) * math.cos(R(58)), 0.82 * math.sin(a) * math.sin(R(58))), 0.012, bead, segs=6)
    return gather(before, at, rot, size, "ring")


def comet(at, radius, tail, width, seed=0, strength=1.0, ion=None):
    """A comet: a lump of ice in its glow, a broad pale tail through the points of `tail` and, with
    `ion`, a thin bright one."""
    lump, _, bsdf, _ = body_mat("comet_ice", [(0.3, c("ice", 7)), (0.5, c("ice", 11)), (0.7, c("ice", 15))], 1.6, seed, bump=1.0,
                                 craters=1.0, cscale=2.2, rough=0.5, relief=0.4)
    bsdf.inputs["Emission Color"].default_value = c("ice", 9)
    bsdf.inputs["Emission Strength"].default_value = 0.35
    B.ball(at, radius, lump, scale=(1.0, 0.85, 0.8), rot=(seed, seed * 2, seed * 3), segs=32)
    halo(at, radius * 1.9, pal("sesh", 12), 1.0 * strength, 1.0, peak=0.22)
    n = len(tail)
    radii = [radius * (0.9 + (width - 0.9) * (k / (n - 1)) ** 0.8) for k in range(n)]
    a, b_, d = B.lin(pal("ice", 14)), B.lin(pal("sesh", 13)), B.lin(pal("sesh", 8))
    stops = [(0.0, (a[0], a[1], a[2], 0.0)), (0.04, (a[0], a[1], a[2], 0.95)), (0.25, (b_[0], b_[1], b_[2], 0.85)),
             (0.7, (d[0], d[1], d[2], 0.5)), (1.0, (d[0], d[1], d[2], 0.0))]
    soft_tube([at] + list(tail), [radius * 0.8] + radii, stops, 1.5 * strength, 1.0, 0.3, 0.35 / radius, count=140,
              name="tail")
    soft_tube([at] + list(tail), [radius * 0.5] + [r * 0.3 for r in radii],
              [(0.0, (a[0], a[1], a[2], 0.0)), (0.05, (a[0], a[1], a[2], 1.0)), (0.6, (a[0], a[1], a[2], 0.6)),
               (1.0, (b_[0], b_[1], b_[2], 0.0))], 1.7 * strength, 1.0,
              count=140, name="tail_core")
    if ion:
        s = B.lin(pal("signal", 13))
        soft_tube([at] + list(ion), [radius * 0.5] + [radius * (0.5 + 0.5 * k) for k in range(len(ion))],
                  [(0.0, (s[0], s[1], s[2], 0.9)), (0.5, (s[0], s[1], s[2], 0.35)), (1.0, (s[0], s[1], s[2], 0.0))],
                  1.6 * strength, 1.6, count=100, name="ion")


# ---------------------------------------------------------------------------------------------
# The ark and the tug


def ark(at, size, rot=(0, 0, 0)):
    """The Patient Hand as she lies at Harbour, crippled: the ship of ark.py (the cockpit's world and
    the model `ark` are the same one), so the wound amidships with its frames bare, the great ring with
    five of its twelve rim lamps, the sail furled on its mast, the four cold bells of her drive, the
    tug dock under her and the few windows still lit. She is built along +x with her mast along +z
    and her right side to -y, one unit her hull's radius."""
    import numpy as np

    import ark as A
    looks = {
        A.HULL: lambda col: B.mat("arkhull", col, 0.5, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 5), wscale=3,
                                  wamount=0.55),
        A.HULL_DARK: lambda col: B.mat("arkhull_dark", col, 0.55, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 4),
                                       wscale=3, wamount=0.6),
        A.PLATE: lambda col: B.mat("arkplate", col, 0.55, 0.6, bump=0.3, bscale=22, grain=0.4),
        A.BAND: lambda col: B.mat("arkband", col, 0.6, wear=pal("steel", 5), wscale=5, wamount=0.5, grain=0.3),
        A.STERN: lambda col: B.mat("arkstern", col, 0.6, wear=pal("steel", 5), wscale=4, wamount=0.5, grain=0.3),
        A.FRAME: lambda col: B.mat("arkframe", col, 0.6, wear=pal("grey", 3), wscale=9, wamount=0.55),
        A.FOIL: lambda col: B.mat("arkfoil", col, 0.3, 0.9, bump=0.5, bscale=40, grain=0.2),
        A.FOIL_DARK: lambda col: B.mat("arkfoil_dark", col, 0.3, 0.9, bump=0.5, bscale=40, grain=0.2),
    }
    parts = A.build(detail=3)
    kinds = []
    for kind in parts.mats:
        if kind not in kinds:
            kinds.append(kind)
    # (the model's axes are +x her left, +y up, +z forward, in units of A.K to the hull's radius)
    points = np.array(parts.tris).reshape(-1, 3)
    points = np.stack([points[:, 2] / A.K + A.MID, points[:, 0] / A.K, points[:, 1] / A.K], axis=1)
    before = set(bpy.data.objects)
    o = B.poly([tuple(float(v) for v in q) for q in points], [(3 * n, 3 * n + 1, 3 * n + 2) for n in range(len(parts.tris))],
               name="ark")
    for kind in kinds:
        how, ramp_name, place = kind
        first, count = B.PALETTE["ramps"][ramp_name]
        col = pal(ramp_name, int(round(place * (count - 1))))
        if how == "lamp":
            o.data.materials.append(B.glow("arklamp%d" % len(o.data.materials), col, 3.5))
        else:
            o.data.materials.append(looks.get(kind, lambda col_: B.mat("arkdark%d" % len(o.data.materials), col_, 0.85))(col))
    for n, face in enumerate(o.data.polygons):
        face.material_index = kinds.index(parts.mats[n])
    # round things are rounded: the corners are joined and only the sharp edges are kept
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=1e-5)
    bpy.ops.object.mode_set(mode="OBJECT")
    o.select_set(False)
    for face in o.data.polygons:
        face.use_smooth = True
    o.data.set_sharp_from_angle(angle=R(28))
    return gather(before, at, rot, size, "ark")


def tug(at, size, rot=(0, 0, 0), beam=6.0, burning=True):
    """The Marrow, her lamp thrown ahead of her along +x; her drive lit and its wake behind her if `burning`."""
    paint = B.mat("tugpaint", pal("paint", 9), 0.55, wear=pal("steel", 6), wscale=6, wamount=0.55, grain=0.3, bump=0.2)
    steel = B.mat("tugsteel", pal("steel", 7), 0.4, 0.8)
    dark = B.mat("tugdark", pal("grey", 2), 0.8)
    before = set(bpy.data.objects)
    B.box((0, 0, 0), (2.2, 1.0, 0.8), paint, 0.15)
    B.box((0.1, 0, 0.42), (1.3, 0.7, 0.12), steel, 0.04)
    B.box((1.2, 0, 0.1), (0.9, 0.8, 0.5), B.mat("canopy", pal("ice", 6), 0.1, 0.9, emit=0.6, ecol=pal("signal", 9)), 0.12)
    for dy in (-0.54, 0.54):
        B.box((-0.2, dy, -0.1), (1.5, 0.12, 0.3), steel, 0.04)
    B.cyl((0.2, 0, 0.75), 0.02, 0.6, steel, verts=8)
    B.ball((0.2, 0, 1.08), 0.06, B.glow("tugmast", pal("glow", 28), 14.0), segs=10)
    B.ball((0.6, -0.56, 0.1), 0.07, B.glow("tugport", pal("stop", 5), 14.0), segs=10)
    B.ball((0.6, 0.56, 0.1), 0.07, B.glow("tugstar", pal("go", 6), 14.0), segs=10)
    for dy in (-0.32, 0, 0.32):
        B.cyl((-1.3, dy, 0), 0.2, 0.5, steel, rot=(0, R(90), 0), r2=0.1)
        if burning:
            B.cyl((-1.56, dy, 0), 0.15, 0.04, B.glow("burn", pal("signal", 13), 12.0), rot=(0, R(90), 0))
    if burning:
        s = B.lin(pal("signal", 12))
        soft_tube([(-1.58, 0, 0), (-2.6, 0, 0), (-4.2, 0, 0)], [0.34, 0.22, 0.05],
                  [(0.0, (s[0], s[1], s[2], 0.85)), (1.0, (s[0], s[1], s[2], 0.0))], 3.0, 1.4, count=20, name="wake")
    # the lamp on her nose and what it throws
    B.cyl((1.68, 0, -0.18), 0.13, 0.08, dark, rot=(0, R(90), 0), verts=16)
    B.cyl((1.73, 0, -0.18), 0.1, 0.03, B.glow("tuglamp", pal("glow", 30), 30.0), rot=(0, R(90), 0), verts=16)
    g = B.lin(pal("glow", 28))
    soft_tube([(1.75, 0, -0.18), (1.75 + beam * 0.5, 0, -0.18), (1.75 + beam, 0, -0.18)], [0.1, 0.1 + beam * 0.09, 0.1 + beam * 0.18],
              [(0.0, (g[0], g[1], g[2], 0.5)), (0.3, (g[0], g[1], g[2], 0.14)), (1.0, (g[0], g[1], g[2], 0.0))], 1.6, 1.0,
              count=24, name="beam")
    spot = B.lamp((1.8, 0, -0.18), 9000, pal("glow", 28), radius=0.05, kind="SPOT", rot=(0, R(-90), 0))
    spot.data.spot_size = R(26)
    spot.data.spot_blend = 0.5
    return gather(before, at, rot, size, "tug")


# ---------------------------------------------------------------------------------------------
# The seven places


def done(samples=72):
    """The camera every place but Slag is seen with, and what rooms.py is to render."""
    bpy.context.scene.cycles.transparent_max_bounces = 32
    bpy.context.scene.cycles.max_bounces = 5
    B.camera((0, 0, 0), look=(0, 10, 0), lens=35.0)
    return dict(width=RENDER[0], height=RENDER[1], samples=samples)


def harbour():
    """Harbour: the ark lying crippled close before the world she lies at, a small dry world of
    straw-pale plains and darker uplands with one long rift and nothing built on it; her gold sun
    small and far off in a dark sky of stars and dust, and the tug coming in to the dock under her.
    (The world is the one of bodies.py's picture, seen from nearer the ark and not to its scale.)"""
    sun_dir = (-0.47, 1.0, 0.27)
    key = (-0.62, -0.5, 0.45)
    sky(sun_dir, ("glow", (3, 9, 15, 22, 29)), c("dust", 0), c("dust", 3), c("dust", 6), 3.0, scale=1.3, glow=1.0, wide=420.0,
        stars=2.6, ebb=((0.95, 1.0, 0.25), 0.95, 0.07))
    sun_disc(sun_dir, pal("glow", 29), 0.011, 7.0)
    # the world she lies at, behind her bow and her ring: its day side is the sun's
    centre, radius = Vector((22.5, 120.0, 6.0)), 31.0

    def straw(paint, grey):
        """A step of the world's ground: half the paint ramp's and half the grey's, so that the gold
        light leaves it straw and not orange."""
        return tuple((a + b) / 2 for a, b in zip(c("paint", paint), c("grey", grey)))

    m, nt, bsdf, _ = body_mat("harbour_world", [(0.4, c("paint", 7)), (0.47, straw(10, 8)), (0.53, straw(13, 12)), (0.72, straw(15, 15))],
                              0.05, 4.0, distort=0.9, bump=0.5, craters=0.12, cscale=0.07, relief=2.0)
    # (its night is to the right, away from the sun, as in the cockpit's picture of it: the lamps that
    # light the ark for the eye would leave next to none)
    ground = bsdf.inputs["Base Color"].links[0].from_socket
    night = night_side(nt, (-0.9, -0.2, 0.35), 0.3, -0.2)
    nt.links.new(times(nt, ground, calc(nt, "SUBTRACT", 1.0, calc(nt, "MULTIPLY", night, 0.93))), bsdf.inputs["Base Color"])
    B.ball(tuple(centre), radius, m, rot=(R(14), R(-12), 0), segs=160)
    air(tuple(centre), radius * 1.012, pal("glow", 19), (-0.9, -0.2, 0.35), 0.6, 5.0)
    # its long dry rift and the rift's two arms: dark trenches across the face it shows
    middle = Vector((-0.2, -0.9, 0.5)).normalized()
    runs = Vector((1.0, -0.3, -0.16))
    runs = (runs - runs.dot(middle) * middle).normalized()
    dark = B.mat("harbour_rift", pal("paint", 2), 0.95)

    def trench(start, way, reach, width, both, phase):
        side = start.cross(way)
        points = []
        for k in range(25):
            s = reach * ((2 * k / 24 - 1) if both else k / 24)
            taper = max(0.0, 1 - abs(s) / reach) ** 0.5
            wander = (0.05 * math.sin(s * 9.0 + phase) + 0.03 * math.sin(s * 23.0 + 2 * phase)) * taper
            way_out = (math.cos(s) * start + math.sin(s) * way + wander * side).normalized()
            # (a pipe sunk in the ground until only its top shows)
            points.append(tuple(centre + way_out * (radius - width * (1.1 - 0.4 * taper))))
        B.tube(points, width, dark, name="rift")

    trench(middle, runs, 1.0, 0.75, True, 0.0)
    for where, turn, reach, phase in ((-0.42, R(62), 0.34, 1.0), (0.3, R(-70), 0.28, 2.0)):
        start = (math.cos(where) * middle + math.sin(where) * runs).normalized()
        ahead = (math.cos(where) * runs - math.sin(where) * middle).normalized()
        trench(start, (math.cos(turn) * ahead + math.sin(turn) * start.cross(ahead)).normalized(), reach, 0.45, False, phase)
    ark((0.8, 19.0, -0.9), 1.08, rot=(R(10), R(-5), R(22)))
    tug((-2.9, 7.4, -1.55), 0.56, rot=(0, R(-8), R(70)), beam=20.0)
    light_from(key, 5.0, pal("glow", 26), 0.02)
    light_from((0.6, -0.8, -0.2), 0.6, pal("dust", 10), 0.3)
    return done()


def margin():
    """Margin: a Vellid copy house on a small pale moon, its lanterns lit, and the Ebb already tall
    in its sky."""
    sun_dir = (-0.36, 1.0, 0.035)
    sky(sun_dir, ("vellid", (3, 6, 9, 12, 15)), c("dust", 2), c("dust", 6), c("vellid", 9), 6.0, scale=1.4, glow=0.85,
        ebb=((0.9, 1.0, 0.42), 0.82, 0.13))
    sun_disc(sun_dir, pal("vellid", 15), 0.03, 6.0)
    centre, radius = Vector((1.5, 31.0, -36.6)), 33.0
    m, _, _, _ = body_mat("margin_moon", [(0.3, c("vellid", 5)), (0.5, c("vellid", 8)), (0.72, c("vellid", 11))], 0.3,
                               2.0, bump=1.0, craters=1.0, cscale=0.3, relief=2.5)
    B.ball(tuple(centre), radius, m, segs=160)
    rnd = random.Random(7)

    def stand(x, y, sink=0.03):
        """The place on the moon over (x, y), and the way up there."""
        dz = math.sqrt(radius * radius - (x - centre.x) ** 2 - (y - centre.y) ** 2)
        p = Vector((x, y, centre.z + dz))
        n = (p - centre).normalized()
        return p - n * sink, n

    towers = ((5.5, 22.0, 9.0, 4), (-3.5, 24.0, 5.6, 3), (0.8, 27.5, 4.6, 3), (10.5, 27.0, 5.2, 3), (-8.5, 28.0, 3.6, 3),
              (-13.0, 31.0, 3.0, 2), (3.5, 33.0, 3.4, 3), (15.0, 33.0, 3.2, 2), (-5.0, 34.0, 2.6, 2), (9.0, 37.0, 2.4, 2),
              (-18.0, 34.0, 2.2, 2), (20.0, 30.0, 2.6, 2))
    for k, (x, y, tall, tiers) in enumerate(towers):
        p, n = stand(x, y)
        # (a tower stands a little straighter than the ground under it, as a thing built does)
        lantern(tuple(p), tall, tuple(upright_on(n + Vector((0, 0, 1.2)))), tiers, 1.0, k + 1)
    # covered walks between the towers, and the copy house's low domes
    paper = B.mat("walk", pal("vellid", 11), 0.7, grain=0.3)
    for a, b_ in ((0, 2), (1, 2), (0, 3), (1, 4), (4, 5), (2, 6), (3, 7), (6, 9), (4, 8)):
        pa, na = stand(towers[a][0], towers[a][1])
        pb, nb = stand(towers[b_][0], towers[b_][1])
        mid, nm = stand((pa.x + pb.x) / 2, (pa.y + pb.y) / 2)
        B.tube([tuple(pa + na * 0.12), tuple(mid + nm * 0.2), tuple(pb + nb * 0.12)], 0.07, paper)
    for k in range(14):
        x, y = rnd.uniform(-14, 16), rnd.uniform(20, 36)
        p, n = stand(x, y, 0.0)
        r = rnd.uniform(0.18, 0.42)
        B.ball(tuple(p), r, lantern_mat("dome%d" % k, 0.8, 5.0, k), scale=(1, 1, 0.7), segs=24).rotation_euler = upright_on(n)
    for at_, size, turn in (((-5.5, 15, 1.6), 0.5, 30), ((-2.5, 21, 4.4), 0.42, 60), ((-9, 28, 5.2), 0.5, 10), ((12.5, 30, 6.5), 0.5, 140)):
        moth_craft(at_, size, rot=(R(12), R(-8), R(turn)), dihedral=0.55)
    light_from((-0.8, 0.25, 0.22), 3.6, pal("vellid", 15), 0.03)
    light_from((0.5, -0.8, 0.5), 0.5, pal("dust", 9), 0.4)
    return done()


def lectern():
    """Lectern: the library-world, its night side ruled with the lamps of the stacks, a necklace of
    archive lanterns round it and one of them close by."""
    sun_dir = (-0.47, 1.0, 0.25)
    light_dir = (-0.8, -0.25, 0.4)
    sky(sun_dir, ("vellid", (3, 6, 9, 12, 15)), c("dust", 1), c("dust", 5), c("vellid", 7), 9.0, scale=1.2, glow=0.9,
        ebb=((1.0, 0.8, -0.5), 0.93, 0.07))
    sun_disc(sun_dir, pal("vellid", 15), 0.03, 6.0)
    centre, radius = (5.6, 36.0, -2.2), 11.2
    m, nt, bsdf, at = body_mat("lectern_world", [(0.28, c("vellid", 6)), (0.45, c("vellid", 10)), (0.6, c("vellid", 13)),
                                                 (0.78, c("dust", 9))], 0.16, 4.0, stretch=(0.4, 0.4, 3.4), distort=1.1, bump=0.15)
    # the stacks: shelf on shelf of lamps over the night side, in the provinces the council has built on
    uv = node(nt, "ShaderNodeTexCoord").outputs["UV"]
    shelves = node(nt, "ShaderNodeTexBrick", {"offset": 0.5}, {"Vector": uv, "Color1": (1, 1, 1, 1), "Color2": (0.1, 0.1, 0.1, 1),
                                                                "Mortar": (0, 0, 0, 1), "Scale": 1.0, "Mortar Size": 0.0011,
                                                                "Bias": -0.45, "Brick Width": 0.006, "Row Height": 0.0065}).outputs[0]
    built = step(nt, tex(nt, at, 0.25, 5.0, 0.6, 0.5), 0.4, 0.58)
    night = night_side(nt, light_dir, 0.2, -0.2)
    lamps = times(nt, shelves, calc(nt, "MULTIPLY", built, night))
    nt.links.new(ramp(nt, lamps, [(0.0, (0, 0, 0, 1)), (0.4, c("glow", 17)), (1.0, c("glow", 26))]), bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 3.0
    B.ball(centre, radius, m, rot=(R(16), R(-20), R(8)), segs=160)
    air(centre, radius * 1.022, pal("vellid", 14), light_dir, 1.6, 3.0)
    # the necklace: lanterns in one orbit, tipped towards the eye
    tilt = (R(72), R(-14), 0)
    turn = Euler(tilt).to_matrix()
    for k in range(44):
        a = 2 * math.pi * k / 44
        p = Vector(centre) + turn @ Vector((math.cos(a), math.sin(a), 0)) * radius * 1.62
        size = 1.1 if k % 4 else 1.9
        no_shadow(lantern(tuple(p - Vector((0, 0, size * 0.5))), size, (0, 0, k * 0.7), 2 if k % 4 else 3, 1.6, k + 20, True))
    ring = B.torus(centre, radius * 1.62, 0.03, B.mat("thread", pal("vellid", 9), 0.5, emit=0.6, ecol=pal("vellid", 12)), rot=tilt)
    ring.visible_shadow = False
    # the near archive, and two more standing off
    no_shadow(lantern((-6.3, 14.5, -5.2), 9.6, (R(-4), R(5), R(20)), 4, 1.0, 3))
    B.lamp((-5.0, 12.0, -1.0), 500, pal("glow", 22), radius=1.0)
    no_shadow(lantern((-1.9, 24.0, 2.3), 3.4, (R(3), R(-6), R(50)), 3, 1.2, 5))
    no_shadow(lantern((-9.8, 30.0, -1.0), 3.6, (R(-3), R(8), R(80)), 3, 1.2, 8))
    for at_, size, t in (((-3.2, 11.0, 1.9), 0.3, 20), ((-1.6, 13.0, -2.6), 0.26, 70), ((1.5, 18.0, 4.5), 0.34, 35), ((-0.4, 16, 0.6), 0.2, 110)):
        moth_craft(at_, size, rot=(R(14), R(-10), R(t)), dihedral=0.55)
    light_from(light_dir, 3.8, pal("vellid", 15), 0.02)
    light_from((0.6, -0.7, -0.3), 0.35, pal("dust", 9), 0.4)
    return done()


def anvil():
    """Anvil: the Orrow's moon, hollowed, the forge fires showing in the hollow and through the
    cracks of its crust, a forge-face standing off it."""
    sun_dir = (0.5, 1.0, 0.27)
    light_dir = (0.8, -0.2, 0.45)
    sky(sun_dir, ("orrow", (2, 5, 8, 11, 14)), c("orrow", 0), c("dust", 4), c("orrow", 6), 12.0, scale=1.3, glow=0.9,
        ebb=((-1.0, 0.6, 1.0), 0.93, 0.07))
    sun_disc(sun_dir, pal("orrow", 15), 0.036, 7.0)
    centre, radius = Vector((2.6, 30.0, -0.6)), 9.4
    m, nt, bsdf, at = body_mat("anvil_crust", [(0.3, c("orrow", 2)), (0.5, c("orrow", 5)), (0.68, c("paint", 5)), (0.8, c("grey", 5))],
                               0.5, 3.0, bump=1.0, craters=0.9, cscale=0.7, rough=0.8, metal=0.3)
    # fire in the cracks of the crust
    edges = node(nt, "ShaderNodeTexVoronoi", {"feature": "DISTANCE_TO_EDGE"}, {"Vector": warp(nt, at, 0.35, 2.4),
                                                                              "Scale": 0.5}).outputs["Distance"]
    seam = calc(nt, "SUBTRACT", 1.0, step(nt, edges, 0.0, 0.024))
    live = step(nt, tex(nt, at, 0.16, 3.0), 0.42, 0.6)
    nt.links.new(ramp(nt, calc(nt, "MULTIPLY", seam, live), [(0.0, (0, 0, 0, 1)), (0.5, c("glow", 14)), (1.0, c("glow", 23))]),
                 bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 5.0
    moon = B.ball(tuple(centre), radius, m, rot=(R(10), R(30), 0), segs=128)
    # the hollow: a great bite out of the side that faces the eye, its walls terraced and hot
    wall = bpy.data.materials.new("anvil_hollow")
    wt = new_tree(wall)
    wout = node(wt, "ShaderNodeOutputMaterial")
    wat = node(wt, "ShaderNodeTexCoord").outputs["Object"]
    terraces = node(wt, "ShaderNodeTexWave", {"bands_direction": "Y"}, {"Vector": wat, "Scale": 0.42, "Distortion": 5.0,
                                                                       "Detail": 5.0}).outputs[0]
    hot = ramp(wt, terraces, [(0.0, c("orrow", 0)), (0.7, c("orrow", 2)), (0.88, c("glow", 9)), (0.97, c("glow", 17))])
    wb = node(wt, "ShaderNodeBsdfPrincipled", None, {"Base Color": c("orrow", 4), "Roughness": 0.85, "Emission Color": hot,
                                                      "Emission Strength": 1.5})
    wt.links.new(wb.outputs[0], wout.inputs[0])
    bite = centre + Vector((-3.4, -6.6, 1.4))
    cutter = B.ball(tuple(bite), 5.9, wall, segs=64)
    cutter.hide_render = True
    cutter.display_type = "WIRE"
    bo = moon.modifiers.new("hollow", "BOOLEAN")
    bo.operation, bo.object, bo.solver = "DIFFERENCE", cutter, "EXACT"
    if hasattr(bo, "material_mode"):
        bo.material_mode = "TRANSFER"
    # the fire at the bottom of it, the gantries across it, and the forge-faces round its floor
    heart = centre + Vector((-1.7, -2.6, 0.7))
    B.ball(tuple(heart), 2.1, B.glow("anvil_heart", pal("glow", 22), 5.0), segs=32)
    halo(tuple(heart), 4.6, pal("glow", 17), 1.6, 1.6)
    B.lamp(tuple(heart + Vector((-1.0, -2.5, 0.5))), 5000, pal("glow", 16), radius=1.5)
    iron = B.mat("anvil_iron", pal("grey", 3), 0.5, 0.8, bump=0.3, bscale=6)
    axis = (bite - centre).normalized()
    turn = axis.to_track_quat("Z", "Y").to_euler()
    for k, (r_, off) in enumerate(((5.3, 0.86), (4.3, 0.6), (3.2, 0.36))):
        o = B.cyl(tuple(centre + axis * (radius * off)), r_, 0.12, iron, rot=tuple(turn), verts=8, smooth=False)
        B.cut(o, tuple(centre + axis * (radius * off)), (0, 0, 2.0), round_radius=r_ - 0.22).rotation_euler = turn
    side = turn.to_matrix()
    for k, (a, r_, off, size) in enumerate(((0.5, 4.3, 0.6, 0.8), (2.5, 4.3, 0.6, 0.7), (4.4, 4.3, 0.6, 0.75), (1.5, 3.2, 0.36, 0.6),
                                            (3.6, 3.2, 0.36, 0.62), (5.6, 3.2, 0.36, 0.6))):
        p = centre + axis * (radius * off) + side @ Vector((math.cos(a) * r_, math.sin(a) * r_, 0.0))
        forge(tuple(p), size, tuple((-p).to_track_quat("-Y", "Z").to_euler()), 1.0, None, k, 0.9)
    # stacks along the hollow's lip, their smoke drawn off by the sun's wind
    drift = Vector((-2.4, 0.3, 1.1))
    rnd = random.Random(3)
    for k in range(9):
        a = k * 0.7 + 0.2
        rim = side @ Vector((math.cos(a), math.sin(a), 0))
        p = bite + (rim * 5.9 * 0.93 + axis * -1.6)
        n = (p - centre).normalized()
        p = centre + n * (radius + 0.05)
        B.cyl(tuple(p + n * 0.35), 0.16, 0.9, iron, rot=tuple(upright_on(n)), verts=4, r2=0.1, smooth=False)
        smoke(tuple(p + n * 0.8), tuple(n * 2.2), tuple(drift * rnd.uniform(0.8, 1.4)), 0.12, pal("glow", 17), rnd.uniform(1.0, 1.7), k, 1.3)
    # the near forge-face, turned a little to the eye, with the long smoke of its horns
    forge((-4.7, 14.5, -3.9), 1.5, (R(2), R(-3), R(22)), 1.0, ((0.2, 0.4, 2.6), (-1.6, 1.2, 1.4), 1.5), 4, 1.6)
    B.lamp((-5.2, 9.5, -1.5), 500, pal("orrow", 13), radius=1.0)
    light_from(light_dir, 4.2, pal("orrow", 14), 0.02)
    light_from((-0.6, -0.7, -0.2), 0.3, pal("dust", 8), 0.4)
    return done()


def slag_height(x, y, heaps):
    """The ground of Slag at (x, y): the heaps' cones over a rough flat, cut off below by the ice."""
    h = -1.0
    for hx, hy, tall, wide in heaps:
        d = math.hypot(x - hx, y - hy)
        h = max(h, tall * (1.0 - d / wide) if d < wide else -1.0)
    v = Vector((x * 0.22, y * 0.22, 0.0))
    rough = mnoise.noise(v) * 0.5 + mnoise.noise(v * 3.1) * 0.16 + mnoise.noise(v * 9.0) * 0.05
    return h + rough * (0.8 if h > -0.6 else 0.5) + 0.25


def slag():
    """Slag: the Orrow's ore ground under its dull red sun: heaps of slag still running, forge-faces
    smoking among them, and between the heaps the old ice nobody may take."""
    sun_dir = (-0.03, 1.0, 0.085)
    light_dir = (0.3, 0.8, 0.22)
    sky(sun_dir, ("orrow", (1, 4, 7, 10, 13)), c("orrow", 0), c("orrow", 3), c("dust", 5), 15.0, scale=1.2, glow=1.25, stars=0.7,
        ebb=((-1.0, 0.6, 0.55), 0.9, 0.1), wide=3.2)
    sun_disc(sun_dir, pal("orrow", 13), 0.04, 6.0)
    heaps = [(-7.5, 22.0, 6.4, 9.5), (6.5, 30.0, 8.6, 12.5), (-17.0, 42.0, 9.0, 14.0), (21.0, 46.0, 10.5, 15.0), (2.0, 60.0, 9.0, 15.0),
             (-30.0, 70.0, 13.0, 20.0), (34.0, 80.0, 14.0, 22.0), (-6.0, 92.0, 11.0, 19.0), (13.5, 17.5, 2.6, 4.2), (-14.0, 15.0, 2.2, 4.0)]
    level = 0.0
    nx, ny, x0, y0, sx, sy = 190, 240, -47.5, 1.5, 0.5, 0.5
    pts, faces = [], []
    for j in range(ny):
        for i in range(nx):
            x, y = x0 + i * sx, y0 + j * sy
            z = max(slag_height(x, y, heaps), level)
            pts.append((x, y, z - (x * x + y * y) / 900.0))
            if i and j:
                a = j * nx + i
                faces.append((a - nx - 1, a - nx, a, a - 1))
    # the ground's stuff by its height: glassy ice at the bottom, slag above it, fire near the tops
    m = bpy.data.materials.new("slag_ground")
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    pos = node(nt, "ShaderNodeNewGeometry").outputs["Position"]
    flat = moved(nt, pos, (0, 0, 0), (1, 1, 0))
    fall = node(nt, "ShaderNodeVectorMath", {"operation": "DOT_PRODUCT"}, {0: flat, 1: flat}).outputs["Value"]
    height = calc(nt, "ADD", node(nt, "ShaderNodeSeparateXYZ", None, {0: pos}).outputs[2], calc(nt, "DIVIDE", fall, 900.0))
    is_ice = calc(nt, "SUBTRACT", 1.0, step(nt, height, level + 0.02, level + 0.1))
    crack = node(nt, "ShaderNodeTexVoronoi", {"feature": "DISTANCE_TO_EDGE"}, {"Vector": warp(nt, pos, 0.35, 2.2),
                                                                              "Scale": 0.4}).outputs["Distance"]
    ice = ramp(nt, tex(nt, pos, 0.5, 6.0, 0.7, 1.0), [(0.3, c("ice", 7)), (0.5, c("ice", 11)), (0.7, c("ice", 14))])
    ice = blend(nt, calc(nt, "SUBTRACT", 1.0, step(nt, crack, 0.0, 0.03)), ice, c("ice", 5))
    cinder = ramp(nt, tex(nt, pos, 1.3, 8.0, 0.7, 0.6), [(0.3, c("grey", 1)), (0.5, c("orrow", 2)), (0.66, c("grey", 4)), (0.8, c("paint", 4))])
    runs = node(nt, "ShaderNodeTexVoronoi", {"feature": "DISTANCE_TO_EDGE"},
                {"Vector": warp(nt, moved(nt, pos, (3, 1, 0), (1, 1, 0.25)), 0.3, 2.6),
                                                                             "Scale": 0.45}).outputs["Distance"]
    molten = calc(nt, "MULTIPLY", calc(nt, "SUBTRACT", 1.0, step(nt, runs, 0.0, 0.06)),
                  calc(nt, "MULTIPLY", step(nt, height, 1.6, 5.0), step(nt, tex(nt, pos, 0.2, 2.0), 0.35, 0.6)))
    bsdf = node(nt, "ShaderNodeBsdfPrincipled", None, {
        "Base Color": blend(nt, is_ice, cinder, ice), "Roughness": blend(nt, is_ice, (0.9, 0.9, 0.9, 1), (0.42, 0.42, 0.42, 1)),
        "Metallic": calc(nt, "MULTIPLY", is_ice, 0.1),
        "Emission Color": ramp(nt, molten, [(0.0, (0, 0, 0, 1)), (0.5, c("glow", 14)), (1.0, c("glow", 23))]),
        "Emission Strength": 6.0})
    bp = node(nt, "ShaderNodeBump", None, {"Strength": 0.7, "Height": calc(nt, "MULTIPLY", tex(nt, pos, 3.0, 8.0, 0.75),
                                                                           calc(nt, "SUBTRACT", 1.0, is_ice))})
    nt.links.new(bp.outputs[0], bsdf.inputs["Normal"])
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    B.poly(pts, faces, m, name="slag_ground", smooth=True)

    def ground(x, y):
        """The height of the ground as it is built, the world's curve taken off."""
        return max(slag_height(x, y, heaps), level) - (x * x + y * y) / 900.0

    # ice standing out of the sheet, near and far
    icem = ice_mat("slag_ice", 12, 7, 0.22)
    rnd = random.Random(19)
    for cx, cy, n, big in ((-3.4, 6.2, 9, 1.5), (4.6, 8.5, 8, 1.2), (0.6, 13.0, 6, 0.9), (-9.0, 11.5, 7, 1.3), (9.5, 14.0, 5, 1.0),
                           (-1.0, 36.0, 8, 2.0), (13.0, 40.0, 7, 2.2), (-22.0, 26.0, 6, 1.8)):
        for k in range(n):
            x, y = cx + rnd.uniform(-1, 1) * big * 1.1, cy + rnd.uniform(-1, 1) * big * 1.1
            size = big * rnd.uniform(0.35, 1.0) * (1.2 if k == 0 else 0.7)
            crystal((x, y, ground(x, y) + size * 0.12), size, icem, (rnd.uniform(-0.45, 0.45), rnd.uniform(-0.45, 0.45), rnd.uniform(0, 6)),
                    rnd.choice((4, 5, 6)), rnd.randrange(999), 0.9)
    # the forges on the heaps' shoulders, their smoke leaning one way
    drift = (-2.6, 0.6, 0.5)
    for k, (x, y, size, turn, heat) in enumerate(((-6.6, 17.2, 1.5, -14, 1.0), (7.4, 22.4, 1.75, 16, 1.0), (-15.5, 34.0, 1.9, -20, 1.0),
                                                  (19.0, 37.0, 2.2, 24, 1.0), (-5.5, 50.5, 2.3, 4, 1.0), (-27.0, 56.0, 3.0, -18, 1.0),
                                                  (30.0, 64.0, 3.2, 20, 1.0))):
        forge((x, y, ground(x, y) + 0.3 * size), size, (0, 0, R(turn)), heat, ((0.0, 0.2, 2.6), drift, 1.9), 30 + k, 2.0)
    # the tops of the heaps: fresh pours, lighting the smoke that hangs over them
    for hx, hy, tall, wide in heaps[:8]:
        z = ground(hx, hy)
        B.lamp((hx, hy - 1.0, z + 1.2), 900 * tall, pal("glow", 15), radius=1.0)
        smoke((hx, hy, z - 0.2), (0.0, 0.0, tall * 0.7), tuple(Vector(drift) * tall * 0.5), tall * 0.07, pal("glow", 16), 1.0,
              int(hx * 7 + hy), 1.2)
    light_from(light_dir, 3.4, pal("orrow", 12), 0.03)
    light_from((-0.5, -0.6, 0.6), 1.1, pal("ice", 10), 0.5)
    bpy.context.scene.cycles.transparent_max_bounces = 32
    B.camera((0, 0, 2.5), look=(0.4, 10, 2.05), lens=30.0)
    return dict(width=RENDER[0], height=RENDER[1], samples=72)


def shepherd():
    """Shepherd: the Sesh home, which is no world: a herded comet held in a riding-ring, more rings
    behind, and the herd's long tails looped round the green sun."""
    sun_dir = (-0.2, 1.0, 0.1)
    light_dir = (-0.55, 0.35, 0.3)
    sky(sun_dir, ("sesh", (2, 5, 8, 11, 14)), c("dust", 0), c("sesh", 2), c("sesh", 5), 21.0, scale=1.25, glow=0.55,
        ebb=((1.0, 0.75, 0.6), 0.93, 0.08), wide=8.0)
    sun_disc(sun_dir, pal("sesh", 15), 0.032, 6.0)
    # the near comet in its ring, and its tail going away in one long loop about the sun
    at = (4.3, 12.5, -1.3)
    comet(at, 0.95, [(2.2, 15.0, 0.9), (-2.0, 20.0, 2.9), (-7.5, 28.0, 3.2), (-13.0, 42.0, 0.2), (-13.5, 60.0, -5.5), (-2.0, 78.0, -9.5),
                     (16.0, 92.0, -6.0), (26.0, 110.0, 6.0), (14.0, 128.0, 16.0), (-12.0, 140.0, 17.0)], 6.5, 1,
          ion=[(3.2, 16.0, -0.2), (1.0, 26.0, 1.2), (-3.0, 44.0, 3.4)])
    riding_ring(at, 3.5, (R(64), R(16), R(-24)), 11, 2)
    B.lamp((2.4, 9.5, 0.6), 300, pal("sesh", 13), radius=1.0)
    # kelp lines streaming from the ring, as the speakers of the Sesh are drawn
    g, g2 = B.lin(pal("sesh", 12)), B.lin(pal("sesh", 7))
    for k, (dx, dz, length) in enumerate(((2.6, 2.1, 5.0), (3.3, 0.4, 6.0), (2.9, -1.5, 4.4), (1.2, -3.0, 5.2))):
        pts = [(at[0] + dx, at[1], at[2] + dz)]
        for i in range(1, 6):
            pts.append((at[0] + dx + i * length * 0.16, at[1] + i * 0.5, at[2] + dz + 0.5 * math.sin(i * 1.7 + k) - i * 0.12))
        soft_tube(pts, [0.07, 0.11, 0.1, 0.09, 0.07, 0.02], [(0.0, (g[0], g[1], g[2], 0.9)), (1.0, (g2[0], g2[1], g2[2], 0.25))], 1.1, 0.5,
                  count=40, sides=8, name="kelp")
    # the herd: comets on their rounds, each tail a loop, and the riders' rings with them
    herd = (((-9.0, 40.0, 7.5), 0.8,
             [(-4.0, 44.0, 9.5), (4.0, 50.0, 9.0), (11.0, 58.0, 5.0), (12.0, 68.0, -1.0), (5.0, 76.0, -5.0), (-6.0, 80.0, -4.0)], 5.0),
            ((12.5, 46.0, -7.0), 0.9,
             [(7.0, 50.0, -9.5), (-2.0, 56.0, -10.0), (-10.0, 64.0, -7.0), (-13.0, 74.0, -1.0), (-8.0, 84.0, 4.0), (2.0, 90.0, 5.0)], 5.0),
            ((-3.2, 30.0, -6.2), 0.5, [(-7.0, 33.0, -5.6), (-11.5, 38.0, -3.0), (-12.5, 45.0, 0.5), (-9.0, 52.0, 3.0)], 4.0),
            ((14.5, 70.0, 12.0), 1.1, [(8.0, 74.0, 15.0), (-2.0, 80.0, 15.5), (-12.0, 88.0, 12.0), (-17.0, 98.0, 5.0)], 5.0),
            ((-17.0, 55.0, -9.5), 0.8, [(-21.0, 58.0, -6.0), (-22.0, 64.0, -1.0), (-19.0, 72.0, 3.0), (-13.0, 80.0, 5.0)], 4.5))
    for k, (p, r, tail, wide) in enumerate(herd):
        comet(p, r, tail, wide, k + 2, 0.9)
        riding_ring(p, r * 3.0, (R(60 + k * 23), R(20 * k), R(k * 50)), 7, k + 5)
    # riders: small bright skiffs strung along the near tail
    skiff = B.glow("skiff", pal("sesh", 15), 9.0)
    w = B.lin(pal("signal", 13))
    for k, (p, way) in enumerate((((1.6, 14.5, 3.0), (1, 0, 0.3)), ((-0.6, 17.0, 4.3), (1, 0.2, 0.15)), ((-3.8, 20.0, 4.9), (1, 0, -0.1)),
                                  ((-6.6, 25.0, 4.8), (0.9, 0, -0.4)), ((1.2, 10.5, -2.9), (-1, 0.2, 0.2)), ((-1.8, 12.0, -3.4), (-1, 0, 0.35)),
                                  ((6.0, 11.0, 2.6), (0.6, 0, 0.8)))):
        p, way = Vector(p), unit(way)
        B.ball(tuple(p), 0.05, skiff, segs=8)
        soft_tube([tuple(p), tuple(p - way * 0.5), tuple(p - way * 1.3)], [0.045, 0.03, 0.008],
                  [(0.0, (w[0], w[1], w[2], 0.9)), (1.0, (w[0], w[1], w[2], 0.0))], 2.0, 0.6, count=12, sides=8, name="skiff_wake")
    light_from(light_dir, 3.6, pal("sesh", 14), 0.03)
    light_from((0.6, -0.7, 0.3), 0.6, pal("ice", 10), 0.4)
    return done()


def lowwater():
    """Lowwater: nobody's. A world of cracked ice with its broken ring, the free ice drifting close,
    and the Ebb over half the sky, the sun already going into it."""
    sun_dir = (0.33, 1.0, 0.2)
    light_dir = (0.85, 0.12, 0.42)
    sky(sun_dir, ("ice", (2, 5, 8, 11, 14)), c("warden", 0), c("dust", 3), c("warden", 5), 27.0, scale=1.3, glow=0.75, stars=1.1,
        ebb=((0.55, 0.8, 0.75), 0.74, 0.14))
    sun_disc(sun_dir, pal("ice", 14), 0.026, 4.0)
    centre, radius = (-6.4, 34.0, -5.6), 12.5
    m, nt, bsdf, at = body_mat("lowwater_world", [(0.3, c("ice", 6)), (0.48, c("ice", 10)), (0.62, c("ice", 13)), (0.8, c("ice", 15))],
                               0.2, 6.0, distort=0.4, bump=0.4, rough=0.45)
    bent = warp(nt, at, 0.5, 3.0)
    edges = node(nt, "ShaderNodeTexVoronoi", {"feature": "DISTANCE_TO_EDGE"}, {"Vector": bent, "Scale": 0.3}).outputs["Distance"]
    fine = node(nt, "ShaderNodeTexVoronoi", {"feature": "DISTANCE_TO_EDGE"}, {"Vector": warp(nt, at, 1.4, 1.2), "Scale": 1.0}).outputs["Distance"]
    rift = calc(nt, "MAXIMUM", calc(nt, "SUBTRACT", 1.0, step(nt, edges, 0.0, 0.045)),
                calc(nt, "MULTIPLY", calc(nt, "SUBTRACT", 1.0, step(nt, fine, 0.0, 0.03)),
                     calc(nt, "MULTIPLY", step(nt, tex(nt, at, 0.3, 2.0), 0.4, 0.6), 0.6)))
    base = bsdf.inputs["Base Color"].links[0].from_socket
    nt.links.new(blend(nt, rift, base, c("warden", 4)), bsdf.inputs["Base Color"])
    B.ball(centre, radius, m, rot=(R(20), R(10), 0), segs=160)
    air(centre, radius * 1.018, pal("ice", 12), light_dir, 1.1, 3.5)
    # the ring: ice in a thin band, tipped, broken into arcs
    turn = Euler((R(76), R(18), 0)).to_matrix()
    icem = ice_mat("lowwater_ice", 12, 6, 0.3)
    rnd = random.Random(23)
    for k in range(800):
        a = rnd.uniform(0, 2 * math.pi)
        if math.sin(a * 3.0 + 0.6) < -0.55:
            continue
        r = radius * rnd.choice((1.5, 1.58, 1.66, 1.8, 1.86)) + rnd.uniform(-0.25, 0.25)
        p = Vector(centre) + turn @ Vector((r * math.cos(a), r * math.sin(a), rnd.uniform(-0.08, 0.08)))
        crystal(tuple(p), rnd.uniform(0.1, 0.4), icem, (rnd.uniform(0, 6), rnd.uniform(0, 6), 0), rnd.choice((4, 5)), k, 1.2)
    # the free ice: five bergs near the eye, and their crumbs
    for k, (p, size, rot) in enumerate((((4.2, 9.0, -1.3), 2.5, (0.5, -0.5, 0.3)), ((0.3, 14.0, 2.4), 1.5, (-0.4, 0.5, 1.0)),
                                        ((8.3, 16.0, 2.6), 1.9, (0.2, 0.9, 2.0)), ((-3.6, 11.0, -3.0), 1.3, (1.9, 0.3, 0.4)),
                                        ((2.2, 21.0, -3.6), 1.6, (-0.7, -0.4, 3.0)))):
        crystal(p, size, icem, rot, 6 if k % 2 else 5, 50 + k, 1.25)
        for j in range(9):
            q = Vector(p) + Vector((rnd.uniform(-1, 1), rnd.uniform(-0.6, 0.6), rnd.uniform(-1, 1))) * size * 1.5
            crystal(tuple(q), size * rnd.uniform(0.06, 0.2), icem, (rnd.uniform(0, 6), rnd.uniform(0, 6), 0), 4, 300 + k * 10 + j)
    light_from(light_dir, 3.0, pal("ice", 13), 0.02)
    light_from((-0.6, -0.6, -0.3), 0.3, pal("warden", 8), 0.5)
    return done()


SCENES = {"system_" + _n: _f for _n, _f in zip(PLACES, (harbour, margin, lectern, anvil, slag, shepherd, lowwater))}
