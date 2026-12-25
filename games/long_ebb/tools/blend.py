"""Helpers for the Blender scripts of this directory: a clean scene, procedural materials, simple
solids, lights, cameras and the render call. Imported by rooms.py and icons.py, which Blender runs.
Everything is built in code; no file is loaded but the palette."""
import json
import math
import os
import random

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, "palette.json")) as _f:
    PALETTE = json.load(_f)


def pal(ramp, step):
    """A colour of the shared palette: ramp name and step from its dark end."""
    first, count = PALETTE["ramps"][ramp]
    return tuple(PALETTE["colours"][first + max(0, min(count - 1, step))])


def lin(c):
    """sRGB 0 to 255 to the linear colour Blender wants."""
    out = []
    for v in c[:3]:
        v = v / 255.0
        out.append(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4)
    return (out[0], out[1], out[2], 1.0)


def reset(seed=0):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    random.seed(seed)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.device = "CPU"
    s.cycles.seed = seed
    s.cycles.use_denoising = True
    s.cycles.max_bounces = 4
    s.render.threads_mode = "FIXED"
    s.render.threads = 6
    s.view_settings.view_transform = "Standard"
    s.view_settings.look = "None"
    s.render.image_settings.file_format = "PNG"
    s.render.image_settings.color_mode = "RGBA"
    s.render.image_settings.compression = 30
    return s


def _nodes(owner):
    owner.use_nodes = True
    nt = owner.node_tree
    nt.nodes.clear()
    return nt


def mat(name, col, rough=0.6, metal=0.0, emit=0.0, ecol=None, bump=0.0, bscale=30.0, wear=None,
        wscale=6.0, wamount=0.45, alpha=1.0, grain=0.0):
    """A procedural material: a base colour, optionally chipped to `wear` by noise, bumped by
    noise, glowing in `ecol`, and mottled by `grain` (0 to 1)."""
    m = bpy.data.materials.new(name)
    nt = _nodes(m)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(b.outputs[0], out.inputs[0])
    b.inputs["Base Color"].default_value = lin(col)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    b.inputs["Alpha"].default_value = alpha
    if emit:
        b.inputs["Emission Color"].default_value = lin(ecol or col)
        b.inputs["Emission Strength"].default_value = emit
    co = nt.nodes.new("ShaderNodeTexCoord")
    colour_out = None
    if wear is not None:
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = wscale
        n.inputs["Detail"].default_value = 6.0
        n.inputs["Roughness"].default_value = 0.7
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
        r = nt.nodes.new("ShaderNodeValToRGB")
        r.color_ramp.elements[0].position = wamount
        r.color_ramp.elements[0].color = lin(col)
        r.color_ramp.elements[1].position = min(1.0, wamount + 0.06)
        r.color_ramp.elements[1].color = lin(wear)
        nt.links.new(n.outputs[0], r.inputs[0])
        colour_out = r.outputs[0]
    if grain:
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = bscale * 0.5
        n.inputs["Detail"].default_value = 4.0
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
        mx = nt.nodes.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.blend_type = "MULTIPLY"
        mx.inputs[0].default_value = grain
        if colour_out is not None:
            nt.links.new(colour_out, mx.inputs[6])
        else:
            mx.inputs[6].default_value = lin(col)
        nt.links.new(n.outputs[0], mx.inputs[7])
        colour_out = mx.outputs[2]
    if colour_out is not None:
        nt.links.new(colour_out, b.inputs["Base Color"])
    if bump:
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = bscale
        n.inputs["Detail"].default_value = 5.0
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump
        nt.links.new(n.outputs[0], bp.inputs["Height"])
        nt.links.new(bp.outputs[0], b.inputs["Normal"])
    return m


def glow(name, col, strength=4.0):
    """A plain light-giving material."""
    m = bpy.data.materials.new(name)
    nt = _nodes(m)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    e = nt.nodes.new("ShaderNodeEmission")
    e.inputs[0].default_value = lin(col)
    e.inputs[1].default_value = strength
    nt.links.new(e.outputs[0], out.inputs[0])
    return m


def world(col=(0, 0, 0), strength=1.0, dust=None, dust2=None, scale=2.0, stars=0.0, seed=0.0):
    """The sky: a flat colour, or folds of dust between `col`, `dust` and `dust2`, with stars."""
    w = bpy.data.worlds.new("sky")
    bpy.context.scene.world = w
    nt = _nodes(w)
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs[1].default_value = strength
    nt.links.new(bg.outputs[0], out.inputs[0])
    if dust is None:
        bg.inputs[0].default_value = lin(col)
        return w
    co = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Location"].default_value = (seed, seed * 0.7, seed * 1.3)
    nt.links.new(co.outputs["Generated"], mp.inputs[0])
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = 9.0
    n.inputs["Roughness"].default_value = 0.62
    if "Distortion" in n.inputs:
        n.inputs["Distortion"].default_value = 1.4
    nt.links.new(mp.outputs[0], n.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB")
    els = r.color_ramp.elements
    els[0].position, els[0].color = 0.38, lin(col)
    els[1].position, els[1].color = 0.58, lin(dust)
    if dust2 is not None:
        e = els.new(0.74)
        e.color = lin(dust2)
    nt.links.new(n.outputs[0], r.inputs[0])
    last = r.outputs[0]
    if stars:
        v = nt.nodes.new("ShaderNodeTexVoronoi")
        v.inputs["Scale"].default_value = 140.0
        nt.links.new(mp.outputs[0], v.inputs["Vector"])
        sr = nt.nodes.new("ShaderNodeValToRGB")
        sr.color_ramp.elements[0].position, sr.color_ramp.elements[0].color = 0.0, (stars, stars, stars, 1)
        sr.color_ramp.elements[1].position, sr.color_ramp.elements[1].color = 0.035, (0, 0, 0, 1)
        nt.links.new(v.outputs["Distance"], sr.inputs[0])
        ad = nt.nodes.new("ShaderNodeMix")
        ad.data_type = "RGBA"
        ad.blend_type = "ADD"
        ad.inputs[0].default_value = 1.0
        nt.links.new(last, ad.inputs[6])
        nt.links.new(sr.outputs[0], ad.inputs[7])
        last = ad.outputs[2]
    nt.links.new(last, bg.inputs[0])
    return w


def _finish(o, m, bevel=0.0, segments=2, smooth=False):
    if m is not None:
        o.data.materials.append(m)
    if bevel:
        b = o.modifiers.new("bevel", "BEVEL")
        b.width = bevel
        b.segments = segments
        b.limit_method = "ANGLE"
    if smooth:
        for p in o.data.polygons:
            p.use_smooth = True
    return o


def box(loc, size, m=None, bevel=0.0, rot=(0, 0, 0), name="box"):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    o = bpy.context.active_object
    o.name = name
    o.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return _finish(o, m, bevel)


def cyl(loc, radius, depth, m=None, rot=(0, 0, 0), verts=32, bevel=0.0, smooth=True, r2=None, name="cyl"):
    if r2 is None:
        bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=radius, depth=depth, location=loc, rotation=rot)
    else:
        bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=radius, radius2=r2, depth=depth, location=loc,
                                        rotation=rot)
    o = bpy.context.active_object
    o.name = name
    _finish(o, m, bevel)
    if smooth:
        for p in o.data.polygons:
            p.use_smooth = len(p.vertices) == 4
    return o


def ball(loc, radius, m=None, scale=(1, 1, 1), rot=(0, 0, 0), segs=48, name="ball"):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segs, ring_count=segs // 2, radius=radius, location=loc,
                                         rotation=rot)
    o = bpy.context.active_object
    o.name = name
    o.scale = scale
    return _finish(o, m, smooth=True)


def torus(loc, major, minor, m=None, rot=(0, 0, 0), name="torus"):
    bpy.ops.mesh.primitive_torus_add(major_radius=major, minor_radius=minor, location=loc, rotation=rot,
                                     major_segments=64, minor_segments=16)
    o = bpy.context.active_object
    o.name = name
    return _finish(o, m, smooth=True)


def poly(points, faces, m=None, solid=0.0, bevel=0.0, name="poly", smooth=False):
    """A mesh from points and faces, thickened by `solid`."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(p) for p in points], [], [tuple(f) for f in faces])
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    if solid:
        s = o.modifiers.new("solid", "SOLIDIFY")
        s.thickness = solid
        s.offset = 0.0
    return _finish(o, m, bevel, smooth=smooth)


def tube(points, radius, m=None, name="tube", cyclic=False):
    """A round pipe through points."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    sp = cu.splines.new("NURBS")
    sp.points.add(len(points) - 1)
    for p, q in zip(sp.points, points):
        p.co = (q[0], q[1], q[2], 1.0)
    sp.use_endpoint_u = not cyclic
    sp.use_cyclic_u = cyclic
    sp.order_u = min(4, len(points))
    cu.bevel_depth = radius
    cu.bevel_resolution = 4
    cu.resolution_u = 12
    cu.use_fill_caps = True
    o = bpy.data.objects.new(name, cu)
    bpy.context.scene.collection.objects.link(o)
    if m is not None:
        cu.materials.append(m)
    return o


def cut(target, loc, size, rot=(0, 0, 0), round_radius=None):
    """Cuts a box (or, with round_radius, an upright cylinder of that radius and depth size[2])
    out of target."""
    if round_radius:
        bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=round_radius, depth=size[2], location=loc)
        c = bpy.context.active_object
    else:
        c = box(loc, size, rot=rot)
    c.hide_render = True
    c.display_type = "WIRE"
    b = target.modifiers.new("cut", "BOOLEAN")
    b.operation = "DIFFERENCE"
    b.object = c
    b.solver = "EXACT"
    # (a bevel set before the cut would be cut away: keep it last)
    for i, md in enumerate(target.modifiers):
        if md.type == "BEVEL":
            target.modifiers.move(i, len(target.modifiers) - 1)
            break
    return c


def sun(rot, strength=3.0, col=(255, 255, 255), angle=0.05):
    d = bpy.data.lights.new("sun", "SUN")
    d.energy = strength
    d.color = lin(col)[:3]
    d.angle = angle
    o = bpy.data.objects.new("sun", d)
    o.rotation_euler = rot
    bpy.context.scene.collection.objects.link(o)
    return o


def lamp(loc, power, col=(255, 255, 255), radius=0.1, kind="POINT", size=1.0, rot=(0, 0, 0)):
    d = bpy.data.lights.new("lamp", kind)
    d.energy = power
    d.color = lin(col)[:3]
    if kind == "AREA":
        d.size = size
    else:
        d.shadow_soft_size = radius
    o = bpy.data.objects.new("lamp", d)
    o.location = loc
    o.rotation_euler = rot
    bpy.context.scene.collection.objects.link(o)
    return o


def camera(loc, look=None, lens=35.0, ortho=None, rot=None):
    d = bpy.data.cameras.new("cam")
    o = bpy.data.objects.new("cam", d)
    bpy.context.scene.collection.objects.link(o)
    o.location = loc
    if ortho:
        d.type = "ORTHO"
        d.ortho_scale = ortho
    else:
        d.lens = lens
    d.clip_start = 0.01
    d.clip_end = 2000.0
    if rot is not None:
        o.rotation_euler = rot
    elif look is not None:
        import mathutils
        v = mathutils.Vector(look) - mathutils.Vector(loc)
        o.rotation_euler = v.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = o
    return o


def lengthen(extra):
    """Has the camera take in `extra` pixels more below a picture 1920 wide, for a render that much
    higher: what it saw above them stays where it was."""
    bpy.context.scene.camera.data.shift_y = -extra / 2 / 1920


def render(path, width, height, samples=48, clear=False, quick=1, border=None):
    """Renders the scene; `border` (x, y, w, h in pixels from the top left) renders and keeps only
    that part of it."""
    s = bpy.context.scene
    s.render.resolution_x = width // quick
    s.render.resolution_y = height // quick
    if border:
        x, y, w, h = border
        s.render.use_border = True
        s.render.use_crop_to_border = True
        s.render.border_min_x, s.render.border_max_x = x / width, (x + w) / width
        s.render.border_min_y, s.render.border_max_y = 1 - (y + h) / height, 1 - y / height
    s.render.resolution_percentage = 100
    s.cycles.samples = max(8, samples // quick)
    s.render.film_transparent = clear
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def render_shimmer(path, width, height, quick=1):
    """A second picture of the scene that says where its cycled colours go. Objects with the
    property "shimmer" ("warm" or "cool") and "shimmer_axis"/"shimmer_scale" give red = the place
    in the run of colours, green = which run (1 warm, 0 cool), blue = 1; all else is black. An
    object whose "shimmer" is "clear" is left out: a see-through film, with the things behind it."""
    s = bpy.context.scene
    black = glow("shimmer_black", (0, 0, 0), 0.0)
    made = {}
    for o in s.objects:
        if o.type not in ("MESH", "CURVE"):
            continue
        kind = o.get("shimmer")
        if kind == "clear":
            o.hide_render = True
            continue
        if kind:
            key = (kind, o.get("shimmer_axis", 2), round(o.get("shimmer_scale", 1.0), 4), round(o.get("shimmer_noise", 0.0), 4))
            if key not in made:
                m = bpy.data.materials.new("shimmer")
                nt = _nodes(m)
                out = nt.nodes.new("ShaderNodeOutputMaterial")
                e = nt.nodes.new("ShaderNodeEmission")
                co = nt.nodes.new("ShaderNodeTexCoord")
                sep = nt.nodes.new("ShaderNodeSeparateXYZ")
                nt.links.new(co.outputs["Object"], sep.inputs[0])
                mul = nt.nodes.new("ShaderNodeMath")
                mul.operation = "MULTIPLY"
                mul.inputs[1].default_value = key[2]
                nt.links.new(sep.outputs[key[1]], mul.inputs[0])
                last = mul.outputs[0]
                if key[3]:
                    n = nt.nodes.new("ShaderNodeTexNoise")
                    n.inputs["Scale"].default_value = 3.0
                    nt.links.new(co.outputs["Object"], n.inputs["Vector"])
                    ad = nt.nodes.new("ShaderNodeMath")
                    ad.operation = "MULTIPLY_ADD"
                    ad.inputs[1].default_value = key[3]
                    nt.links.new(n.outputs[0], ad.inputs[0])
                    nt.links.new(last, ad.inputs[2])
                    last = ad.outputs[0]
                fr = nt.nodes.new("ShaderNodeMath")
                fr.operation = "FRACT"
                nt.links.new(last, fr.inputs[0])
                cc = nt.nodes.new("ShaderNodeCombineXYZ")
                nt.links.new(fr.outputs[0], cc.inputs[0])
                cc.inputs[1].default_value = 1.0 if kind == "warm" else 0.0
                cc.inputs[2].default_value = 1.0
                nt.links.new(cc.outputs[0], e.inputs[0])
                nt.links.new(e.outputs[0], out.inputs[0])
                made[key] = m
            use = made[key]
        else:
            use = black
        data = o.data
        data.materials.clear()
        data.materials.append(use)
    for o in s.objects:
        if o.type == "LIGHT":
            o.hide_render = True
    world((0, 0, 0), 0.0)
    s.view_settings.view_transform = "Raw"
    s.cycles.use_denoising = False
    s.cycles.max_bounces = 0
    s.cycles.filter_width = 0.01
    s.render.resolution_x = width // quick
    s.render.resolution_y = height // quick
    s.cycles.samples = 4
    s.render.film_transparent = False
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def shimmer(o, kind, axis=2, scale=1.0, noise=0.0):
    o["shimmer"] = kind
    o["shimmer_axis"] = axis
    o["shimmer_scale"] = scale
    o["shimmer_noise"] = noise
    return o


class Panel:
    """A relief seen square on, laid out in a screen's units: x across, y down from the top left,
    z towards the eye. A unit is 0.01 of Blender's."""

    def __init__(self, across, down):
        self.w, self.h, self.s = across, down, 0.01

    def at(self, x, y, z=0.0):
        return ((x - self.w / 2) * self.s, (self.h / 2 - y) * self.s, z * self.s)

    def box(self, x, y, w, h, z, depth, m, bevel=1.0, name="plate"):
        """A plate whose top is at height z and which goes `depth` down."""
        s = self.s
        cx, cy, _ = self.at(x + w / 2, y + h / 2)
        return box((cx, cy, (z - depth / 2) * s), (w * s, h * s, depth * s), m, bevel * s, name=name)

    def well(self, slab, x, y, w, h, z, depth):
        """Sinks a well into slab (whose top is at z)."""
        s = self.s
        cx, cy, _ = self.at(x + w / 2, y + h / 2)
        return cut(slab, (cx, cy, (z - depth / 2 + 5) * s), (w * s, h * s, (depth + 10) * s))

    def stud(self, x, y, z, r, m, tall=1.5):
        cx, cy, _ = self.at(x, y)
        return cyl((cx, cy, (z + tall / 2) * self.s), r * self.s, tall * self.s, m, verts=12, bevel=0.3 * self.s)

    def bar(self, x0, y0, x1, y1, z, r, m):
        """A round bar lying from one place to another."""
        a, b = self.at(x0, y0, z), self.at(x1, y1, z)
        d = math.hypot(b[0] - a[0], b[1] - a[1])
        ang = math.atan2(b[1] - a[1], b[0] - a[0])
        return cyl(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, a[2]), r * self.s, d, m, rot=(0, math.pi / 2, ang), verts=20)

    def camera(self, zoom=1.0, origin=(0, 0)):
        """The view square on. With `zoom` and `origin` the sheet is seen larger: a place (x, y) lies at
        (2 * zoom * x + origin[0], 2 * zoom * y + origin[1]) pixels of a picture twice the sheet's size."""
        cx, cy = (self.w - origin[0]) / (2 * zoom), (self.h - origin[1]) / (2 * zoom)
        return camera(((cx - self.w / 2) * self.s, (self.h / 2 - cy) * self.s, 10),
                      ortho=self.w * self.s / zoom, rot=(0, 0, 0))

    def lights(self, strength=3.0, fill=0.35, col=(255, 250, 240)):
        sun((math.radians(44), math.radians(-22), math.radians(20)), strength, col, angle=0.1)
        world((150, 158, 176), fill)
