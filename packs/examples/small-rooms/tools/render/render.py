"""Renders the pieces of the three rooms and the people in them from Kenney's 3D kits, with Blender (5.3).

    blender -b --factory-startup --disable-autoexec -noaudio -P tools/render/render.py -- <bundle> <renders> [piece ...]

<bundle> is the folder of Kenney Game Assets All-in-1 that holds "2D assets" and "3D assets" (kenney.nl; every kit used
is CC0); <renders> a folder of your own, outside the pack, that the pictures go to. With no piece named all are
rendered (about 250 pictures). STILLS=1 in the environment renders only the first frame of what moves. The angle is
view.py's. tools/sheets.py makes the pack's files from the renders.

The view is an oblique one: fronts are upright and undistorted, and the floor is foreshortened by the angle. A place is
(x, d, z): across, away from the wall toward the eye, and up, in units of 64 pixels.
"""
import bpy, sys, os, math, random
from mathutils import Vector, Matrix
from bpy_extras.object_utils import world_to_camera_view
sys.dont_write_bytecode = True
argv = sys.argv[sys.argv.index('--')+1:]
ROOT, OUT = (os.path.abspath(p) for p in argv[:2]); ONLY = argv[2:]; os.makedirs(OUT, exist_ok=True)
K = ROOT+'/3D assets/'; T = ROOT+'/2D assets/Retro Textures Fantasy/PNG/'
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from view import DEPTH as KD, WALL as WR
TOP = WR*.75; MID = WR >= 8; FR = 15-WR      # the wall's height in units; a tall wall has a second beam at mid height; the floor's rows
FEW = os.environ.get('STILLS') == '1'
TH = math.atan(KD); COS = math.cos(TH)
KITS = {'pirate': 'Pirate Kit/Models/GLB format/', 'furn': 'Furniture Kit/Models/GLTF format/',
        'surv': 'Survival Kit/Models/GLB format/', 'food': 'Food Kit/Models/GLB format/',
        'grave': 'Graveyard Kit/Models/GLB format/', 'fantasy': 'Fantasy Town Kit/Models/GLB format/',
        'watercraft': 'Watercraft Pack/Models/GLB format/',
        'acc': 'Animated Characters Bundle/Accessories/GLB format/', 'body': 'Animated Characters Bundle/Models/GLB format/',
        'anim': 'Animated Characters Bundle/Animations/GLB format/'}
used = set()
sc = bpy.context.scene

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    global sc
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = 96
    sc.cycles.use_denoising = True; sc.cycles.max_bounces = 5
    sc.render.film_transparent = True; sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'; sc.view_settings.view_transform = 'Standard'
    sc.render.filter_size = 1.0
    sc.render.pixel_aspect_x = 1/COS; sc.render.pixel_aspect_y = 1
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    bg = w.node_tree.nodes.get('Background') or w.node_tree.nodes.new('ShaderNodeBackground')
    bg.inputs[0].default_value = (.62, .60, .78, 1); bg.inputs[1].default_value = .62
    l = bpy.data.lights.new('key', 'SUN'); l.energy = 3.0; l.color = (1, .74, .46); l.angle = math.radians(12)
    o = bpy.data.objects.new('key', l); sc.collection.objects.link(o)
    o.rotation_euler = (math.radians(42), math.radians(-24), 0)      # from above, before the wall, from the left
    MAT.clear()

def img(path):
    used.add(path.replace(ROOT+'/', '')); return bpy.data.images.load(path, check_existing=True)

MAT = {}
def tex_mat(name, tint=(1, 1, 1), box=None, rot=0):
    """A texture of Retro Textures Fantasy: on the mesh's UV map, or (box = units to a repeat) box-projected."""
    key = (name, tint, box, rot)
    if key in MAT: return MAT[key]
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
    b.inputs['Roughness'].default_value = .85; b.inputs['Specular IOR Level'].default_value = .15
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = img(T+name+'.png'); t.interpolation = 'Cubic'
    if box:
        mp = nt.nodes.new('ShaderNodeMapping'); g = nt.nodes.new('ShaderNodeNewGeometry')
        mp.inputs['Scale'].default_value = (1/box,)*3; mp.inputs['Rotation'].default_value = (0, rot, rot)
        nt.links.new(g.outputs['Position'], mp.inputs[0]); nt.links.new(mp.outputs[0], t.inputs[0])
        t.projection = 'BOX'; t.projection_blend = .1
    x = nt.nodes.new('ShaderNodeMix'); x.data_type = 'RGBA'; x.blend_type = 'MULTIPLY'; x.inputs[0].default_value = 1
    x.inputs[7].default_value = (*tint, 1); x.clamp_result = False
    nt.links.new(t.outputs[0], x.inputs[6]); nt.links.new(x.outputs[2], b.inputs['Base Color'])
    MAT[key] = m; return m

def flat(name, col, metal=0, rough=.6, emit=0, alpha=1):
    m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*col, 1); b.inputs['Metallic'].default_value = metal
    b.inputs['Roughness'].default_value = rough; b.inputs['Alpha'].default_value = alpha
    if emit: b.inputs['Emission Color'].default_value = (*col, 1); b.inputs['Emission Strength'].default_value = emit
    return m

def mesh(name, verts, faces, uvs, mat):
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); u = me.uv_layers.new()
    for i, uv in enumerate(uvs): u.data[i].uv = uv
    me.materials.append(mat); o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); return o

def box(x0, x1, d0, d1, z0, z1, mat, front=None):
    """A box from depth d0 (the back) to d1 (the front). `front`: another material on its front, its UV 0 to 1."""
    v = [(x, -d, z) for z in (z0, z1) for d in (d0, d1) for x in (x0, x1)]
    f = [(2, 3, 7, 6), (1, 0, 4, 5), (0, 2, 6, 4), (3, 1, 5, 7), (6, 7, 5, 4), (0, 1, 3, 2)]
    o = mesh('box', v, f, [(0, 0), (1, 0), (1, 1), (0, 1)]*6, mat)
    if front: o.data.materials.append(front); o.data.polygons[0].material_index = 1
    return o

def quad(x0, x1, z0, z1, d, mat, uv=(0, 0, 1, 1)):
    a, b, c, e = uv
    return mesh('quad', [(x0, -d, z0), (x1, -d, z0), (x1, -d, z1), (x0, -d, z1)], [(0, 1, 2, 3)],
                [(a, b), (c, b), (c, e), (a, e)], mat)

def floor(x0, x1, d0, d1, mat, rep=2., z=0, lng=4.):
    return mesh('floor', [(x0, -d1, z), (x1, -d1, z), (x1, -d0, z), (x0, -d0, z)], [(0, 1, 2, 3)],
                [(x0/rep, -d1/lng), (x1/rep, -d1/lng), (x1/rep, -d0/lng), (x0/rep, -d0/lng)], mat)

def lit(m):
    """The kit's unlit materials (a picture shown as it is) made ones that take the light."""
    nt = m.node_tree; b = nt.nodes.get('Principled BSDF')
    if b: return b
    t = [n for n in nt.nodes if n.type == 'TEX_IMAGE']; out = [n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'][0]
    b = nt.nodes.new('ShaderNodeBsdfPrincipled'); b.name = 'Principled BSDF'; nt.links.new(b.outputs[0], out.inputs[0])
    if t: nt.links.new(t[0].outputs[0], b.inputs['Base Color'])
    return b

def recolour(m, wood_tint, woodbox, iron=False):
    """A kit's own material: what is orange wood in it takes the plank texture; its violet greys turn warm."""
    if not m or m.get('done') or not m.use_nodes: return
    m['done'] = 1; nt = m.node_tree; b = lit(m)
    for l in list(b.inputs['Metallic'].links): nt.links.remove(l)
    for l in list(b.inputs['Roughness'].links): nt.links.remove(l)
    b.inputs['Metallic'].default_value = 0
    b.inputs['Roughness'].default_value = .7; b.inputs['Specular IOR Level'].default_value = .2
    inp = b.inputs['Base Color']
    if 'carpet' in m.name and 'White' not in m.name: inp.default_value = (.22, .03, .025, 1); return
    if 'plant' in m.name: inp.default_value = (.05, .13, .12, 1); return
    if inp.links: src = inp.links[0].from_socket
    else:
        r = nt.nodes.new('ShaderNodeRGB'); r.outputs[0].default_value = inp.default_value; src = r.outputs[0]
    sep = nt.nodes.new('ShaderNodeSeparateColor'); sep.mode = 'HSV'; nt.links.new(src, sep.inputs[0])
    def plug(n, i, v):
        if isinstance(v, bpy.types.NodeSocket): nt.links.new(v, n.inputs[i])
        else: n.inputs[i].default_value = v
    def m2(op, a, bb):
        n = nt.nodes.new('ShaderNodeMath'); n.operation = op; plug(n, 0, a); plug(n, 1, bb); return n.outputs[0]
    H, SA, V = sep.outputs[0], sep.outputs[1], sep.outputs[2]
    both = lambda a, b_, c: m2('MULTIPLY', m2('MULTIPLY', a, b_), c)
    orange = both(m2('GREATER_THAN', H, .025), m2('LESS_THAN', H, .115), m2('GREATER_THAN', SA, .3))
    violet = both(m2('GREATER_THAN', H, .58), m2('LESS_THAN', H, .82), m2('LESS_THAN', SA, 1.1))
    g = nt.nodes.new('ShaderNodeNewGeometry'); mp = nt.nodes.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (1/woodbox,)*3; nt.links.new(g.outputs['Position'], mp.inputs[0])
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = img(T+'floor_wood_planks_wide.png'); t.projection = 'BOX'; t.projection_blend = .1
    t.interpolation = 'Cubic'; nt.links.new(mp.outputs[0], t.inputs[0])
    def mix(kind, fac, a, bb):
        n = nt.nodes.new('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = kind; n.clamp_result = False
        plug(n, 0, fac); plug(n, 6, a); plug(n, 7, bb); return n.outputs[2]
    wood = mix('MULTIPLY', 1., t.outputs[0], (*wood_tint, 1))
    vv = m2('ADD', m2('MULTIPLY', V, .8), .45)
    cc = nt.nodes.new('ShaderNodeCombineColor')
    for i in range(3): nt.links.new(vv, cc.inputs[i])
    wood = mix('MULTIPLY', 1., wood, cc.outputs[0])
    gc = nt.nodes.new('ShaderNodeCombineColor')
    for i, k in enumerate((.36, .28, .20)): nt.links.new(m2('MULTIPLY', V, k), gc.inputs[i])
    out = mix('MIX', violet, mix('MIX', orange, src, wood), gc.outputs[0])
    if iron:        # (the graveyard's lantern is green: iron and brass here)
        green = both(m2('GREATER_THAN', H, .25), m2('LESS_THAN', H, .56), m2('GREATER_THAN', SA, .2))
        out = mix('MIX', green, out, (.20, .12, .045, 1))
    nt.links.new(out, inp)

def bounds(objs):
    dg = bpy.context.evaluated_depsgraph_get(); P = []
    for o in objs:
        if o.type == 'MESH' and not o.name.startswith('Icosphere'):
            e = o.evaluated_get(dg); P += [e.matrix_world @ v.co for v in e.data.vertices]
    return Vector([min(p[i] for p in P) for i in range(3)]), Vector([max(p[i] for p in P) for i in range(3)])

def bring(kit, name):
    before = set(bpy.data.objects); f = K+KITS[kit]+name+'.glb'; used.add(f.replace(ROOT+'/', ''))
    bpy.ops.import_scene.gltf(filepath=f); return [o for o in bpy.data.objects if o not in before]

def put(kit, name, x=0, d=0, z=0, h=None, w=None, dep=None, rot=0, tint=(1.9, 1.5, 1.05), woodbox=3.6, keep=False, tilt=0):
    """A model standing with the middle of its foot at (x, d, z), scaled to a height, or a width."""
    new = bring(kit, name)
    for o in new:
        if o.animation_data: o.animation_data_clear()
    piv = bpy.data.objects.new('piv', None); sc.collection.objects.link(piv)
    for o in new:
        if o.parent is None: o.parent = piv
    piv.rotation_euler = (math.radians(tilt), 0, math.radians(rot)); bpy.context.view_layer.update()
    lo, hi = bounds(new); size = hi-lo
    s = h/size.z if h else (w/size.x if w else 1)
    sx = w/size.x if w else s; sy = dep/size.y if dep else s
    piv.matrix_world = (Matrix.Translation((x, -d, z)) @ Matrix.Diagonal((sx, sy, s, 1)) @
                        Matrix.Translation(-Vector(((lo.x+hi.x)/2, (lo.y+hi.y)/2, lo.z))) @ piv.matrix_world)
    if not keep:
        for o in new:
            if o.type == 'MESH':
                for sl in o.material_slots: recolour(sl.material, tint, woodbox, kit == 'grave')
    bpy.context.view_layer.update()
    return piv, new

def catcher():
    o = floor(-20, 20, -20, 20, flat('c', (.5, .5, .5))); o.is_shadow_catcher = True

def lamp(x, d, z, e=60, col=(1, .62, .28), r=.12):
    l = bpy.data.lights.new('p', 'POINT'); l.energy = e; l.color = col; l.shadow_soft_size = r
    o = bpy.data.objects.new('p', l); o.location = (x, -d, z); sc.collection.objects.link(o); return o

def shoot(name, w, h, bottom=0, x0=0, free=False, z=0):
    """w by h cells of 64 by 48 pixels; `bottom`: how many cells of floor are below the wall's foot; for a `free`
    thing, that stands anywhere, the floor depth at the lower edge. `z`: how high the thing is to be stood."""
    render(name, w*64, h*48, x0+w/2, (bottom*KD if free else bottom*.75)-h*.375+z, w)

def render(name, pw, ph, xm, vm, wu):
    c = bpy.data.cameras.new('c'); c.type = 'ORTHO'; c.sensor_fit = 'HORIZONTAL'; c.ortho_scale = wu
    o = bpy.data.objects.new('c', c); sc.collection.objects.link(o); sc.camera = o
    o.rotation_euler = (math.pi/2-TH, 0, 0)
    o.location = Vector((xm, -vm/KD, 0)) - Vector((0, COS, -math.sin(TH)))*60; c.clip_end = 200
    sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = pw, ph, 100
    bpy.context.view_layer.update()
    a = world_to_camera_view(sc, o, Vector((xm, -vm/KD, 0))); b = world_to_camera_view(sc, o, Vector((xm+.5, -vm/KD, 1)))
    got = ((b.x-a.x)*pw, (b.y-a.y)*ph); want = (.5*pw/wu, pw/wu)
    assert abs(got[0]-want[0]) < .02 and abs(got[1]-want[1]) < .02, (got, want)
    sc.render.filepath = os.path.join(OUT, name+'.png'); bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(o)

P = {}
def piece(f): P[f.__name__] = f; return f
WT = (1.4, 1.14, .88)       # the tint that warms the textures' brown
PL = (1.25, 1.08, .86)      # and their plaster
WA = (1.45, 1.12, .88)
HALF = math.pi/2
def beam(rot=0): return tex_mat('floor_wood_planks_wide', (1.05, .82, .62), 3.1, rot=rot)

# ---- walls: a strip two cells wide and six high, the wall's foot at the bottom
def foot(i):
    box(i, i+2, -.2, .06, 0, 1.4, beam(), front=tex_mat('wall_wood_trimsheet', WA))
    box(i, i+2, -.2, .16, 1.4, 1.52, beam(HALF)); box(i, i+2, -.2, .12, 0, .16, beam(HALF))
def upper(x0, x1, mat, v=.88/3.1, v0=.02):
    """What is above the doors: a beam, and in a taller wall more of the wall and a second beam under the ceiling."""
    if WR == 6: box(x0, x1, -.2, .3, 4.12, 4.6, beam(HALF)); return
    lo = 4.5 if MID else 4.1
    for i in range(x0, x1, 2): quad(i, i+2, lo, TOP+.2, -.05, mat, (0, v0, 1, v0+v*(TOP+.2-lo)))
    for i in range(x0, x1+1, 2): box(i-.165, i+.165, -.2, .19, 4.1, TOP, beam())
    if MID: box(x0, x1, -.2, .3, 4.12, 4.5, beam(HALF))
    else: box(x0, x1, -.2, .12, 4.08, 4.26, beam(HALF))
    box(x0, x1, -.2, .3, TOP-.42, TOP+.4, beam(HALF))
def wallbase(x0=-2, x1=4, skip=(), nopost=()):
    for i in range(x0, x1, 2):
        if i in skip: continue
        quad(i, i+2, 1.4, 4.5, -.02, tex_mat('wall_timber', PL), (0, .02, 1, .9)); foot(i)
    upper(x0, x1, tex_mat('wall_timber', PL))
    for i in range(x0, x1+1, 2):
        if i not in nopost: box(i-.17, i+.17, -.2, .2, 0, 4.2, beam())
    floor(x0, x1, 0, 6, tex_mat('floor_wood_planks', WT))

@piece
def wall_plain(): wallbase(); shoot('wall_plain', 2, WR)
@piece
def wall_brace():
    wallbase(skip=(0,)); quad(0, 2, 1.52, 4.12, 0, tex_mat('wall_timber_structure_cross', PL)); foot(0); shoot('wall_brace', 2, WR)
def emissive(m, power=1.):
    nt = m.node_tree; b = nt.nodes['Principled BSDF']; t = [n for n in nt.nodes if n.type == 'TEX_IMAGE'][0]
    s = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(t.outputs[0], s.inputs[0])
    g = nt.nodes.new('ShaderNodeMath'); g.operation = 'GREATER_THAN'; g.inputs[1].default_value = .5; nt.links.new(s.outputs[0], g.inputs[0])
    nt.links.new(t.outputs[0], b.inputs['Emission Color']); nt.links.new(g.outputs[0], b.inputs['Emission Strength'])
def door(tex, name, lit=False):
    wallbase(skip=(0,)); m = tex_mat(tex, (1.8, 1.45, 1.15))
    if lit: emissive(m)
    quad(0, 2, 0, 4.12, 0, m); box(.1, .22, 0, .1, 0, 4.1, beam()); box(1.78, 1.9, 0, .1, 0, 4.1, beam()); shoot(name, 2, WR)
@piece
def door_quay(): door('door_wood_window', 'door_quay')
@piece
def door_workshop(): door('door_wood_window_lit', 'door_workshop', True)
@piece
def window_harbour():
    wallbase(-2, 6, skip=(0, 2), nopost=(2,))
    for i in (0, 2):
        foot(i); box(i, i+2, -.2, 0, 1.5, 1.72, beam(HALF)); quad(i, i+2, 3.9, 4.15, 0, tex_mat('wall_timber', PL), (0, 0, 1, .12))
        m = tex_mat('window_square_vertical', (1.6, 1.3, 1.0))
        if i == 0:
            nt = m.node_tree; b = nt.nodes['Principled BSDF']; t = [n for n in nt.nodes if n.type == 'TEX_IMAGE'][0]
            s = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(t.outputs[0], s.inputs[0])
            g = nt.nodes.new('ShaderNodeMath'); g.operation = 'GREATER_THAN'; nt.links.new(s.outputs[0], g.inputs[0]); nt.links.new(s.outputs[2], g.inputs[1])
            nt.links.new(g.outputs[0], b.inputs['Alpha'])     # the panes are bluer than red: cut out
        quad(i, i+2, 1.72, 3.9, 0, m)
    box(-.05, 4.05, 0, .34, 1.56, 1.72, beam(HALF))
    e = bpy.data.materials.new('view'); e.use_nodes = True; nt = e.node_tree; nt.nodes.clear()
    o = nt.nodes.new('ShaderNodeOutputMaterial'); em = nt.nodes.new('ShaderNodeEmission'); t = nt.nodes.new('ShaderNodeTexImage')
    t.image = bpy.data.images.load(OUT+'/harbour_view.png'); nt.links.new(t.outputs[0], em.inputs[0]); nt.links.new(em.outputs[0], o.inputs[0])
    quad(-.3, 4.3, 1.5, 4.0, -.12, e); shoot('window_harbour', 4, WR)
def flame(x, d, z, s=1., on=True): quad(x-.1*s, x+.1*s, z, z+.28*s, d, flat('flame', (1, .62, .22), emit=9 if on else 0))
@piece
def lamp_wall():
    for on in (0, 1):
        reset(); wallbase(-4, 6); box(.95, 1.05, 0, .55, 3.5, 3.6, flat('iron', (.05, .045, .04)))
        put('grave', 'lantern-glass', 1, .45, 2.62, h=.88); flame(1, .45, 2.8, 1, on)
        if on: lamp(1, .95, 3.0, 55)
        shoot('lamp_wall_%d' % on, 2, WR)

# ---- floors
def flr(tex, name, tint=WT, wall=False):
    if wall: wallbase(-4, 6)
    floor(-6, 8, 0, 34, tex_mat(tex, tint), z=.001, lng=2. if 'stone' in tex else 4.*math.sqrt(.75/KD))
    shoot(name, 2, FR, bottom=FR)          # (one strip from the wall's foot to the picture's lower edge)
P['floor_by_wall'] = lambda: flr('floor_wood_planks', 'floor_by_wall', wall=True)

# ---- furniture: the Furniture Kit's, its flat wood given the plank texture
def rope(x, d, z, r=.32, n=4, t=.075):
    m = flat('rope', (.55, .38, .19), rough=.95)
    for i in range(n):
        bpy.ops.mesh.primitive_torus_add(location=(x+random.uniform(-.02, .02), -d, z+t+i*t*1.7), major_radius=r, minor_radius=t, major_segments=40, minor_segments=10)
        bpy.context.object.data.materials.append(m); bpy.ops.object.shade_smooth()

def counter(x0, x1, name):
    for i in range(0, 6, 2):
        p, new = put('furn', 'kitchenBar', i+1, .55, h=1.7, w=2.0, dep=1.2)
        for o in new:
            if o.type == 'MESH':
                for sl in o.material_slots:
                    if 'metal' in sl.material.name: sl.material = tex_mat('floor_wood_planks_wide', (2.3, 1.8, 1.25), 3.6)
        hi = bounds(new)[1]; fr = -min((o.matrix_world @ v.co).y for o in new if o.type == 'MESH' for v in o.data.vertices if (o.matrix_world @ v.co).z < .8)
        box(i+.1, i+1.9, fr, fr+.03, .12, 1.42, beam(), front=tex_mat('wall_wood_trimsheet', (1.9, 1.45, 1.05)))
    catcher(); shoot(name, x1-x0, 4, bottom=1.6, x0=x0, free=True)
@piece
def counter_left(): counter(0, 2, 'counter_left')
@piece
def counter_middle(): counter(2, 4, 'counter_middle')
@piece
def counter_right(): counter(4, 6, 'counter_right')

BOT = [('pirate', 'bottle', .74), ('pirate', 'bottle-large', .74), ('food', 'honey', .5), ('food', 'bottle-oil', .72)]
def row(z, kinds, x=.34):
    while x < 1.7:
        k, n, h = random.choice(kinds); p, new = put(k, n, x, .5, z, h=h); lo, hi = bounds(new); x += max(.24, hi.x-lo.x)+.07
def shelf(name, fill):
    """The kit's open bookcase; its boards are found by looking down on it, and goods stood on them."""
    p, new = put('furn', 'bookcaseOpen', 1, .4, h=3.5, w=1.88, dep=.8)
    dg = bpy.context.evaluated_depsgraph_get(); zs = []; z = 5; box(.12, 1.88, .02, .04, .5, 3.4, tex_mat('floor_wood_planks_wide', (.62, .47, .36), 3.6))
    while True:
        hit, loc, nrm, *_ = sc.ray_cast(dg, Vector((1.02, -.5, z)), Vector((0, 0, -1)))
        if not hit or loc.z < .02: break
        if nrm.z > .5: zs.append(loc.z)
        z = loc.z-.01
    zs = sorted(zs)
    random.seed(name); fill(zs); catcher(); shoot(name, 2, 6, bottom=1)
@piece
def shelf_jars():
    def f(z):
        for q in z[1:-1]: row(q, BOT)
        put('pirate', 'crate', .58, .5, z[0], h=.5, w=.66, dep=.6); put('pirate', 'crate-bottles', 1.4, .5, z[0], h=.75, w=.7, dep=.6)
    shelf('shelf_jars', f)
@piece
def shelf_rope():
    def f(z):
        rope(.6, .5, z[1], .24, 4, .06); rope(1.35, .5, z[1], .25, 5, .06)
        for x in (.45, .85, 1.3): put('furn', 'books', x, .5, z[-2], h=.36)
        for q in z[2:-2]: row(q, BOT)
        put('surv', 'bucket', .55, .5, z[0], h=.55); put('pirate', 'crate', 1.35, .5, z[0], h=.5, w=.7, dep=.6)
    shelf('shelf_rope', f)
@piece
def shelf_ship():
    def f(z):
        put('pirate', 'barrel', .5, .5, z[0], h=.62, woodbox=1.5); put('pirate', 'barrel', 1.05, .5, z[0], h=.62, woodbox=1.5); rope(1.5, .5, z[0], .2, 4, .05)
        for q in z[1:-1]:
            if q != z[2]: row(q, BOT)
        # the ship in a bottle: Pirate Kit's small ship in a bottle of clear glass on its side
        put('pirate', 'ship-small', .9, .5, z[2]+.12, h=.5, rot=70)
        g = flat('glass', (.75, .95, .9), rough=.5, alpha=.09)
        bpy.ops.mesh.primitive_uv_sphere_add(location=(.9, -.5, z[2]+.36), segments=32, ring_count=16); o = bpy.context.object; o.scale = (.52, .28, .3); o.data.materials.append(g); bpy.ops.object.shade_smooth()
        bpy.ops.mesh.primitive_cylinder_add(location=(1.48, -.5, z[2]+.36), radius=.08, depth=.26, rotation=(0, HALF, 0)); bpy.context.object.data.materials.append(g)
        bpy.ops.mesh.primitive_cylinder_add(location=(1.62, -.5, z[2]+.36), radius=.07, depth=.1, rotation=(0, HALF, 0)); bpy.context.object.data.materials.append(flat('cork', (.5, .3, .15)))
        for x in (.6, 1.2): box(x-.05, x+.05, .3, .7, z[2], z[2]+.1, beam())
    shelf('shelf_ship', f)

@piece
def barrel(): put('pirate', 'barrel', 1, 1.0, h=1.5, w=1.35, dep=1.35); catcher(); shoot('barrel', 2, 4, bottom=2, free=True)
@piece
def barrels():
    for x, d, z, t in ((.78, .95, 0, 0), (2.2, 1.0, 0, 45), (1.48, .97, 1.45, 90)): put('pirate', 'barrel', x, d, z, h=1.45, w=1.36, dep=1.36, rot=t)
    catcher(); shoot('barrels', 3, 6, bottom=2, free=True)
@piece
def crates():
    put('pirate', 'crate', .8, .9, h=.95, w=1.4, dep=1.3, rot=4); put('pirate', 'crate-bottles', 2.2, 1.05, h=1.15, w=1.25, dep=1.15, rot=-5); put('pirate', 'crate', .78, .85, .95, h=.8, w=1.1, dep=1.0, rot=-6)
    rope(.8, .85, 1.7, .28, 2, .07); catcher(); shoot('crates', 3, 5, bottom=2, free=True)
@piece
def table():
    put('furn', 'table', 1.5, 1, h=1.35, w=2.7, dep=1.5)
    box(.75, 1.9, .55, 1.45, 1.351, 1.37, flat('chart', (.8, .68, .45)))
    m = flat('ink', (.25, .2, .22))
    for i, (x, d, w) in enumerate(((.9, .7, .5), (1.2, .85, .55), (1.0, 1.05, .35), (1.3, 1.25, .4))): box(x, x+w, d, d+.03, 1.37, 1.374, m)
    put('furn', 'books', 2.3, .75, 1.36, h=.35); put('grave', 'lantern-glass', 2.35, 1.3, 1.36, h=.62)
    flame(2.35, 1.3, 1.46, .8); lamp(2.35, 1.6, 1.9, 7); catcher(); shoot('table', 3, 4, bottom=2, free=True)
@piece
def stool(): put('furn', 'stoolBar', .5, 1.25, h=1.05); catcher(); shoot('stool', 1, 3, bottom=2, free=True)
@piece
def chair(): put('furn', 'chair', .5, 1.2, h=1.6, w=.8, dep=.8); catcher(); shoot('chair', 1, 3, bottom=2, free=True)
@piece
def drawers(): put('furn', 'sideTableDrawers', 1, .5, h=1.35, w=1.8, dep=.95); catcher(); shoot('drawers', 2, 3, bottom=1)
@piece
def bucket(): put('surv', 'bucket', .5, 1.4, h=.65); catcher(); shoot('bucket', 1, 2, bottom=2, free=True)
@piece
def rope_coil(): rope(.5, 1.3, 0, .32, 4, .07); catcher(); shoot('rope_coil', 1, 2, bottom=2, free=True)
@piece
def rug():
    p, new = put('furn', 'rugRectangle', 2, 1.5, .005, w=3.8, dep=2.75, h=.03, keep=True)
    for o in new:
        if o.type == 'MESH':
            for sl in o.material_slots:
                b = sl.material.node_tree.nodes['Principled BSDF']; b.inputs['Roughness'].default_value = .95; b.inputs['Metallic'].default_value = 0
                b.inputs['Base Color'].default_value = (.36, .20, .07, 1) if 'Darker' in sl.material.name else (.17, .025, .025, 1)
    catcher(); shoot('rug', 4, 3, bottom=3, free=True)
@piece
def paddles():
    put('pirate', 'tool-paddle', .3, .3, h=2.5, rot=62); put('pirate', 'tool-paddle', .72, .34, h=2.3, rot=-65); catcher(); shoot('paddles', 1, 5, bottom=1)
@piece
def lantern(): put('grave', 'lantern-glass', .5, .6, h=.8); flame(.5, .6, .14); shoot('lantern', 1, 4, bottom=1.6, free=True, z=1.7)
@piece
def bell():
    m = flat('brass', (.62, .36, .08), rough=.35)
    bpy.ops.mesh.primitive_uv_sphere_add(location=(.5, -.6, .1), segments=32, ring_count=16); o = bpy.context.object; o.scale = (.2, .2, .2); o.data.materials.append(m); bpy.ops.object.shade_smooth()
    box(.28, .72, .38, .82, 0, .09, beam()); box(.47, .53, .57, .63, .28, .38, m); shoot('bell', 1, 4, bottom=1.6, free=True, z=1.7)
@piece
def books(): put('furn', 'books', .5, .6, h=.38); shoot('books', 1, 4, bottom=1.6, free=True, z=1.7)

@piece
def clock():
    """The tide clock: the bookcase of the kit for its case, a dial and hands of our own. Frames: (hand, swing)."""
    wood = tex_mat('floor_wood_planks_wide', (1.9, 1.35, .9), 3.4); dark = tex_mat('floor_wood_planks', (.5, .36, .26), 3.4)
    brass = flat('brass', (.85, .55, .16), metal=.6, rough=.35); face = flat('face', (.82, .74, .55)); ink = flat('ink', (.04, .05, .10))
    box(.1, 1.14, 0, .5, 0, .28, wood); box(.22, 1.02, 0, .4, .28, 2.05, wood); box(.33, .91, .4, .402, .4, 1.95, dark)
    box(.08, 1.16, 0, .5, 2.05, 3.1, wood); box(.02, 1.22, 0, .56, 3.1, 3.22, wood)
    def disc(r, d, m, t=.02):
        bpy.ops.mesh.primitive_cylinder_add(location=(.62, -d, 2.58), radius=r, depth=t, rotation=(HALF, 0, 0), vertices=48); bpy.context.object.data.materials.append(m)
    disc(.44, .51, brass, .06); disc(.37, .55, face)
    for i in range(12):
        a = i*math.pi/6; bpy.ops.mesh.primitive_cube_add(size=1, location=(.62+.31*math.sin(a), -.565, 2.58+.31*math.cos(a))); o = bpy.context.object; o.scale = (.03, .01, .07 if i % 3 else .1); o.rotation_euler = (0, a, 0); o.data.materials.append(ink)
    def stick(L, w, m, d):
        o = box(-w/2, w/2, 0, .012, 0, L, m); o.location = (.62, -d, 2.58); return o
    big = stick(.3, .045, ink, .575); small = stick(.2, .06, ink, .59)
    rod = box(-.012, .012, 0, .012, -1.35, 0, brass); rod.location = (.62, -.41, 1.95)
    bpy.ops.mesh.primitive_cylinder_add(location=(0, 0, -1.3), radius=.13, depth=.03, rotation=(HALF, 0, 0), vertices=32); bob = bpy.context.object; bob.data.materials.append(brass); bob.parent = rod
    sc.cycles.samples = 64
    fr = [(0, 0)]+[(-360*i/4, 0) for i in range(1, 5)]+[(30, s) for s in (10, 6, 0, -6, -10, -6, 0, 6)]+[(30, s) for s in (10, 0, -10, 0)]
    for i, (hand, sw) in enumerate(fr):
        if FEW and i: break
        big.rotation_euler.y = math.radians(180 if i == 0 else 180+hand*2); small.rotation_euler.y = math.radians(150 if i == 0 else 150+hand); rod.rotation_euler.y = math.radians(sw*.9)
        render('clock_%02d' % i, 88, 232, .62, (0+.5)*KD+.1-232/128, 88/64)

GAP = TOP-.42-4.6           # the room between a tall wall's two beams
def loft(name, w, fill):
    """A plank on the lower beam, and what is kept up there."""
    box(.1, w-.1, 0, .85, 4.5, 4.6, beam(HALF)); fill(min(1., GAP*.62)); shoot(name, w, WR)
@piece
def loft_stores():
    def f(s):
        for x in (.75, 1.6): put('pirate', 'barrel', x, .45, 4.6, h=s, w=.9*s, dep=.8, woodbox=1.5)
        put('pirate', 'crate', 2.5, .45, 4.6, h=.7*s, w=.9*s, dep=.7); rope(3.35, .45, 4.6, .28*s, 4, .06)
    loft('loft_stores', 4, f)
@piece
def loft_goods():
    def f(s):
        put('pirate', 'crate-bottles', .7, .45, 4.6, h=.9*s, w=.9*s, dep=.7); rope(1.55, .45, 4.6, .28*s, 5, .06)
        for x in (2.1, 2.45, 2.8): put('pirate', 'bottle-large', x, .45, 4.6, h=.8*s)
        put('pirate', 'crate', 3.4, .45, 4.6, h=.7*s, w=.8*s, dep=.7)
    loft('loft_goods', 4, f)
@piece
def ship_hung():
    """The Pirate Kit's small ship as a model on two lines, over the window."""
    s = min(1.7, GAP*.72); z = 4.62+(GAP-s)*.35; put('pirate', 'ship-small', 1.5, .8, z, h=s, rot=78)
    m = flat('line', (.35, .26, .16))
    for x in (1.1, 1.9): box(x-.015, x+.015, .8, .83, z+s*.45, TOP, m)
    shoot('ship_hung', 3, WR)

@piece
def harbour_view():
    sc.render.film_transparent = False; sc.render.pixel_aspect_x = 1
    bg = sc.world.node_tree.nodes['Background']; nt = sc.world.node_tree
    c = nt.nodes.new('ShaderNodeTexCoord'); s = nt.nodes.new('ShaderNodeSeparateXYZ'); r = nt.nodes.new('ShaderNodeValToRGB')
    nt.links.new(c.outputs['Generated'], s.inputs[0]); nt.links.new(s.outputs[2], r.inputs[0]); nt.links.new(r.outputs[0], bg.inputs[0])
    e = r.color_ramp.elements; e[0].position = 0; e[0].color = (.75, .28, .16, 1); e[1].position = .45; e[1].color = (.035, .03, .12, 1)
    x = e.new(.12); x.color = (.32, .12, .22, 1); bg.inputs[1].default_value = 1.0
    k = [o for o in sc.objects if o.name == 'key'][0]; k.data.energy = 1.2; k.data.color = (.8, .75, 1); k.rotation_euler = (math.radians(60), math.radians(30), 0)
    w = flat('sea', (.02, .06, .12), rough=.12); q = w.node_tree; n = q.nodes.new('ShaderNodeTexNoise'); b = q.nodes.new('ShaderNodeBump'); g = q.nodes.new('ShaderNodeNewGeometry'); mp = q.nodes.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (.5, 1.6, 1); q.links.new(g.outputs['Position'], mp.inputs[0]); q.links.new(mp.outputs[0], n.inputs['Vector']); n.inputs['Scale'].default_value = 1.4
    b.inputs['Strength'].default_value = .35; q.links.new(n.outputs[0], b.inputs['Height']); q.links.new(b.outputs[0], q.nodes['Principled BSDF'].inputs['Normal'])
    floor(-200, 200, -400, 40, w)
    put('pirate', 'ship-medium', -4.4, -17, -.6, h=9, rot=70); put('pirate', 'ship-small', 5.6, -27, -.6, h=8.5, rot=-60)
    put('pirate', 'boat-row-small', 2.2, -8, -.2, w=2.6, rot=20)
    bpy.ops.mesh.primitive_uv_sphere_add(location=(4.0, 80, 27), radius=3.0); bpy.context.object.data.materials.append(flat('moon', (1, .88, .66), emit=1.0))
    lamp(2, -10, 3, 60)
    cam = bpy.data.cameras.new('v'); cam.lens = 38; o = bpy.data.objects.new('v', cam); sc.collection.objects.link(o); o.location = (0, 0, 3.2); o.rotation_euler = (math.radians(95), 0, 0); sc.camera = o
    sc.render.resolution_x, sc.render.resolution_y = 588, 320; sc.render.filepath = OUT+'/harbour_view.png'; bpy.ops.render.render(write_still=True)

exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'people.py')).read())

exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'workshop.py')).read())
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'quay.py')).read())
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'overview.py')).read())
names = ONLY or [n for n in P if not (n.startswith('loft') and WR < 8 or n == 'ship_hung' and WR < 9)]
if {'window_harbour', 'swall_window'} & set(names) and not os.path.exists(OUT+'/harbour_view.png') and 'harbour_view' not in names: names.insert(0, 'harbour_view')
names.sort(key=lambda n: n != 'harbour_view')
for n in names:
    reset(); random.seed(1); P[n](); print('DONE', n, flush=True)
with open(OUT+'/used.txt', 'a') as f: f.write('\n'.join(sorted(used))+'\n')
