"""Run by render.py: the whole quay from far off and high up, for the menus (tools/backdrops.py makes the pack's pictures
of it). The chandlery's front, the jetty, the ships and the goods are the ones of the room outside (quay.py); from here
the house has a back and a roof with two slopes, there is a neighbour beside it, and water on three sides.

    overview_30, overview_40, overview_52    the menus' picture, seen from 30, 40 or 52 degrees above level
"""
PAVED = (-12.2, 22, -10.4, 40)   # the quay's stone, x and depth; the water is right of the houses too, back from CORNER
CORNER = (12.6, -.5)

def slopes(x0, x1, eave, d0, d1, up, tint):
    """A roof of two slopes over the depths d0 (the back) to d1 (the front), its ridge along x, and the gables under it."""
    m = tex_mat('roof_clay_red_center', tint); mid = (d0+d1)/2; run = math.hypot(up, d1-mid); hang = .7; k = up/(d1-mid)
    for a, b in ((d1+hang, mid), (d0-hang, mid)):
        e = eave-hang*k; lng = run+hang; n = math.ceil((x1-x0)/2)
        for i in range(n):
            p, q = x0+i*2, min(x0+i*2+2, x1); u = (q-p)/2
            mesh('slope', [(p, -a, e), (q, -a, e), (q, -b, eave+up), (p, -b, eave+up)], [(0, 1, 2, 3)], [(0, 0), (u, 0), (u, lng/2), (0, lng/2)], m)
        box(x0, x1, a-.1, a+.06, e-.2, e+.04, beam(HALF))
    box(x0-.05, x1+.05, mid-.16, mid+.16, eave+up-.08, eave+up+.12, beam(HALF))
    for x in (x0+.3, x1-.3):
        mesh('gable', [(x, -d1, eave), (x, -d0, eave), (x, -mid, eave+up-.05)], [(0, 1, 2)], [(0, 0), (1, 0), (.5, .8)], tex_mat('wall_timber', PL))

def side(x, d0, d1, top, out):
    """A house's end wall: plaster between beams, with a beam at each floor."""
    n = max(1, round((d1-d0)/2)); w = (d1-d0)/n
    for i in range(n):
        for z0, z1 in ((0, top*.68), (top*.7, top)):
            a, b = d0+i*w, d0+(i+1)*w
            mesh('side', [(x, -a, z0), (x, -b, z0), (x, -b, z1), (x, -a, z1)], [(0, 1, 2, 3)], [(0, .02), (1, .02), (1, .9), (0, .9)], tex_mat('wall_timber', PL))
    for i in range(n+1): box(x-.12, x+.12, d0+i*w-.15, d0+i*w+.15, 0, top, beam())
    for z in (.12, top*.68, top-.12): box(x-.13, x+.13, d0, d1, z-.16, z+.16, beam(HALF))

def neighbour(x0, x1, d0, d1, top, up, tint, lights=()):
    """Another house of the row, its front to the quay: `lights`, the windows (floor, place) that are lit."""
    w = (x1-x0)/round((x1-x0)/2); floors = max(1, round(top/3.1)); high = top/floors
    for f in range(floors):
        for i in range(round((x1-x0)/2)):
            a, z = x0+i*w, f*high
            quad(a, a+w, z, z+high, d1-.02, tex_mat('wall_timber', PL), (0, .02, 1, .9))
            on = (f, i) in lights; m = tex_mat('window_square_divided_lit' if on and LIT else 'window_square_divided', (1.5, 1.2, .95) if on else (.9, .85, .9))
            if f or i != 1: quad(a+w*.2, a+w*.8, z+high*.34, z+high*.8, d1+.02, m)
            else: quad(a+w*.12, a+w*.88, 0, high*.86, d1+.02, tex_mat('door_wood', (1.2, 1.0, .85)))
            if on: lamp(a+w/2, d1+1.2, z+high*.55, 45)
        box(x0, x1, d1-.1, d1+.14, (f+1)*high-.2, (f+1)*high+.08, beam(HALF))
    for i in range(round((x1-x0)/2)+1): box(x0+i*w-.13, x0+i*w+.13, d1-.1, d1+.12, 0, top, beam())
    side(x1, d0, d1, top, 1); side(x0, d0, d1, top, -1)
    slopes(x0-.4, x1+.4, top, d0, d1, up, tint)

LIT = os.path.exists(T+'window_square_divided_lit.png')

def smokestack(x, d, z, h):
    box(x-.5, x+.5, d-.45, d+.45, z, z+h, tex_mat('wall_stone', (.95, .8, .72), 1.6)); box(x-.6, x+.6, d-.55, d+.55, z+h-.25, z+h, tex_mat('wall_stone', (.7, .6, .55), 1.6))

def harbour():
    sc.render.film_transparent = False; sc.render.pixel_aspect_x = 1
    k = [o for o in sc.objects if o.name == 'key'][0]; k.data.energy = 1.9; k.data.color = (1, .60, .38); k.rotation_euler = (math.radians(52), math.radians(30), 0)
    bg = sc.world.node_tree.nodes['Background']; bg.inputs[0].default_value = (.36, .35, .66, 1); bg.inputs[1].default_value = .55
    # the chandlery: its front is the room's, over it the two slopes, behind it the rest of the house
    global roof
    was = roof; roof = lambda *a, **b: None; front(); roof = was
    side(12, -7.4, 0, 6.4, 1); side(0, -7.4, 0, 6.4, -1); quad(12, 0, 0, 6.4, -7.4, tex_mat('wall_timber', PL))
    slopes(-.35, 12.4, 6.2, -7.4, .35, 3.7, (.95, .72, .66)); smokestack(3.2, -5.2, 7.2, 3.6)
    # its neighbour
    neighbour(-10.6, -2.0, -8.4, -.6, 9.0, 3.6, (.62, .62, .74), {(0, 2), (1, 0), (2, 2)}); smokestack(-4.2, -5.9, 10.5, 3.2)
    # the quay
    x0, x1, d0, d1 = PAVED; cx, cd = CORNER; flags = tex_mat('floor_stone_pattern', STONE); kerb = tex_mat('wall_stone', (1.1, .95, .85), 2.)
    floor(x0, x1, cd, d1, flags, rep=3., lng=6.); floor(x0, cx, d0, cd, flags, rep=3., lng=6.)
    for i, (a, b, c, d) in enumerate(((cx, x1, cd-.45, cd+.12), (x0, cx+.1, d0-.45, d0+.1), (cx-.3, cx+.25, d0, cd), (x1-.1, x1+.45, cd-.45, d1), (x0-.45, x0+.1, d0-.45, d1))):
        box(a, b, c, d, -1.4, .1+i*.012, kerb)          # (no two tops at one height, where they meet)
    floor(-120, 140, -120, 60, water(), z=SEA)
    # the jetty, the courier's boat and the ships, as they lie in the room's view
    for i in range(5): put('pirate', 'structure-platform-dock', 14.2, -1.9-i*1.9, SEA, w=2.0, h=.95, dep=1.95)
    put('pirate', 'boat-row-large', 16.9, -5.6, SEA-.1, w=2.9, rot=72)
    for x in (13.2, 15.4, 17.9, 20.4): put('fantasy', 'pillar-wood', x, -.55, 0, h=.7, w=.36, dep=.36); rope(x, -.55, .12, .26, 3, .05)
    put('pirate', 'ship-medium', 22.6, -13, SEA-.3, h=8.6, rot=74); put('pirate', 'ship-small', 7.0, -19.5, SEA-.3, h=6.4, rot=200)
    put('watercraft', 'boat-sail-a', -19.3, 14.8, SEA-.1, h=3.4, rot=115)
    put('watercraft', 'buoy', 17.5, -17.5, SEA-.1, h=1.1); lamp(17.5, -17.5, .9, 8, (1, .25, .15))
    put('pirate', 'rocks-c', 31.0, -20, SEA-.15, h=1.6, w=8, dep=6); put('pirate', 'tower-complete-small', 31.2, -20.2, SEA+.4, h=6.2)
    put('pirate', 'boat-row-small', 24.6, 2.5, SEA-.1, w=1.5, rot=8); put('pirate', 'boat-row-small', 24.4, 7.0, SEA-.1, w=1.5, rot=-6)
    # lamp posts along the edge and before the houses
    for x, d in ((15.9, .7), (20.9, 7.2), (-1, 4.6), (-11, 4.2), (-11, 13.5)):
        put('fantasy', 'lantern', x, d, 0, h=3.7); lamp(x, d+.35, 3.1, 170); flame(x, d+.25, 2.86, .8)
    # what stands about on it: the cart, the casks and the crates of the room, and more of them farther off
    put('pirate', 'barrel', .75, 1.0, 0, h=1.45, w=1.2, dep=1.2, woodbox=1.5); put('pirate', 'crate', 2.2, .95, 0, h=1.1, w=1.25, dep=1.1)
    put('fantasy', 'cart', 3.0, 7.0, 0, w=3.3, rot=90); put('pirate', 'crate', 2.75, 6.85, .95, h=.75, w=.85, dep=.8); put('pirate', 'barrel', 3.6, 6.9, .95, h=.8, w=.7, dep=.7, woodbox=1.5)
    for x, d, r in ((15.6, 7.5, 0), (17.0, 9.6, 14), (18.8, 3.6, -8), (-6.0, 1.0, 5), (-9.6, 8.0, -12)): put('pirate', 'crate', x, d, 0, h=1.15, w=1.4, dep=1.3, rot=r)
    put('pirate', 'crate-bottles', 15.65, 7.5, 1.15, h=.8, w=1.0, dep=.9, rot=12)
    for x, d in ((17.0, 7.3), (18.2, 7.8), (18.9, 5.0), (-7.4, 1.1), (-10.9, 8.8), (10.9, 13.0), (12.1, 13.5)): put('pirate', 'barrel', x, d, 0, h=1.5, w=1.3, dep=1.3, woodbox=1.5)
    rope(19.1, 8.7, 0, .38, 4, .08); rope(16.6, 11.6, 0, .38, 4, .08)

def seen_from(name, above, turn=-24, about=(2.2, -1, 1), far=80, lens=50):
    """The harbour through a lens `far` away from the place `about`, `above` degrees up and `turn` degrees round."""
    harbour()
    a, t = math.radians(above), math.radians(turn); x, d, z = about; at = Vector((x, -d, z))
    cam = bpy.data.cameras.new('v'); cam.lens = lens; cam.clip_end = 400; o = bpy.data.objects.new('v', cam); sc.collection.objects.link(o)
    o.location = at+Vector((-math.sin(t)*math.cos(a), -math.cos(t)*math.cos(a), math.sin(a)))*far
    o.rotation_euler = (at-o.location).to_track_quat('-Z', 'Y').to_euler(); sc.camera = o
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720; sc.render.filepath = os.path.join(OUT, name+'.png'); bpy.ops.render.render(write_still=True)

@piece
def overview_30(): seen_from('overview_30', 30)
@piece
def overview_40(): seen_from('overview_40', 40)
@piece
def overview_52(): seen_from('overview_52', 52)
