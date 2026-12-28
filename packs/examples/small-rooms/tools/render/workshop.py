"""Run by render.py: the workshop, stone below and brick above, and what stands in it."""
ST = (1.25, 1.10, .92)
def sfoot(i): box(i, i+2, -.2, .10, 0, 1.52, beam(), front=tex_mat('wall_stone', ST)); box(i, i+2, -.2, .15, 1.52, 1.64, tex_mat('floor_stone', ST, 2.))
def swall(x0=-2, x1=4, skip=(), nopost=(), fl=True):
    for i in range(x0, x1, 2):
        if i in skip: continue
        quad(i, i+2, 1.5, 4.5, -.02, tex_mat('wall_brick_sand_center', (.98, .80, .62)), (0, 0, 1, 1.5)); sfoot(i)
    upper(x0, x1, tex_mat('wall_brick_sand_center', (.98, .80, .62)), .5, 0)
    for i in range(x0, x1+1, 2):
        if i not in nopost: box(i-.17, i+.17, -.2, .2, 1.6, 4.2, beam()); box(i-.2, i+.2, -.2, .22, 0, 1.62, tex_mat('floor_stone', ST, 2.))
    if fl: floor(x0, x1, 0, 6, tex_mat('floor_stone_pattern', (1.15, 1.0, .82)), lng=2.)
@piece
def swall_plain(): swall(); shoot('swall_plain', 2, WR)
@piece
def swall_door():
    swall(skip=(0,)); m = tex_mat('door_wood_window_lit', (1.8, 1.45, 1.15)); emissive(m); quad(0, 2, 0, 4.12, 0, m)
    box(.1, .22, 0, .1, 0, 4.1, beam()); box(1.78, 1.9, 0, .1, 0, 4.1, beam()); shoot('swall_door', 2, WR)
@piece
def swall_lamp():
    for on in (0, 1):
        reset(); swall(-4, 6); box(.95, 1.05, 0, .55, 3.5, 3.6, flat('iron', (.05, .045, .04)))
        put('grave', 'lantern-glass', 1, .45, 2.62, h=.88); flame(1, .45, 2.8, 1, on)
        if on: lamp(1, .95, 3.0, 55)
        shoot('swall_lamp_%d' % on, 2, WR)
@piece
def swall_window():
    swall(); m = tex_mat('window_square_vertical', (1.6, 1.3, 1.0)); nt = m.node_tree; b = nt.nodes['Principled BSDF']; t = [n for n in nt.nodes if n.type == 'TEX_IMAGE'][0]
    s = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(t.outputs[0], s.inputs[0]); g = nt.nodes.new('ShaderNodeMath'); g.operation = 'GREATER_THAN'
    nt.links.new(s.outputs[0], g.inputs[0]); nt.links.new(s.outputs[2], g.inputs[1]); nt.links.new(g.outputs[0], b.inputs['Alpha'])
    e = bpy.data.materials.new('view'); e.use_nodes = True; nt = e.node_tree; nt.nodes.clear(); o = nt.nodes.new('ShaderNodeOutputMaterial'); em = nt.nodes.new('ShaderNodeEmission'); t = nt.nodes.new('ShaderNodeTexImage')
    t.image = bpy.data.images.load(OUT+'/harbour_view.png'); nt.links.new(t.outputs[0], em.inputs[0]); nt.links.new(em.outputs[0], o.inputs[0])
    quad(.32, 1.68, 2.5, 3.86, .02, e, (.55, .15, .98, .95)); quad(.3, 1.7, 2.48, 3.88, .05, m); box(.22, 1.78, 0, .22, 2.38, 2.5, beam(HALF)); shoot('swall_window', 2, WR)
P['sfloor'] = lambda: (swall(-4, 6, fl=False), floor(-6, 8, 0, 34, tex_mat('floor_stone_pattern', (1.15, 1.0, .82)), lng=2.), shoot('sfloor', 2, FR, bottom=FR))
IRON = lambda: flat('iron', (.075, .072, .075), metal=.3, rough=.55)
def steel(): return flat('steel', (.42, .42, .43), metal=.4, rough=.4)
@piece
def pegboard():
    """The board and its tools: the Survival Kit's hammers and axe, a saw, a spanner and a coil of line of our own."""
    w = tex_mat('floor_wood_planks_wide', (1.9, 1.5, 1.05), 3.4); fr_ = beam(HALF)
    box(.1, 3.9, .16, .24, 1.75, 3.95, w)
    for a in ((.02, 3.98, 1.68, 1.8), (.02, 3.98, 3.9, 4.02)): box(a[0], a[1], .16, .3, a[2], a[3], fr_)
    for a in (.03, 3.85): box(a, a+.12, .16, .295, 1.7, 4.0, fr_)
    hole = flat('hole', (.05, .03, .02))
    for i in range(12):
        for j in range(6): box(.4+i*.29, .43+i*.29, .24, .243, 2.05+j*.31, 2.08+j*.31, hole)
    st = steel(); wd = tex_mat('floor_wood_planks_wide', (2.3, 1.6, 1.0), 3.)
    def hang(kit, n, x, z, h, rot=0):
        p, new = put(kit, n, x, .34, z, h=h, rot=rot, tint=(2.4, 1.6, .95)); return p
    hang('surv', 'tool-hammer', .55, 2.5, .95, 0); hang('surv', 'tool-axe', 1.12, 2.15, 1.45, 0)
    # the saw
    v = [(1.62, 3.45), (2.62, 3.32), (2.62, 3.14), (1.62, 2.98)]; mesh('saw', [(x, -.27, z) for x, z in v]+[(x, -.25, z) for x, z in v], [(3, 2, 1, 0)], [(0, 0)]*4, st)
    for i in range(12): mesh('t', [(1.64+i*.08, -.27, 2.985+i*.013), (1.72+i*.08, -.27, 2.998+i*.013), (1.68+i*.08, -.27, 2.94+i*.013)], [(0, 1, 2)], [(0, 0)]*3, st)
    box(1.4, 1.66, .24, .32, 2.94, 3.06, wd); box(1.4, 1.66, .24, .32, 3.38, 3.5, wd); box(1.36, 1.48, .245, .33, 2.95, 3.49, wd)
    # the spanner
    bpy.ops.mesh.primitive_cylinder_add(location=(2.0, -.28, 2.4), radius=.05, depth=.8, rotation=(0, math.radians(58), 0)); bpy.context.object.data.materials.append(st)
    for s_ in (-1, 1):
        bpy.ops.mesh.primitive_torus_add(location=(2.0+s_*.37, -.28, 2.4+s_*.23), major_radius=.11, minor_radius=.045, rotation=(HALF, 0, 0)); bpy.context.object.data.materials.append(st)
    m = flat('rope', (.55, .38, .19), rough=.95)
    for r in (.30, .22):
        bpy.ops.mesh.primitive_torus_add(location=(3.4, -.3, 2.5), major_radius=r, minor_radius=.05, rotation=(HALF, 0, 0)); bpy.context.object.data.materials.append(m)
    box(2.86, 2.89, .24, .4, 3.5, 3.53, st)          # (the peg the key hangs on)
    shoot('pegboard', 4, 6)
@piece
def wall_shelf():
    box(.05, 1.95, 0, .6, 2.42, 2.52, beam(HALF))
    for x in (.25, 1.7): box(x, x+.08, 0, .5, 2.2, 2.42, IRON())
    put('pirate', 'crate', .5, .32, 2.52, h=.5, w=.72, dep=.5); put('pirate', 'crate-bottles', 1.4, .32, 2.52, h=.72, w=.68, dep=.5); shoot('wall_shelf', 2, 6)
@piece
def stove():
    """An iron stove of our own: the kit's are gas and electric. The Food Kit's pot stands on it for the glue."""
    i = IRON(); dk = flat('dark', (.012, .008, .006)); tr = flat('trim', (.13, .125, .125), metal=.4, rough=.45)
    for x in (.62, 2.26):
        for d in (.45, 1.45): box(x, x+.14, d, d+.14, 0, .42, i)
    box(.5, 2.5, .35, 1.65, .4, 1.95, i); box(.4, 2.6, .28, 1.74, 1.95, 2.08, tr); box(.44, 2.56, .3, 1.7, .34, .44, tr)
    box(.85, 2.15, 1.651, 1.66, .7, 1.6, dk)
    for a in ((.75, .87, .62, 1.7), (2.13, 2.25, .62, 1.7)): box(a[0]+.005, a[1]-.005, 1.65, 1.735, a[2]+.01, a[3]-.01, tr)
    for a in ((.62, .74), (1.58, 1.7)): box(.75, 2.25, 1.65, 1.74, a[0], a[1], tr)
    for x in (1.15, 1.48, 1.81): box(x, x+.05, 1.66, 1.72, .72, .92, tr)
    o = flat('ember', (1, .3, .05), emit=1.6); box(.95, 2.05, 1.662, 1.665, .74, .82, o)
    bpy.ops.mesh.primitive_cylinder_add(location=(1.5, -.62, 2+(TOP-1.4)/2), radius=.2, depth=TOP-1.4, vertices=32); bpy.context.object.data.materials.append(i); bpy.ops.object.shade_smooth()
    for z in (2.12, 3.1, 4.0, 5.3, 6.4):
        bpy.ops.mesh.primitive_cylinder_add(location=(1.5, -.62, z), radius=.25, depth=.1, vertices=32); bpy.context.object.data.materials.append(tr)
    p, new = put('food', 'pot', 2.12, 1.15, 2.08, h=.42)
    lamp(1.5, 2.1, .9, 30, (1, .42, .12)); catcher(); shoot('stove', 3, WR+3, bottom=3)
@piece
def bench():
    """The Furniture Kit's table as the workbench: a vice, the Survival Kit's planks and hammer, shavings."""
    put('furn', 'table', 2.5, 1, h=1.5, w=4.7, dep=1.6); s_ = steel(); i = IRON()
    box(.45, .95, 1.25, 1.75, 1.5, 1.62, i); box(.5, .9, 1.3, 1.42, 1.62, 1.9, s_); box(.5, .9, 1.62, 1.74, 1.62, 1.9, s_)
    bpy.ops.mesh.primitive_cylinder_add(location=(.7, -1.85, 1.76), radius=.04, depth=.4, rotation=(HALF, 0, 0)); bpy.context.object.data.materials.append(s_)
    put('surv', 'resource-planks', 2.5, .75, 1.5, h=.28, w=1.6, dep=.7, rot=90)
    p, new = put('surv', 'tool-hammer', 3.9, 1.2, 1.52, h=.95, rot=30, tint=(2.4, 1.6, .95))
    c = p.matrix_world.copy(); p.matrix_world = Matrix.Translation((3.75, -1.15, 1.56)) @ Matrix.Rotation(math.radians(25), 4, 'Z') @ Matrix.Rotation(HALF, 4, 'Y') @ Matrix.Translation((-3.9, 1.2, -1.95)) @ c
    cur = flat('shaving', (.78, .55, .28), rough=.9)
    for k in range(16):
        bpy.ops.mesh.primitive_torus_add(location=(1.4+random.random()*2.0, -(1.2+random.random()*.5), 1.54), major_radius=.05+.03*random.random(), minor_radius=.014, rotation=(random.random()*2, random.random()*2, 0)); bpy.context.object.data.materials.append(cur)
    box(3.0, 3.35, 1.3, 1.5, 1.5, 1.72, tex_mat('floor_wood_planks_wide', (2.3, 1.6, 1.0), 3.)); catcher(); shoot('bench', 5, 5, bottom=2, free=True)
@piece
def anvil(): put('surv', 'workbench-anvil', 1, 1, h=1.5, w=1.5, dep=1.3); catcher(); shoot('anvil', 2, 4, bottom=2, free=True)
@piece
def grindstone(): put('surv', 'workbench-grind', 1, 1, h=1.6, w=1.5, dep=1.3); catcher(); shoot('grindstone', 2, 4, bottom=2, free=True)
@piece
def logs(): 
    put('surv', 'resource-wood', 1, .9, h=.7, w=1.7, dep=1.0); put('surv', 'resource-wood', 1.05, .85, .62, h=.55, w=1.3, dep=.8); catcher(); shoot('logs', 2, 4, bottom=2, free=True)
@piece
def shavings():
    cur = flat('shaving', (.62, .43, .22), rough=.9)
    for k in range(26):
        bpy.ops.mesh.primitive_torus_add(location=(.4+random.random()*2.2, -(.4+random.random()*1.2), .03), major_radius=.05+.03*random.random(), minor_radius=.014, rotation=(random.random()*2, random.random()*2, 0)); bpy.context.object.data.materials.append(cur)
    catcher(); shoot('shavings', 3, 2, bottom=2, free=True)
# the sprites of the room: the key, the signal lantern in its four states, the fire
@piece
def key():
    b = flat('brass', (.75, .45, .10), metal=.3, rough=.35)
    bpy.ops.mesh.primitive_torus_add(location=(0, 0, -.14), major_radius=.11, minor_radius=.035, rotation=(HALF, 0, 0)); bpy.context.object.data.materials.append(b)
    box(-.03, .03, -.03, .03, -.62, -.24, b); box(.02, .14, -.03, .03, -.62, -.56, b); box(.02, .11, -.03, .03, -.51, -.45, b); render('key_000', 32, 56, 0, .36, .5)
@piece
def signal_lantern():
    for i, (n, col, e) in enumerate((('dark', (.05, .05, .05), 0), ('red', (1, .10, .05), 2.2), ('green', (.10, .9, .25), 1.6), ('white', (1, .9, .65), 2.4))):
        reset(); put('grave', 'lantern-glass', 0, 0, h=1.0)
        bpy.ops.mesh.primitive_cylinder_add(location=(0, 0, .42), radius=.215, depth=.36, vertices=24); bpy.context.object.data.materials.append(flat('glass', col, emit=e))
        for a in range(4):
            t = a*HALF+math.pi/4; box(-.02, .02, -.02, .02, .2, .64, flat('i', (.12, .08, .03))).location = (.22*math.cos(t), .22*math.sin(t), 0)
        render('siglantern_%03d' % i, 56, 88, 0, -.40, 56/64)
@piece
def fire():
    for i in range(8):
        reset(); hi = i >= 4; ph = 2*math.pi*(i % 4)/4
        for k in range(7):
            x = -.42+k*.14; h = (.60 if hi else .34)*(1-abs(k-3)*.17)*(1+.28*math.sin(ph+k*2.1)); w = .11
            for s_, c, e in ((1, (1, .26, .04), 1.0), (.62, (1, .62, .12), 1.2), (.32, (1, .92, .55), 1.3)):
                d = .02*(1-s_); sway = .035*math.sin(ph+k*1.3)
                mesh('f', [(x-w*s_, d*-1, 0), (x+w*s_, -d, 0), (x+w*.8*s_, -d, h*.4*s_), (x+sway, -d, h*s_), (x-w*.8*s_, -d, h*.4*s_)], [(0, 1, 2, 3, 4)], [(0, 0)]*5, flat('f', c, emit=e))
        render('fire_%03d' % i, 80, 56, 0, -56/128+.02, 80/64)
