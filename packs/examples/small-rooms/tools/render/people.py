"""Run by render.py: the captain and Maren. Bodies, skins, a beret, a head of hair, and the walk, idle and reach, are
the Animated Characters Bundle's; the talk, the turn to the shelf and the nod are poses made here."""
from mathutils import Euler
SK = K+'Animated Characters Bundle/Skins/'
import numpy as np
def px(path):
    im = img(path); w, h = im.size; a = np.empty(w*h*4, 'f4'); im.pixels.foreach_get(a); return a.reshape(h, w, 4)
def skin(name, head, body, dye=None):
    """The head and hands of one skin on the clothes of another (they share one UV map); `dye` recolours the clothes."""
    a, b = px(SK+head+'.png'), px(SK+body+'.png').copy(); h, w = b.shape[:2]
    if a.shape != b.shape: raise SystemExit('skins of two sizes')
    b[h*46//100:, :w*62//100] = a[h*46//100:, :w*62//100]          # (row 0 is the bottom) the head
    if dye: b = dye(b, h, w)
    im = bpy.data.images.new(name, w, h); im.pixels.foreach_set(b.ravel()); im.pack(); return im
def hue(b, lo, hi, col, smin=.12, region=None):
    """Colours of a hue between lo and hi become `col`, keeping their light and dark."""
    mx, mn = b[..., :3].max(-1), b[..., :3].min(-1); d = np.maximum(mx-mn, 1e-5); R, G, B = b[..., 0], b[..., 1], b[..., 2]
    hh = np.where(mx == R, ((G-B)/d) % 6, np.where(mx == G, (B-R)/d+2, (R-G)/d+4))/6
    m = (hh > lo) & (hh < hi) & ((mx-mn)/np.maximum(mx, 1e-5) > smin)
    if region is not None: m &= region
    v = mx[m]/max(mx[m].max(), .01) if m.any() else 0
    for i in range(3): b[..., i][m] = np.clip(col[i]*(.35+.75*v), 0, 1)
    return b

class Person:
    def __init__(self, body, im, wears, tall, look=None):
        new = bring('body', 'character-'+body); self.arm = [o for o in new if o.type == 'ARMATURE'][0]
        self.mesh = [o for o in new if o.type == 'MESH' and not o.name.startswith('Icosphere')]
        for o in new:
            if o.name.startswith('Icosphere'): o.hide_render = True
        for o in self.mesh:
            o.data.materials.clear(); m = flat('skin', (1, 1, 1), rough=.8); t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = im
            m.node_tree.links.new(t.outputs[0], m.node_tree.nodes['Principled BSDF'].inputs['Base Color']); m.node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value = .1
            o.data.materials.append(m); bpy.context.view_layer.objects.active = o
            for q in o.data.polygons: q.use_smooth = True
        self.acts = {}
        for a in ('idle', 'walk', 'interact-standing'):
            old = set(bpy.data.actions); junk = bring('anim', a)
            act = [x for x in bpy.data.actions if x not in old and 'Targeting' not in x.name][0]; self.acts[a] = act
            for o in junk: bpy.data.objects.remove(o)
        head = self.arm.data.bones['Head']; self.extra = []
        bpy.context.view_layer.update(); lo, hi = bounds(self.mesh)
        # the head as the body has it: where an accessory is fitted to
        hv = [v.co for o in self.mesh for v in o.data.vertices if (o.matrix_world @ v.co).z > (self.arm.matrix_world @ head.head_local).z]
        W = [self.mesh[0].matrix_world @ v for v in hv]; self.hb = [Vector([f(p[i] for p in W) for i in range(3)]) for f in (min, max)]
        for kit_name, fit, dye in wears:
            objs = bring('acc', kit_name); alo, ahi = bounds(objs)
            hw, hd = self.hb[1].x-self.hb[0].x, self.hb[1].y-self.hb[0].y; s = fit['w']*hw/(ahi.x-alo.x)
            c = Vector(((self.hb[0].x+self.hb[1].x)/2, (self.hb[0].y+self.hb[1].y)/2+fit.get('y', 0)*hd, self.hb[0].z+fit['z']*(self.hb[1].z-self.hb[0].z)))
            M = Matrix.Translation(c) @ Matrix.Rotation(math.radians(fit.get('tilt', 0)), 4, 'X') @ Matrix.Scale(s, 4) @ Matrix.Translation(-(alo+ahi)/2)
            for o in objs:
                if o.type != 'MESH': continue
                w = M @ o.matrix_world; o.parent = self.arm; o.parent_type = 'BONE'; o.parent_bone = 'Head'
                bpy.context.view_layer.update(); o.matrix_world = w
                for i, sl in enumerate(o.material_slots):
                    sl.material = flat('acc', dye[i % len(dye)], rough=.8)
        for pb in self.arm.pose.bones: pb.rotation_mode = 'QUATERNION'
        self.piv = bpy.data.objects.new('piv', None); sc.collection.objects.link(self.piv); self.arm.parent = self.piv
        for o in self.mesh:
            if o.parent is None: o.parent = self.piv
        self.s = tall/(hi.z-lo.z); self.piv.scale = (self.s,)*3
    def set_act(self, act, at):
        ad = self.arm.animation_data or self.arm.animation_data_create(); a = self.acts[act]; ad.action = a
        if a.slots: ad.action_slot = a.slots[0]
        f0, f1 = a.frame_range; f = f0+(f1-f0)*at; sc.frame_set(int(f), subframe=f-int(f)); ad.action = None
        return {pb.name: pb.matrix_basis.copy() for pb in self.arm.pose.bones}
    def pose(self, act, at, turn, tweak=None, mix=None, chin=None):
        """A moment `at` (0 to 1) of an animation; `mix` = (animation, at, share) blended in; `tweak`: bones bent by hand."""
        M = self.set_act(act, at)
        if mix:
            B = self.set_act(mix[0], mix[1]); M = {n: M[n].lerp(B[n], mix[2]) for n in M}
        if act == 'idle':       # (the kit's idle is made for a shorter body: on this one its knees bend, so the legs go most of the way back to straight)
            for n in M:
                if any(k in n for k in ('UpLeg', 'LeftLeg', 'RightLeg', 'Foot', 'Toes')): M[n] = M[n].lerp(Matrix.Identity(4), .7)
        for pb in self.arm.pose.bones: pb.matrix_basis = M[pb.name]
        c = chin if chin is not None else 20-14*(1-math.cos(math.radians(turn)))/2     
        c *= KD/.75         # the chin up, as the view is from above
        tweak = dict(tweak or {}); hx, hy, hz = tweak.get('Head', (0, 0, 0)); tweak['Head'] = (hx-c, hy, hz)
        for bone, (x, y, z) in tweak.items():
            pb = self.arm.pose.bones[bone]; q = Euler([math.radians(v) for v in (x, y, z)]).to_quaternion()
            pb.matrix_basis = pb.matrix_basis @ q.to_matrix().to_4x4()
        self.piv.rotation_euler = (0, 0, math.radians(turn)); self.piv.location.z = 0; bpy.context.view_layer.update()
        lo, hi = bounds(self.mesh); self.piv.location.z = -lo.z; bpy.context.view_layer.update()
    def shot(self, name, pw=128, ph=264, foot=36):
        render(name, pw, ph, 0, (foot-ph/2)/64, pw/64)     # the feet's middle is (pw/2, ph-foot)

NAVY = (.10, .17, .36)
def captain_():
    def dye(b, h, w):
        low = np.zeros((h, w), bool); low[:h*46//100] = True; low[:, w*62//100:] = True
        b = hue(b, .052, .115, (.36, .21, .11), .66, low)      # the boots and straps: brown leather
        return hue(b, .12, .45, NAVY, .1, low)
    return Person('large', skin('captain', 'fantasyMaleB', 'fantasyMaleB', dye),
                  [('military-beret', dict(w=1.25, z=.86, y=.06), [(.03, .05, .13), (.45, .30, .08), (.02, .03, .09)])], 2.95)
def maren_():
    def dye(b, h, w):       # the pack's Maren: grey hair, a rust shirt
        top = np.zeros((h, w), bool); top[h*77//100:, :w*62//100] = True; low = np.zeros((h, w), bool); low[:h*46//100] = True
        b = hue(b, 0, .05, (.56, .54, .51), .6, top); return hue(b, .85, 1.01, (.62, .23, .12), .5, low)
    return Person('feminine', skin('maren', 'casualFemaleB', 'farmerB', dye), [('hair-bobcut', dict(w=1.36, z=.50, y=.12), [(.40, .38, .36), (.30, .28, .27)])], 2.8)
def ease(t): return (1-math.cos(math.pi*max(0, min(1, t))))/2
def breath(i, n): return ('idle', 0, (1-math.cos(2*math.pi*i/n))/2)
CALM = .35           # how much of the kit's own idle is kept: the arms barely move
def still(p, i, n, turn, tweak=None, base=(0, .5)):
    """A breath: from the idle's first moment toward its middle and back, a little of the way, so that the loop has no seam."""
    p.pose('idle', base[0], turn, tweak, mix=('idle', base[1], CALM*breath(i, n)[2]))
GEST = [ease(i/5) for i in range(6)]+[1, 1]+[ease(1-(i+1)/5) for i in range(4)]      # up in five frames, held, down in five
@piece
def captain():
    p = captain_(); catcher(); sc.cycles.samples = 64; n = 0
    if FEW:
        for k, turn in enumerate((0, 180, 90)): still(p, 0, 8, turn); p.shot('captain_%03d' % (32*k))
        return
    # stand (8), walk (12) and talk (12) toward the player, away and to the right; the left is the right mirrored
    for turn in (0, 180, 90):
        for i in range(8): still(p, i, 8, turn); p.shot('captain_%03d' % n); n += 1
        for i in range(12): p.pose('walk', i/12, turn); p.shot('captain_%03d' % n); n += 1
        for i in range(12):
            g = GEST[i]; still(p, 0, 8, turn, {'RightForeArm': (7*g, 0, 26*g), 'Head': (2.5*math.sin(2*math.pi*i/12), 0, 0)}); p.shot('captain_%03d' % n); n += 1
@piece
def maren():
    p = maren_(); catcher(); sc.cycles.samples = 64; n = 0
    def shot():
        nonlocal n
        p.shot('maren_%03d' % n); n += 1
    if FEW: still(p, 0, 8, 0); shot(); return
    for i in range(8): still(p, i, 8, 0); shot()                                                             # 0-7 idle
    for i in range(12): g = GEST[i]; still(p, 0, 8, 0, {'RightForeArm': (7*g, 0, 26*g), 'Head': (2.5*math.sin(2*math.pi*i/12), 0, 0)}); shot()      # 8-19 talk
    for i in range(1, 8): t = 180*ease(i/8); p.pose('idle', 0, t, mix=('walk', .25, .45*math.sin(math.pi*i/8))); shot()     # 20-26 turning to the shelf
    for i in range(6): p.pose('idle', 0, 180, mix=('interact-standing', .5, ease(i/6))); shot()                             # 27-32 the hand goes up
    for i in range(10): p.pose('interact-standing', .5+.06*math.sin(2*math.pi*i/10), 180); shot()                           # 33-42 along the jars and back
    for i in range(10): still(p, 0, 8, 0, {'Head': (13*(1-math.cos(2*math.pi*i/10))/2, 0, 0)}); shot()                         # 43-52 one nod
