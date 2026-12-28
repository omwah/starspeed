"""The relief of the surface textures (tools/textures.py), modelled as height fields and rendered straight from above
in Blender: a low light from one side, and soft light from all round that leaves the seams and hollows darker. Greys only.

    blender --background --factory-startup --python tools/plates.py -- tools/build/plates [name ...]

Cycles on the processor with a fixed seed: the same picture each time.
"""
import os
import sys

sys.dont_write_bytecode = True

import bpy
import numpy as np

SIDE = 256  # pixels of a texture, and cells of the height field across one repeat


def grid(n=SIDE * 2):
    a = (np.arange(n) + 0.5) / n
    return np.meshgrid(a, a)  # x along, y across, 0 to 1


def step(edge, width):
    """0 at the edge, 1 from `width` on, eased."""
    t = np.clip(edge / width, 0, 1)
    return t * t * (3 - 2 * t)


def around(d):
    """A distance on the ring of length 1."""
    return np.abs(d - np.round(d))


def plate_field(x, y, rows, seed, across, seam, tilt, step_up, rivets):
    """Rows of plates of uneven length, each row begun at another place; heights in repeats."""
    rng = np.random.default_rng(seed)
    z = np.zeros_like(x)
    row = np.floor(y * rows).astype(int)
    for r in range(rows):
        inside = row == r
        cuts = np.sort((np.arange(across) + rng.uniform(-0.22, 0.22, across)) / across + rng.uniform(0, 1)) % 1
        cuts = np.sort(cuts)
        which = np.searchsorted(cuts, x) % across
        left = cuts[(which - 1) % across]
        right = cuts[which]
        long = (right - left) % 1
        along = (x - left) % 1
        v = y * rows - r
        lift = rng.uniform(0, step_up, across)
        lean = rng.uniform(-tilt, tilt, (2, across))
        edge = np.minimum(np.minimum(along, long - along), np.minimum(v, 1 - v) / rows)
        h = lift[which] + lean[0][which] * (along / long - 0.5) + lean[1][which] * (v - 0.5)
        h = h * step(edge, seam) - 0.6 * seam * (1 - step(edge, seam))
        if rivets:
            gap, radius = rivets
            inset = 2.6 * radius + seam
            for du, dv in ((None, inset), (None, 1 / rows - inset)):
                d2 = ((along / gap + 0.5) % 1 - 0.5) ** 2 * gap ** 2 + (v / rows - dv) ** 2
                h = np.maximum(h, h + np.sqrt(np.maximum(radius ** 2 - d2, 0)) * 0.7)
            for u0 in (inset, None):
                u = along - inset if u0 else long - along - inset
                d2 = u ** 2 + ((v / rows / gap + 0.5) % 1 - 0.5) ** 2 * gap ** 2
                h = np.maximum(h, h + np.sqrt(np.maximum(radius ** 2 - d2, 0)) * 0.7)
        z = np.where(inside, h, z)
    return z


def tug_plate(x, y):
    return plate_field(x, y, 6, 11, 3, 0.006, 0.0022, 0.004, (1 / 32, 0.0052))


def large_plate(x, y):
    big = plate_field(x, y, 3, 23, 2, 0.006, 0.002, 0.006, None)
    return big + 0.35 * plate_field(x, y, 9, 29, 4, 0.003, 0.0015, 0.004, None)


def hammered(x, y):
    """Struck all over by a round hammer: shallow bowls that cut into one another."""
    rng = np.random.default_rng(31)
    z = np.full_like(x, 0.02)
    for _ in range(420):
        cx, cy = rng.uniform(0, 1, 2)
        size, deep = rng.uniform(0.035, 0.06), rng.uniform(0.5, 1.0)
        d2 = around(x - cx) ** 2 + around(y - cy) ** 2
        bowl = 0.012 * (1 - deep) + d2 * 1.9 / (size / 0.045)
        z = np.minimum(z, bowl)
    return z


def cloth(x, y):
    """Woven threads, pulled down between battens that run across."""
    threads = 32
    u, v = x * threads, y * threads
    over = (np.floor(u) + np.floor(v)) % 2 == 0
    warp = np.sqrt(np.clip(1 - (2 * (u % 1) - 1) ** 2, 0, 1)) * np.where(over, 1.0, 0.45)
    weft = np.sqrt(np.clip(1 - (2 * (v % 1) - 1) ** 2, 0, 1)) * np.where(over, 0.45, 1.0)
    weave = 0.0062 * np.maximum(warp, weft)
    battens = 5
    near = around(x * battens) / battens
    rib = 0.014 * np.sqrt(np.clip(1 - (near / 0.012) ** 2, 0, 1))
    sag = -0.012 * np.sin(np.pi * ((x * battens) % 1)) ** 2 * (1 + 0.25 * np.sin(2 * np.pi * y))
    return sag + np.maximum(weave, rib)


def paper(x, y):
    """Crumpled and smoothed out again: flat pieces of many sizes that meet in folds."""
    from mathutils import Vector
    from mathutils.geometry import delaunay_2d_cdt
    z = np.zeros_like(x)
    for count, high, seed in ((14, 0.05, 47), (60, 0.013, 53)):
        rng = np.random.default_rng(seed)
        points, heights = rng.uniform(0, 1, (count, 2)), rng.uniform(0, high, count)
        spots = [Vector((p[0] + i, p[1] + j)) for i in (-1, 0, 1) for j in (-1, 0, 1) for p in points]
        found = delaunay_2d_cdt(spots, [], [], 0, 1e-9)
        vertices, faces, whose = found[0], found[2], found[3]
        for face in faces:
            (ax, ay), (bx, by), (cx, cy) = (vertices[i] for i in face)
            ha, hb, hc = (heights[whose[i][0] % count] for i in face)
            i0, i1 = np.searchsorted(x[0], (min(ax, bx, cx), max(ax, bx, cx)))
            j0, j1 = np.searchsorted(y[:, 0], (min(ay, by, cy), max(ay, by, cy)))
            if i0 == i1 or j0 == j1:
                continue
            px, py = x[j0:j1, i0:i1], y[j0:j1, i0:i1]
            area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
            v = ((px - ax) * (cy - ay) - (cx - ax) * (py - ay)) / area
            w = ((bx - ax) * (py - ay) - (px - ax) * (by - ay)) / area
            inside = (v >= 0) & (w >= 0) & (v + w <= 1)
            layer = np.where(inside, ha + v * (hb - ha) + w * (hc - ha), 0)
            seen = TAKEN.setdefault(seed, np.zeros_like(x, dtype=bool))
            z[j0:j1, i0:i1] += np.where(seen[j0:j1, i0:i1], 0, layer)
            seen[j0:j1, i0:i1] |= inside
    return z


TAKEN = {}
FIELDS = {"tug_plate": tug_plate, "large_plate": large_plate, "hammered": hammered, "cloth": cloth, "paper": paper}


def surface(z):
    """The field as a mesh of 3 x 3 repeats (what is beside a repeat shades it), the middle one from 0 to 1."""
    n = z.shape[0]
    margin = n // 4
    z = np.pad(z, margin, mode="wrap")
    m = z.shape[0]
    a = (np.arange(m) - margin + 0.5) / n
    xs, ys = np.meshgrid(a, a)
    points = np.stack([xs, ys, z], axis=-1).reshape(-1, 3)
    i = np.arange(m * m).reshape(m, m)
    faces = np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], axis=-1).reshape(-1, 4)
    mesh = bpy.data.meshes.new("field")
    mesh.from_pydata(points.tolist(), [], faces.tolist())
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    return mesh


def render(name, out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    x, y = grid()
    thing = bpy.data.objects.new(name, surface(FIELDS[name](x, y)))
    scene.collection.objects.link(thing)
    grey = bpy.data.materials.new("grey")
    grey.use_nodes = True
    shader = grey.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (0.5, 0.5, 0.5, 1)
    shader.inputs["Roughness"].default_value = 1
    thing.data.materials.append(grey)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle = 1.6, 0.35
    sun.rotation_euler = (0.55, -0.75, 0)
    scene.collection.objects.link(sun)
    scene.world = bpy.data.worlds.new("sky")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    eye = bpy.data.objects.new("eye", bpy.data.cameras.new("eye"))
    eye.data.type, eye.data.ortho_scale = "ORTHO", 1
    eye.location = (0.5, 0.5, 2)
    scene.collection.objects.link(eye)
    scene.camera = eye
    scene.render.engine = "CYCLES"
    scene.cycles.device, scene.cycles.samples, scene.cycles.seed = "CPU", 96, 0
    scene.cycles.use_denoising = False
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.max_bounces = 2
    scene.render.resolution_x = scene.render.resolution_y = SIDE
    scene.render.resolution_percentage = 100
    scene.view_settings.view_transform = "Raw"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "BW"
    scene.render.image_settings.color_depth = "16"
    scene.render.filepath = os.path.join(out, name + ".png")
    bpy.ops.render.render(write_still=True)


args = sys.argv[sys.argv.index("--") + 1:]
os.makedirs(args[0], exist_ok=True)
for one in args[1:] or FIELDS:
    render(one, args[0])
