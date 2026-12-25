"""The seven pictures of the system page: each place of the Shoal as the tug arrives at it, built in
Blender, all in code. rooms.py runs these under the names `system_<place>`:

    blender --background --factory-startup --python tools/rooms.py -- system_harbour,system_slag tools/build --quick 2

and pictures.py reduces each render to pictures/systems/<place>.png (864 x 552, on the shared palette).
Every place but Harbour shows its world and its sun as the cockpit shows them: system_bodies.py works
the two out large with the cockpit's own sums and writes them to the build folder, which has to be run
first (python3 tools/system_bodies.py . tools/build), and the scene stands them square to the eye
(`world_of`, `sun_of`), the sun to the left of the world as the cockpit has it. Harbour's world is
built here, with the ark of ark_mk2.py before it. How large a world and a sun are drawn follows the game's
numbers (SCALE), not to scale: a world's radius goes as its number to the power WORLD_POWER, so that
the giant fills the frame and the comet is still seen, and a sun's face goes as its number.
Every scene has one sun of the place's own colour in a sky of dust, the cold front of the Ebb somewhere
in that sky, and the place itself large before it. The peoples are told apart by their shapes: the
Vellid build soft lanterns, the Orrow angular smoking faces, the Sesh rings and long looping tails.
The camera sits at the origin and looks along +y; a scene is rendered at twice its final size.
"""
import functools
import math
import os
import random
import sys

import bpy
from mathutils import Euler, Vector, noise as mnoise

import blend as B
from blend import pal

R = math.radians
SIZE = (864, 552)
RENDER = (SIZE[0] * 2, SIZE[1] * 2)
PLACES = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
# Where system_bodies.py has written the worlds and the suns: the folder the renders go to.
BUILD = (os.path.abspath(sys.argv[sys.argv.index("--") + 2]) if "--" in sys.argv
         else os.path.join(os.path.dirname(os.path.abspath(__file__)), "build"))
# How large each place's world and sun are in the game: the world's radius in Harbour's world's, and
# the sun's number.
SCALE = {"harbour": (1.0, 100), "margin": (0.3, 60), "lectern": (9.0, 90), "anvil": (1.0, 80), "slag": (0.7, 140),
         "shepherd": (0.02, 85), "lowwater": (0.6, 50)}
# Harbour's page sets the measure: its world's radius over its distance, and its sun's.
HARBOUR_WORLD = 31.0 / 120.0
HARBOUR_SUN = 0.011
WORLD_POWER = 0.25
FAR = 100.0               # how far off the eye a world's picture stands
# The share of its picture's half side that a world's own ball takes (bodies.py), and a sun's face (suns.py).
BALL = {"margin": 0.8, "lectern": 0.6, "anvil": 0.76, "slag": 0.8, "shepherd": 0.22, "lowwater": 0.5}
SUN_FACE = {"margin": 0.3, "lectern": 0.42, "anvil": 0.5, "slag": 0.6, "shepherd": 0.38, "lowwater": 0.32}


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


def forge_station(at, size, rot=(0, 0, 0), heat=1.0, drift=(0.0, 0.25, 0.5), length=1.0, seed=0):
    """The Orrow's forge, a station: the one of stations.py (the model `anvil_station` is the same one), so
    the eight-sided hooped shaft, the crucible amidships with its belt of heat, the great ring round it on
    three spokes with a hearth at each spoke's end, six radiator panels and three stacks aft, the furnace's
    open bell astern, four ore tanks and the forged head forward, and the tug dock on its boom. Smoke
    leaves the three stacks and the three hearths and goes off the way `drift` (the station's own axes).
    It is built along +x with its up along +z, one unit its model's."""
    import numpy as np

    import stations as T
    iron = dict(bump=0.3, bscale=14, wear=pal("grey", 2), wscale=4.0, wamount=0.5, grain=0.4)
    looks = {
        T.IRON: lambda col: B.mat("forge_iron", col, 0.5, 0.8, **iron),
        T.IRON_DARK: lambda col: B.mat("forge_iron_dark", col, 0.55, 0.8, **iron),
        T.IRON_PLATE: lambda col: B.mat("forge_plate", col, 0.45, 0.8, bump=0.3, bscale=20, grain=0.4),
        T.FORGED: lambda col: B.mat("forge_forged", col, 0.5, 0.7, bump=0.35, bscale=10, wear=pal("grey", 2), wscale=3.0,
                                    wamount=0.45, grain=0.4),
        T.FORGED_DARK: lambda col: B.mat("forge_forged_dark", col, 0.55, 0.7, bump=0.35, bscale=10, wear=pal("grey", 2),
                                         wscale=3.0, wamount=0.5, grain=0.4),
        T.FORGED_HOT: lambda col: B.mat("forge_forged_hot", col, 0.5, 0.6, bump=0.3, bscale=10, grain=0.3, emit=0.5),
        T.SOOT: lambda col: B.mat("forge_soot", col, 0.8, 0.3, bump=0.3, bscale=14),
    }
    glows = {T.HEAT: 6.0, T.HEARTH: 8.0, T.EMBER: 3.0, T.FORGE_LAMP: 6.0, T.DOCK_LAMP: 6.0}
    parts = T.build("anvil", detail=3)
    kinds = []
    for kind in parts.mats:
        if kind not in kinds:
            kinds.append(kind)
    # (the model's axes are +x its left, +y up, +z along its spine)
    points = np.array(parts.tris).reshape(-1, 3)
    points = np.stack([points[:, 2], points[:, 0], points[:, 1]], axis=1)
    before = set(bpy.data.objects)
    o = B.poly([tuple(float(v) for v in q) for q in points], [(3 * n, 3 * n + 1, 3 * n + 2) for n in range(len(parts.tris))],
               name="forge_station")
    for kind in kinds:
        how, ramp_name, place = kind[:3]
        first, count = B.PALETTE["ramps"][ramp_name]
        col = pal(ramp_name, int(round(place * (count - 1))))
        if how in ("lamp", "fire"):
            o.data.materials.append(B.glow("forgelamp%d" % len(o.data.materials), col, glows.get(kind, 5.0) * heat))
        else:
            o.data.materials.append(looks.get(kind, lambda col_: B.mat("forgedark%d" % len(o.data.materials), col_, 0.85))(col))
    for n, face in enumerate(o.data.polygons):
        face.material_index = kinds.index(parts.mats[n])
    # the fire's light on what is about it: the crucible's belt, the furnace's bell, the three hearths
    B.lamp((-0.035, 0.0, 0.0), 14 * heat, pal("glow", 16), radius=0.26)
    B.lamp((-1.0, 0.0, 0.0), 8 * heat, pal("glow", 18), radius=0.1)
    for k, (base, way) in enumerate(parts.vents):
        base = Vector((float(base[2]), float(base[0]), float(base[1])))
        way = Vector((float(way[2]), float(way[0]), float(way[1])))
        hearth = k < 3
        smoke(tuple(base), tuple(way * (0.4 if hearth else 0.3)), drift, 0.036 if hearth else 0.028, pal("glow", 17),
              length * (1.0 + 0.2 * (k % 3)), seed * 7 + k, 3.0)
    return gather(before, at, rot, size, "forge_station")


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


def ark(at, size, rot=(0, 0, 0), sails=False, mended=False, change=None, lamp=None, shine=0.0, loans=()):
    """The Patient Hand: the ship of ark_mk2.py (the cockpit's disc of her and the model `ark` are the same
    one). As she lies at Harbour, crippled: the hull of decks with its rows of windows, few of them lit, the
    wound open on her decks and her bare frames, the airlock in her right flank, the great ring with five of
    its twelve rim lamps and her four sails stowed in it, the four cold bells of her drive. `sails` spreads
    the four sails out of the ring, their bands giving `shine` of light of their own; `mended` plates the
    wound over; `loans` are those brought home to her, with what each puts on her; `change(parts)` may alter what the builder gave before the mesh is made; `lamp` is the
    (colour, strength) every lamp of hers is given in place of its own (a colour of None: its own; the dome keeps
    its strength, or its lilac burns out). She is built along +x with her up
    along +z and her right side to -y, one unit ark.py's K, her middle the middle of her length."""
    import numpy as np

    import ark as A
    import ark_mk2 as A2
    looks = {
        A.HULL: lambda col: B.mat("arkhull", col, 0.5, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 5), wscale=3,
                                  wamount=0.55),
        A.HULL_DARK: lambda col: B.mat("arkhull_dark", col, 0.55, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 4),
                                       wscale=3, wamount=0.6),
        A.PLATE: lambda col: B.mat("arkplate", col, 0.55, 0.6, bump=0.3, bscale=22, grain=0.4),
        A2.HATCH: lambda col: B.mat("arkhatch", col, 0.55, 0.6, bump=0.3, bscale=22, grain=0.4),
        A2.DECK: lambda col: B.mat("arkdeck", col, 0.6, 0.5, grain=0.3),
        A.BAND: lambda col: B.mat("arkband", col, 0.6, wear=pal("steel", 5), wscale=5, wamount=0.5, grain=0.3),
        A2.HOUSING: lambda col: B.mat("arkhousing", col, 0.6, wear=pal("steel", 5), wscale=5, wamount=0.4, grain=0.3),
        A.FRAME: lambda col: B.mat("arkframe", col, 0.6, wear=pal("grey", 3), wscale=9, wamount=0.55),
        A2.BATTEN: lambda col: B.mat("arkbatten", col, 0.6),
        A2.PATCH: lambda col: B.mat("arkpatch", col, 0.6, 0.4, bump=0.3, bscale=22, grain=0.4),
        A2.PATCH_B: lambda col: B.mat("arkpatch_b", col, 0.6, 0.4, bump=0.3, bscale=22, grain=0.4),
        A2.DOME_FRAME: lambda col: B.mat("arkdomeframe", col, 0.5, 0.4),
        A2.HARNESS: lambda col: B.mat("arkharness", col, 0.5, emit=0.35, ecol=col),
        A2.HARNESS_RING: lambda col: B.mat("arkharnessring", col, 0.4, 0.7),
    }
    parts = A2.build(detail=3, sails=sails, mended=mended, loans=loans)
    if change:
        change(parts)
    kinds = []
    for kind in parts.mats:
        if kind not in kinds:
            kinds.append(kind)
    # (the model's axes are +x her left, +y up, +z forward, in units of A.K)
    points = np.array(parts.tris).reshape(-1, 3)
    points = np.stack([points[:, 2] / A.K, points[:, 0] / A.K, points[:, 1] / A.K], axis=1)
    before = set(bpy.data.objects)
    o = B.poly([tuple(float(v) for v in q) for q in points], [(3 * n, 3 * n + 1, 3 * n + 2) for n in range(len(parts.tris))],
               name="ark")
    for kind in kinds:
        how, ramp_name, place = kind
        first, count = B.PALETTE["ramps"][ramp_name]
        col = pal(ramp_name, int(round(place * (count - 1))))
        if how == "lamp":
            o.data.materials.append(B.glow("arklamp%d" % len(o.data.materials), lamp[0] if lamp and lamp[0] else col,
                                           lamp[1] if lamp and kind != A2.DOME else 3.5))
        elif kind == A2.FORGED_WELD:
            o.data.materials.append(B.glow("arkweld", col, 4.0))
        elif how == "fire":
            # (a band of a spread sail: foil that gives back the sun and a little light of its own)
            o.data.materials.append(B.mat("arksail%d" % len(o.data.materials), col, 0.35, 0.85, bump=0.4, bscale=9,
                                          grain=0.25, emit=0.35 + shine, ecol=col))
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


# How each part of the tug's model is seen, by the name of its colour (tools/ships_colours.json): painted
# plate (roughness, how much of it is worn to `wear`), bare metal (roughness, metal) or a light (strength).
TUG_LOOKS = {
    "tug_paint": ("paint", 0.55, 0.5), "tug_rust": ("paint", 0.7, 0.62), "human_white": ("paint", 0.5, 0.6),
    "human_hazard": ("paint", 0.5, 0.62), "human_signal": ("paint", 0.5, 0.66),
    "tug_steel": ("metal", 0.4, 0.8), "human_grey": ("metal", 0.5, 0.6), "human_dark": ("metal", 0.7, 0.3),
    "tug_tank": ("metal", 0.3, 0.7),
    "tug_cabin": ("light", 1.4), "tug_burn": ("light", 4.0), "tug_core": ("light", 2.5), "tug_go": ("light", 5.0),
    "human_lamp": ("light", 2.2),
}
TUG_LENGTH = 43.3  # the model's, in metres (tools/models.md)


# In the model's own metres and axes (+x her left, +y up, +z forward): her two searchlights, on the wheelhouse's
# roof, and the throats of the three bells she has.
TUG_SEARCHLIGHTS = ((3.3, 6.9, 21.1), (-3.3, 6.9, 21.1))
TUG_BELLS = ((6.3, 1.1, -19.9), (2.1, 1.1, -19.9), (-2.1, 1.1, -19.9))


def marrow(at, size, rot=(0, 0, 0), burning=True):
    """The Marrow: the game's own model of her (models/tug.glb, built by ships.py), each part in its own colour:
    the hull on its two keels with the launch tunnel between them, the engine house aft with the drive's drum on
    its back and the three bells astern, the wheelhouse over the bow. Her plates are painted and worn, her metal
    is bare, and her glass, her lamps, her drive (if `burning`) and her power casing give light. She is built along
    +x with her up along +z and her left side to +y, her middle the model's (her centre of mass), and is `size` long."""
    import glb_read
    before = set(bpy.data.objects)
    k = 1.0 / TUG_LENGTH
    for part in glb_read.read(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models", "tug.glb")):
        name = part["name"]
        col = tuple(int(round(v * 255)) for v in part["colour"])
        look = TUG_LOOKS.get(name, ("paint", 0.6, 0.6))
        if name == "tug_burn" and not burning:
            m = B.mat(name, pal("grey", 2), 0.8)
        elif look[0] == "light":
            m = B.glow(name, col, look[1])
        elif look[0] == "metal":
            m = B.mat(name, col, look[1], look[2], bump=0.15, bscale=40, grain=0.25)
        else:
            m = B.mat(name, col, look[1], wear=pal("steel", 5), wscale=5, wamount=look[2], bump=0.2, bscale=30, grain=0.3)
        # (the model's axes are +x her left, +y up, +z forward, in metres)
        B.poly([(p[2] * k, p[0] * k, p[1] * k) for p in part["points"]], part["triangles"], m, name=name)
    return gather(before, at, rot, size, "tug")


# How long the tug is for a `size` of 1, in the places' own units.
TUG_SIZE = 3.1


def tug(at, size, rot=(0, 0, 0), beam=6.0, burning=True):
    """The Marrow (`marrow`), her searchlights thrown ahead of her along +x and meeting; her drive lit and its wake
    behind her if `burning`."""
    k = TUG_SIZE / TUG_LENGTH
    before = set(bpy.data.objects)
    marrow((0, 0, 0), TUG_SIZE, burning=burning)
    if burning:
        s = B.lin(pal("signal", 12))
        for x, y, z in TUG_BELLS:
            x0, y0, z0 = z * k, x * k, y * k
            soft_tube([(x0, y0, z0), (x0 - 1.0, y0, z0), (x0 - 2.6, y0, z0)], [0.1, 0.09, 0.03],
                      [(0.0, (s[0], s[1], s[2], 0.85)), (1.0, (s[0], s[1], s[2], 0.0))], 3.0, 1.4, count=20, name="wake")
    g = B.lin(pal("glow", 28))
    for x, y, z in TUG_SEARCHLIGHTS:
        x0, y0, z0 = z * k + 0.02, x * k, y * k
        soft_tube([(x0, y0, z0), (x0 + beam * 0.5, y0 * 0.5, z0), (x0 + beam, 0, z0)],
                  [0.05, 0.05 + beam * 0.09, 0.05 + beam * 0.18],
                  [(0.0, (g[0], g[1], g[2], 0.3)), (0.3, (g[0], g[1], g[2], 0.08)), (1.0, (g[0], g[1], g[2], 0.0))], 1.6, 1.0,
                  count=24, name="beam")
        spot = B.lamp((x0 + 0.05, y0, z0), 4500, pal("glow", 28), radius=0.05, kind="SPOT", rot=(0, R(-90), 0))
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


def dry_world(centre, radius, day):
    """Harbour's world as its model has it (harbour_world.py --page), its face as a ship arriving sees it: a ball cut fine
    enough that the edges of its grounds are smooth here, each ground of its own colour. Its night is away from
    `day` (the lamps that light the ark for the eye would leave next to none)."""
    import numpy as np
    made = np.load(os.path.join(BUILD, "harbour_world.npz"))
    # (the model's y is up and its z towards the ship)
    points = np.stack([made["points"][:, 0], -made["points"][:, 2], made["points"][:, 1]], axis=1) * radius
    mesh = bpy.data.meshes.new("harbour_world")
    mesh.from_pydata(points.tolist(), [], made["faces"].tolist())
    for name, colour in zip(made["names"], made["colours"]):
        m = B.mat("harbour_" + str(name), tuple(int(v) for v in colour), 0.95, bump=0.25, bscale=1.2, grain=0.35)
        nt = m.node_tree
        socket = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"]
        ground = socket.links[0].from_socket
        night = night_side(nt, day, 0.3, -0.2)
        nt.links.new(times(nt, ground, calc(nt, "SUBTRACT", 1.0, calc(nt, "MULTIPLY", night, 0.93))), socket)
        mesh.materials.append(m)
    mesh.polygons.foreach_set("material_index", made["grounds"].tolist())
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    world = bpy.data.objects.new("harbour_world", mesh)
    world.location = centre
    bpy.context.collection.objects.link(world)


def harbour(loans=()):
    """Harbour: the ark lying crippled close before the world she lies at, a dry world of
    pale plains and dark uplands with one long rift and nothing built on it; her gold sun
    small and far off in a dark sky of stars and dust, and the tug coming in to the dock under her.
    (The world is the cockpit's, seen from nearer the ark and not to its scale. `loans` are those
    that have been brought home to her.)"""
    sun_dir = (-0.47, 1.0, 0.27)
    key = (-0.62, -0.5, 0.45)
    sky(sun_dir, ("glow", (3, 9, 15, 22, 29)), c("dust", 0), c("dust", 3), c("dust", 6), 3.0, scale=1.3, glow=1.0, wide=420.0,
        stars=2.6, ebb=((0.95, 1.0, 0.25), 0.95, 0.07))
    sun_disc(sun_dir, pal("glow", 29), 0.011, 7.0)
    # the world she lies at, behind her bow and her ring: its day side is the sun's
    centre, radius = Vector((22.5, 120.0, 6.0)), 31.0

    dry_world(centre, radius, (-0.9, -0.2, 0.35))
    air(tuple(centre), radius * 1.012, pal("glow", 19), (-0.9, -0.2, 0.35), 0.6, 5.0)
    ark((0.8, 19.0, -0.9), 1.08, rot=(R(10), R(-5), R(22)), loans=loans)
    # (The ark is thirty of the tug's lengths long, 15.2 here: the tug is 0.51, and stands near the eye, where it
    # is seen as large as a tug of 1.9 was from 7.4 off: 0.272 of that tug's size and of its place.)
    tug((-0.789, 2.013, -0.422), 0.1523, rot=(0, R(-8), R(70)), beam=20.0)
    light_from(key, 5.0, pal("glow", 26), 0.02)
    light_from((0.6, -0.8, -0.2), 0.6, pal("dust", 10), 0.3)
    return done()


# ---------------------------------------------------------------------------------------------
# The six places whose world is the cockpit's own


def flat(name, at, half, strength=1.0):
    """A picture of system_bodies.py (BUILD/<name>.png) standing square to the eye, its middle at `at`
    and `half` its half side: it is seen in its own colours, clear where the picture is, and takes no
    light and throws no shadow."""
    img = bpy.data.images.load(os.path.join(BUILD, name + ".png"))
    img.alpha_mode = "STRAIGHT"
    m = bpy.data.materials.new(name)
    nt = new_tree(m)
    out = node(nt, "ShaderNodeOutputMaterial")
    t = node(nt, "ShaderNodeTexImage", {"image": img, "interpolation": "Cubic", "extension": "CLIP"})
    mix = node(nt, "ShaderNodeMixShader", None, {0: t.outputs["Alpha"]})
    nt.links.new(node(nt, "ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    nt.links.new(node(nt, "ShaderNodeEmission", None, {0: t.outputs["Color"], 1: strength}).outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    x, y, z = at
    o = B.poly([(x - half, y, z - half), (x + half, y, z - half), (x + half, y, z + half), (x - half, y, z + half)], [(0, 1, 2, 3)],
               m, name=name)
    uv = o.data.uv_layers.new(name="picture")
    for loop in o.data.loops:
        uv.data[loop.index].uv = ((0, 0), (1, 0), (1, 1), (0, 1))[loop.vertex_index]
    return ghost(o)


def world_of(place, x, z):
    """The place's world as the cockpit shows it, its picture's middle at (x, z) of the plane FAR off;
    returns the radius of the world's own ball there."""
    radius = HARBOUR_WORLD * FAR * SCALE[place][0] ** WORLD_POWER
    flat("body_" + place, (x, FAR, z), radius / BALL[place])
    return radius


def sun_of(place, direction, strength=1.6):
    """The place's sun as the cockpit shows it, far off the way `direction`: its face of the size its
    number gives it, its corona round it."""
    far = 6.0 * FAR
    at = Vector((direction[0] / direction[1], 1.0, direction[2] / direction[1])) * far
    flat("sun_" + place, tuple(at), far * HARBOUR_SUN * SCALE[place][1] / 100.0 / SUN_FACE[place], strength)


def margin():
    """Margin: the small pale moon the Vellid copy houses stand on, their lanterns strung along its
    night side, couriers coming and going, its small white sun to the left, and the Ebb already tall
    in the sky behind it."""
    sun_dir = (-0.33, 1.0, 0.07)
    sky(sun_dir, ("vellid", (3, 6, 9, 12, 15)), c("dust", 0), c("dust", 3), c("dust", 6), 6.0, scale=1.3, glow=1.0, wide=260.0,
        stars=2.4, ebb=((0.9, 1.0, 0.3), 0.72, 0.12))
    sun_of("margin", sun_dir)
    world_of("margin", 9.0, -1.5)
    # couriers: kites on their way to the copy houses and away, small before the moon
    for at_, size, turn, tip in (((-7.4, 21.0, -2.6), 1.5, 24, 10), ((-1.6, 26.0, 3.4), 0.8, 40, 16), ((4.4, 30.0, -5.0), 0.7, 150, -8),
                                 ((0.5, 34.0, 0.2), 0.45, 60, 12), ((9.5, 38.0, 6.2), 0.5, 20, 6)):
        moth_craft(at_, size, rot=(R(tip), R(-8), R(turn)), dihedral=0.55)
    light_from((-0.9, -0.25, 0.1), 3.6, pal("vellid", 15), 0.03)
    light_from((0.5, -0.8, 0.5), 0.4, pal("dust", 9), 0.4)
    return done()


def lectern():
    """Lectern: the library-world, a giant banded in lilac cloud that fills the frame, its night side
    ruled with the lamps of the stacks, the necklace of archive lanterns round it and the great
    lantern standing off it; its lilac sun small to the left, couriers near the eye."""
    sun_dir = (-0.47, 1.0, -0.24)
    sky(sun_dir, ("dust", (2, 5, 8, 11, 14)), c("dust", 0), c("dust", 3), c("vellid", 5), 9.0, scale=1.2, glow=1.0, wide=300.0,
        stars=2.4, ebb=((-0.2, 1.0, -0.9), 0.95, 0.06))
    sun_of("lectern", sun_dir)
    world_of("lectern", 20.0, -12.0)
    # couriers, small before the world
    for at_, size, t in (((-6.6, 19.0, -1.2), 1.2, 20), ((-3.0, 26.0, -1.0), 0.6, 70), ((-9.5, 34.0, 3.5), 0.5, 35)):
        moth_craft(at_, size, rot=(R(14), R(-10), R(t)), dihedral=0.55)
    light_from((-0.9, -0.3, 0.2), 3.6, pal("dust", 14), 0.02)
    light_from((0.6, -0.7, -0.3), 0.35, pal("dust", 9), 0.4)
    return done()


def anvil():
    """Anvil: the Orrow's grey moon with the great hollow bitten out of its night limb, the forge
    fire at the hollow's bottom and fire in the seams of its crust; its forge-orange sun to the left,
    and the Orrow's forge station standing off the moon, its hearths and stacks smoking."""
    sun_dir = (-0.4, 1.0, 0.13)
    sky(sun_dir, ("orrow", (2, 5, 8, 11, 14)), c("dust", 0), c("dust", 3), c("orrow", 3), 12.0, scale=1.3, glow=1.0, wide=300.0,
        stars=2.4, ebb=((1.0, 0.7, 0.8), 0.94, 0.07))
    sun_of("anvil", sun_dir)
    world_of("anvil", 12.0, 0.5)
    forge_station((-6.3, 24.0, -3.3), 5.6, (R(-20), R(-12), R(-128)), 1.0, (0.3, 0.0, 0.62), 1.5, 4)
    B.lamp((-4.5, 17.0, -1.0), 500, pal("orrow", 13), radius=1.0)
    light_from((-0.9, -0.3, 0.15), 4.0, pal("orrow", 14), 0.02)
    light_from((0.6, -0.7, -0.2), 0.3, pal("dust", 8), 0.4)
    return done()


def slag():
    """Slag: the Orrow's ore ground, a scorched world of iron-red and grey plates with slag running in
    its seams and old ice at its pole; its dull red sun, the largest of the seven, to the left; and
    behind its far shadow, where the Orrow never look, the comets of the Sesh herd."""
    sun_dir = (-0.4, 1.0, 0.06)
    sky(sun_dir, ("glow", (0, 2, 4, 6, 9)), c("dust", 0), c("dust", 3), c("orrow", 3), 15.0, scale=1.2, glow=1.0, wide=200.0,
        stars=2.2, ebb=((1.0, 0.8, -0.7), 0.95, 0.06))
    sun_of("slag", sun_dir, 2.2)
    radius = world_of("slag", 6.0, -1.0)
    # the herd, grazing in the world's shadow: small, far, their tails away from the sun
    for k, (x, z, r) in enumerate(((6.0 + radius * 1.45, 5.0, 0.42), (6.0 + radius * 1.62, -3.5, 0.34), (6.0 + radius * 1.3, -9.0, 0.3))):
        at = (x, FAR - 4.0, z)
        comet(at, r, [(x + 2.0, FAR - 4.0, z + 0.15), (x + 5.0, FAR - 4.0, z + 0.5), (x + 9.0, FAR - 4.0, z + 1.2)], 3.0, k + 2, 0.5)
        riding_ring(at, r * 3.0, (R(60 + k * 23), R(20 * k), R(k * 50)), 7, k + 5)
    light_from((-0.9, -0.3, 0.1), 3.4, pal("glow", 12), 0.03)
    return done()


def shepherd():
    """Shepherd: no world. A comet, a lump of ice held in a Sesh riding-ring (three hoops, lamps
    round the outer one), its coma and its two tails going off away from the green sun, which is to
    the left; and beyond it the herd's other comets in their rings, their tails the same way."""
    sun_dir = (-0.42, 1.0, 0.03)
    sky(sun_dir, ("sesh", (2, 5, 8, 11, 14)), c("dust", 0), c("sesh", 1), c("sesh", 3), 21.0, scale=1.25, glow=1.0, wide=300.0,
        stars=2.2, ebb=((1.0, 0.75, 0.7), 0.94, 0.07))
    sun_of("shepherd", sun_dir)
    world_of("shepherd", 9.0, -1.0)
    # the herd: comets on their rounds beyond the near one, and the riders' rings with them
    herd = (((-24.0, 150.0, 21.0), 1.5, 5.0), ((30.0, 170.0, -34.0), 1.7, 5.0), ((-40.0, 190.0, -30.0), 1.5, 4.5),
            ((40.0, 220.0, 44.0), 1.8, 5.0), ((-2.0, 240.0, -52.0), 1.4, 4.0))
    for k, (p, r, wide) in enumerate(herd):
        x, y, z = p
        comet(p, r, [(x + r * 5, y, z + r * 0.4), (x + r * 12, y, z + r * 1.5), (x + r * 22, y, z + r * 3.6)], wide, k + 2, 0.7)
        riding_ring(p, r * 3.0, (R(60 + k * 23), R(20 * k), R(k * 50)), 7, k + 5)
    light_from((-0.9, -0.3, 0.1), 3.6, pal("sesh", 14), 0.03)
    light_from((0.6, -0.7, 0.3), 0.6, pal("ice", 10), 0.4)
    return done()


def lowwater():
    """Lowwater: nobody's. A world of cracked ice with its broken ring and five bergs of free ice,
    nothing built; its small cold sun to the left, going into the Ebb, which is over half the sky;
    shards of free ice near the eye."""
    sun_dir = (-0.4, 1.0, 0.12)
    sky(sun_dir, ("ice", (2, 5, 8, 11, 14)), c("warden", 1), c("ice", 2), c("ice", 4), 27.0, scale=1.3, glow=1.0, wide=320.0,
        stars=2.4, ebb=((-0.75, 0.8, 0.3), 0.73, 0.1), murk=(c("steel", 0, 0.4), c("warden", 0), c("steel", 1)))
    sun_of("lowwater", sun_dir)
    world_of("lowwater", 6.0, -1.0)
    icem = ice_mat("lowwater_ice", 12, 6, 0.3)
    rnd = random.Random(23)
    for k, (p, size, rot) in enumerate((((-9.0, 20.0, -6.4), 2.2, (0.5, -0.5, 0.3)), ((11.4, 24.0, 6.6), 1.5, (-0.4, 0.5, 1.0)),
                                        ((-12.5, 30.0, 7.6), 1.2, (0.2, 0.9, 2.0)))):
        crystal(p, size, icem, rot, 6 if k % 2 else 5, 50 + k, 1.25)
        for j in range(7):
            q = Vector(p) + Vector((rnd.uniform(-1, 1), rnd.uniform(-0.6, 0.6), rnd.uniform(-1, 1))) * size * 1.5
            crystal(tuple(q), size * rnd.uniform(0.06, 0.2), icem, (rnd.uniform(0, 6), rnd.uniform(0, 6), 0), 4, 300 + k * 10 + j)
    light_from((-0.9, -0.3, 0.2), 3.0, pal("ice", 13), 0.02)
    light_from((0.6, -0.6, -0.3), 0.3, pal("warden", 8), 0.5)
    return done()


# Harbour with each set of loans home (ark_mk2.py's LOANS, in that order), by the end of the scene's name; each is
# rendered with the seed of Harbour's own, so that only the ark differs.
HARBOURS = ("chart", "weld", "chart_weld", "line", "chart_line", "weld_line", "chart_weld_line")
SEED_OF = {"system_harbour_" + _n: "system_harbour" for _n in HARBOURS}
SCENES = {"system_" + _n: _f for _n, _f in zip(PLACES, (harbour, margin, lectern, anvil, slag, shepherd, lowwater))}
SCENES.update({"system_harbour_" + _n: functools.partial(harbour, tuple(_n.split("_"))) for _n in HARBOURS})
