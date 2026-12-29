"""Run by render.py: the quay before the chandlery at dusk. The chandlery's front has the timber, the door and the
window that the shop has inside; ships, jetty, tower and rocks are the Pirate Kit's, a sailing boat and a buoy the
Watercraft Pack's, the lamp post and the cart the Fantasy Town Kit's."""
SEA = -.9                       # the water is as far under the quay
STONE = (1.05, .92, .86)

def dusk():
    """The sky as the shop's window shows it, painted on a far wall: this view has no horizon of its own."""
    m = bpy.data.materials.new('dusk'); m.use_nodes = True; nt = m.node_tree; nt.nodes.clear()
    o = nt.nodes.new('ShaderNodeOutputMaterial'); e = nt.nodes.new('ShaderNodeEmission'); r = nt.nodes.new('ShaderNodeValToRGB')
    g = nt.nodes.new('ShaderNodeNewGeometry'); s = nt.nodes.new('ShaderNodeSeparateXYZ'); f = nt.nodes.new('ShaderNodeMapRange')
    n = nt.nodes.new('ShaderNodeTexNoise'); mp = nt.nodes.new('ShaderNodeMapping'); a = nt.nodes.new('ShaderNodeMath'); a.operation = 'MULTIPLY_ADD'
    nt.links.new(g.outputs['Position'], s.inputs[0]); nt.links.new(g.outputs['Position'], mp.inputs[0]); mp.inputs['Scale'].default_value = (.12, 1, .9)
    nt.links.new(mp.outputs[0], n.inputs['Vector']); n.inputs['Scale'].default_value = 1.1; n.inputs['Detail'].default_value = 5
    nt.links.new(n.outputs[0], a.inputs[0]); a.inputs[1].default_value = 1.5; nt.links.new(s.outputs[2], a.inputs[2])       # (bands of cloud)
    f.inputs['From Min'].default_value = -.6; f.inputs['From Max'].default_value = 3.3
    nt.links.new(a.outputs[0], f.inputs[0]); nt.links.new(f.outputs[0], r.inputs[0]); nt.links.new(r.outputs[0], e.inputs[0]); nt.links.new(e.outputs[0], o.inputs[0])
    c = r.color_ramp.elements; c[0].position = 0; c[0].color = (.93, .42, .17, 1); c[1].position = 1; c[1].color = (.045, .045, .17, 1)
    x = c.new(.22); x.color = (.62, .22, .20, 1); x = c.new(.5); x.color = (.22, .10, .24, 1)
    return m

def water():
    w = flat('sea', (.035, .085, .14), rough=.22); q = w.node_tree
    n = q.nodes.new('ShaderNodeTexNoise'); b = q.nodes.new('ShaderNodeBump'); g = q.nodes.new('ShaderNodeNewGeometry'); mp = q.nodes.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (.7, .34, 1); q.links.new(g.outputs['Position'], mp.inputs[0]); q.links.new(mp.outputs[0], n.inputs['Vector'])
    n.inputs['Scale'].default_value = 1.6; n.inputs['Detail'].default_value = 4; b.inputs['Strength'].default_value = .5; q.links.new(n.outputs[0], b.inputs['Height'])
    q.links.new(b.outputs[0], q.nodes['Principled BSDF'].inputs['Normal']); return w

def roof(x0, x1, eave, d, up=4.6, back=3.4):
    """A tiled roof from its eave (its height and how far it stands out) back and up out of the picture."""
    m = tex_mat('roof_clay_red_center', (.95, .72, .66))
    n = math.ceil((x1-x0)/2); rows = 3
    for i in range(n):
        a, b = x0+i*2, min(x0+i*2+2, x1)
        for k in range(rows):
            z0, z1 = eave+up*k/rows, eave+up*(k+1)/rows; e0, e1 = d-(d+back)*k/rows, d-(d+back)*(k+1)/rows
            mesh('roof', [(a, -e0, z0), (b, -e0, z0), (b, -e1, z1), (a, -e1, z1)], [(0, 1, 2, 3)], [(0, 0), ((b-a)/2, 0), ((b-a)/2, 1), (0, 1)], m)
    box(x0, x1, d-.12, d+.04, eave-.16, eave+.06, beam(HALF))

def glowing(m, power):
    """The panes' light: the door's of the shop is seen by day's eyes; out here it is dark, and less is as bright."""
    emissive(m); nt = m.node_tree; b = nt.nodes['Principled BSDF']; g = nt.nodes.new('ShaderNodeMath'); g.operation = 'MULTIPLY'
    nt.links.new(b.inputs['Emission Strength'].links[0].from_socket, g.inputs[0]); g.inputs[1].default_value = power
    nt.links.new(g.outputs[0], b.inputs['Emission Strength']); b.inputs['Base Color'].links and nt.links.remove(b.inputs['Base Color'].links[0])
    t = [n for n in nt.nodes if n.type == 'TEX_IMAGE'][0]; x = nt.nodes.new('ShaderNodeMix'); x.data_type = 'RGBA'; x.blend_type = 'MULTIPLY'
    x.inputs[0].default_value = 1; x.inputs[7].default_value = (.9, .72, .56, 1); nt.links.new(t.outputs[0], x.inputs[6]); nt.links.new(x.outputs[2], b.inputs['Base Color'])

def front():
    """The chandlery: its door to the quay, its window lit, a second floor under the eave."""
    W0, W1 = 0, 12
    for i in range(W0, W1, 2):
        if i != 8:
            if i not in (4, 6): quad(i, i+2, 1.4, 4.3, -.02, tex_mat('wall_timber', PL), (0, .02, 1, .84))
            foot(i)
        quad(i, i+2, 4.5, 6.4, -.02, tex_mat('wall_timber_structure_cross' if i in (2, 10) else 'wall_timber', PL), (0, .02, 1, .62))
    for i in range(W0, W1+1, 2): box(i-.17, i+.17, -.2, .2, 0, 6.4, beam())
    box(W0, W1, -.2, .3, 4.12, 4.52, beam(HALF))
    m = tex_mat('door_wood_window_lit', (1.8, 1.45, 1.15)); glowing(m, .75)
    quad(8, 10, 0, 4.12, 0, m); box(8.1, 8.22, 0, .1, 0, 4.1, beam()); box(9.78, 9.9, 0, .1, 0, 4.1, beam())
    m = tex_mat('window_square_vertical_lit', (1.6, 1.3, 1.0)); glowing(m, .62)
    for i in (4, 6):
        box(i, i+2, -.2, 0, 1.5, 1.72, beam(HALF)); quad(i, i+2, 1.72, 3.9, 0, m); quad(i, i+2, 3.9, 4.15, 0, tex_mat('wall_timber', PL), (0, 0, 1, .12))
    box(3.95, 8.05, 0, .36, 1.54, 1.72, beam(HALF))
    for i in (0, 6):
        m2 = tex_mat('window_square_divided', (1.5, 1.25, 1.0)); quad(i+.35, i+1.65, 4.72, 6.0, .01, m2)
    roof(W0-.3, W1+.35, 6.15, 1.2)
    box(8, 10, 0, 1.0, 0, .12, tex_mat('floor_stone_pattern_small', STONE, 2.))                                  # the step
    # the sign: a ship on a board, hung from an iron arm between the door and the window
    iron = flat('iron', (.05, .045, .04)); box(10.55, 10.63, 0, 1.5, 3.98, 4.06, iron)
    for x in (10.12, 11.02): box(x, x+.03, .9, .93, 3.62, 4.0, iron)
    box(9.98, 11.2, .86, .98, 2.72, 3.66, tex_mat('floor_wood_planks_wide', (.8, .55, .4), 3.)); box(10.1, 11.08, .98, 1.0, 2.82, 3.56, flat('board', (.10, .20, .22)))
    put('pirate', 'ship-small', 10.6, 1.06, 2.88, h=.62, rot=90)
    put('grave', 'lantern-glass', 7.98, .5, 2.7, h=.9); flame(7.98, .5, 2.9, 1); box(7.93, 8.03, 0, .6, 3.56, 3.65, iron); lamp(7.98, 1.0, 3.0, 90)
    lamp(9, 2.2, 2.4, 110); lamp(5, 2.6, 2.6, 130); lamp(7, 2.6, 2.6, 130)

@piece
def quay():
    sc.render.film_transparent = False
    k = [o for o in sc.objects if o.name == 'key'][0]; k.data.energy = 1.7; k.data.color = (1, .62, .40); k.rotation_euler = (math.radians(50), math.radians(24), 0)
    bg = sc.world.node_tree.nodes['Background']; bg.inputs[0].default_value = (.40, .38, .66, 1); bg.inputs[1].default_value = .62
    front()
    # the quay: flags, a kerb of dressed stone along the water
    floor(-2, 22, 0, 24, tex_mat('floor_stone_pattern', STONE), rep=3., lng=6.)
    floor(11.9, 22, -.5, 0, tex_mat('floor_stone_pattern', STONE), rep=3., lng=6.)
    box(11.9, 22, -.95, -.35, -.3, .1, tex_mat('wall_stone', (1.1, .95, .85), 2.))
    # the harbour behind it
    floor(-40, 60, -23, 0, water(), z=SEA); quad(-30, 50, -6, 12, -23, dusk())
    bpy.ops.mesh.primitive_uv_sphere_add(location=(14.75, 22.6, .15), radius=.5); bpy.context.object.data.materials.append(flat('sun', (1, .50, .20), emit=1.0))
    # a jetty with the courier's boat at it
    for i in range(5): put('pirate', 'structure-platform-dock', 13.45, -1.9-i*1.9, SEA, w=2.0, h=.95, dep=1.95)
    put('pirate', 'boat-row-large', 15.75, -7.6, SEA-.1, w=2.9, rot=72)
    for x, d in ((12.35, -.6), (14.65, -.6), (17.2, -.6), (19.4, -.6)): put('fantasy', 'pillar-wood', x, d, 0, h=.62, w=.34, dep=.34)
    rope(12.35, -.6, .12, .24, 3, .05); rope(17.2, -.6, .12, .24, 3, .05)
    # ships at their moorings, a sail coming in, the light on the point
    put('pirate', 'ship-medium', 18.9, -13, SEA-.3, h=5.6, rot=74)
    put('watercraft', 'boat-sail-a', 16.1, -20.5, SEA-.1, h=1.0, rot=100)
    put('watercraft', 'buoy', 14.9, -13.5, SEA-.1, h=.5)
    put('pirate', 'rocks-c', 12.3, -21.2, SEA-.15, h=.7, w=2.6); put('pirate', 'tower-complete-small', 12.75, -21.6, SEA+.2, h=1.9)
    # the lamp post on the quay's edge
    put('fantasy', 'lantern', 15.9, .7, 0, h=3.7); lamp(15.9, 1.1, 3.1, 130); flame(15.9, .98, 2.86, .8)
    put('pirate', 'barrel', .75, 1.0, 0, h=1.45, w=1.2, dep=1.2, woodbox=1.5); put('pirate', 'crate', 2.2, .95, 0, h=1.1, w=1.25, dep=1.1)
    shoot('quay', 20, 15, bottom=15-WR)

def evening():
    k = [o for o in sc.objects if o.name == 'key'][0]; k.data.energy = 2.0; k.data.color = (1, .66, .45)
    sc.world.node_tree.nodes['Background'].inputs[0].default_value = (.44, .42, .68, 1); catcher()
@piece
def cart():
    """A hand cart with a load for the shop."""
    evening(); put('fantasy', 'cart', 2, 1.3, 0, w=3.3, rot=90)
    put('pirate', 'crate', 1.75, 1.15, .95, h=.75, w=.85, dep=.8); put('pirate', 'barrel', 2.6, 1.2, .95, h=.8, w=.7, dep=.7, woodbox=1.5)
    shoot('cart', 4, 4, bottom=2.8, free=True)
@piece
def landing():
    """What a ship has put ashore: casks, crates and a coil of rope."""
    evening(); put('pirate', 'crate', 1.0, 1.3, 0, h=1.15, w=1.4, dep=1.3); put('pirate', 'crate-bottles', 1.05, 1.3, 1.15, h=.8, w=1.0, dep=.9, rot=12)
    put('pirate', 'barrel', 2.35, 1.1, 0, h=1.5, w=1.3, dep=1.3, woodbox=1.5); put('pirate', 'barrel', 3.5, 1.5, 0, h=1.5, w=1.3, dep=1.3, woodbox=1.5)
    rope(4.45, 2.1, 0, .38, 4, .08); shoot('landing', 5, 4, bottom=2.8, free=True)
