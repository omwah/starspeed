"""The Warden's poses, its long movements, and the scenes they are seen in."""
import math
import os
import sys

from figure import ARMS, V, blend_arm, mix

import mouth_track

A = ARMS
STAND = dict(left=A["hang"], right=A["hang"], hips=(.010, 0, 0), tilt=-.012, turn=.03)
POSES = {
    "stand": STAND,
    "offer": dict(STAND, right=A["offer"], left=A["ready"], jaw=.6, bow=-.03, breath=.6),
    "three": dict(STAND, right=A["three"], jaw=.8, yaw=-.12, breath=.8),
    "heart": dict(STAND, left=A["heart"], lids=.42, brow=.25, lamp=1.9, bow=.05, roll=.07, breath=1.0),
}
FPS = 24


def idle(t, period):
    """Standing and breathing, one breath each half of `period` (it closes on itself)."""
    b = .5 - .5 * math.cos(4 * math.pi * t / period)
    s = math.sin(2 * math.pi * t / period)
    return dict(STAND, breath=b, lamp=1 + .5 * b, hips=(.010 + .004 * s, 0, 0), tilt=-.012 - .004 * s, yaw=.02 * s)


def ease(x):
    x = max(0.0, min(1.0, x))
    return x * x * x * (x * (6 * x - 15) + 10)


def track(t, keys):
    """A value that goes from key to key [(time, value)], resting at each."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, a), (t1, b) in zip(keys, keys[1:]):
        if t < t1:
            return a + (b - a) * ease((t - t0) / (t1 - t0))
    return keys[-1][1]


def arm_track(t, keys):
    """An arm from pose to pose [(time, name)]; the hand opens and shuts a little after the wrist has gone."""
    if t <= keys[0][0]:
        return A[keys[0][1]]
    for (t0, a), (t1, b) in zip(keys, keys[1:]):
        if t < t1:
            u = (t - t0) / (t1 - t0)
            return blend_arm(A[a], A[b], ease(u), ease((u - .22) / .78))
    return A[keys[-1][1]]


class Mouth:
    """The jaw for lines said at their times [(start, words)], as the game times them (70 ticks a second)."""

    def __init__(self, lines):
        self.lines = [(s, w, mouth_track.keys(w)[0]) for s, w in lines]

    def end(self, i):
        return self.lines[i][0] + self.lines[i][2][-1][0] / 70

    def at(self, t):
        for s, _, keys in self.lines:
            k = (t - s) * 70
            if 0 <= k <= keys[-1][0]:
                for (a, o0, n0), (b, o1, n1) in zip(keys, keys[1:]):
                    if k <= b:
                        u = 1.0 if b == a else (k - a) / (b - a)
                        u = u * u * (3 - 2 * u)
                        return o0 + (o1 - o0) * u, n0 + (n1 - n0) * u
        return 0.0, 0.0

    def loud(self, t):
        """How much is being said about now, smoothly."""
        n = 12
        return sum(self.at(t + (i - n / 2) * .035)[0] for i in range(n + 1)) / (n + 1)


def glances(t, keys):
    """The eyes' small quick looks [(time, right, up)]: each takes a twelfth of a second, before the head follows."""
    x = y = 0.0
    for s, a, b in keys:
        u = ease((t - s) / .085)
        x, y = x + (a - x) * u, y + (b - y) * u
    return x, y


def living(t, blinks=()):
    """What never stops: breath, a little sway, blinks."""
    b = .5 - .5 * math.cos(2 * math.pi * t / 3.4)
    s, c = math.sin(2 * math.pi * t / 7.3), math.sin(2 * math.pi * t / 5.1 + 1.0)
    lids = .18
    for k in blinks:
        d = t - k
        if 0 <= d < .30:
            lids = max(lids, .18 + .82 * (ease(d / .09) if d < .09 else 1 - ease((d - .13) / .17)))
    return b, s, c, lids


# (one hand leads and the other is still or has a small business of its own at another time: neither follows the other)
A["stir"] = blend_arm(A["hang"], A["low"], .22)
A["offer_down"] = dict(A["offer"], w=(.250, -.285, 1.085), f=(.03, -.97, .02))
TALK = Mouth([(1.3, "Good, you made it up from the airlock."), (5.6, "Three things, each from one people only."),
              (10.4, "I did not think I would see it.")])
TALK_LENGTH = 15.5


def talk_pose(t):
    b, s, c, lids = living(t, (.6, 4.9, 8.6, 14.3))
    jaw, purse = TALK.at(t)
    said = TALK.loud(t)
    relief = track(t, [(9.6, 0), (10.8, 1), (13.4, 1), (14.6, 0)])
    return dict(
        left=arm_track(t, [(2.6, "hang"), (4.0, "stir"), (6.6, "stir"), (8.2, "hang"), (9.3, "hang"), (10.8, "heart"), (13.0, "heart"), (14.7, "hang")]),
        right=arm_track(t, [(1.0, "hang"), (1.9, "offer"), (2.5, "offer"), (2.9, "offer_down"), (3.5, "offer_down"), (4.7, "hang"), (5.1, "hang"), (6.2, "tell"), (8.0, "tell"), (9.5, "hang"), (11.4, "hang"), (12.8, "stir"), (14.0, "stir"), (15.3, "hang")]),
        breath=b * .8 + .2 * relief, lamp=(1 + .5 * b) * (1 + .7 * relief), jaw=jaw, purse=purse,
        hips=(track(t, [(4.4, .010), (5.8, -.014), (9.0, -.014), (10.4, .012)]) + .003 * s, 0, -.002 * abs(s)),
        tilt=track(t, [(4.4, -.012), (5.8, .016), (9.0, .016), (10.4, -.014)]) - .003 * s,
        turn=track(t, [(1.0, .03), (2.0, -.05), (3.6, -.05), (4.8, .02), (6.0, .07), (8.4, .07), (9.8, .0)]),
        lean=track(t, [(1.0, 0), (2.0, .045), (3.6, .045), (4.6, 0), (5.2, 0), (6.2, .03), (8.2, .03), (9.4, 0)]),
        yaw=track(t, [(1.0, .02), (1.8, -.16), (3.8, -.16), (4.8, .04), (6.0, -.10), (6.9, .10), (8.2, .10), (9.6, -.02), (12.6, -.02), (13.8, -.12)]) + .012 * c,
        bow=-.10 + .10 * said + track(t, [(9.8, 0), (10.8, .10), (12.0, -.03), (13.6, -.03), (14.6, 0)]) + .008 * s,
        roll=track(t, [(5.0, 0), (6.2, -.045), (8.2, -.045), (9.6, 0), (10.8, .08), (13.2, .08), (14.4, 0)]) + .006 * c,
        lids=max(lids, .18 + .24 * relief), brow=.25 * relief,
        look=glances(t, [(1.5, -.8, -.1), (4.2, 0, 0), (6.4, -.5, .1), (7.2, .3, 0), (8.8, 0, 0), (10.6, -.2, -.5), (12.4, -.7, 0), (14.5, 0, 0)]))


CALL = Mouth([(1.3, "Good, you made it up from the airlock."), (4.6, "The Patient Hand cannot move, and the Ebb is forty days out.")])
CALL_LENGTH = 11.0


def desk_arms(size, at, top):
    """Both hands laid on the desk: places of the room given in the figure's own measure."""
    y, z = (top[1] - at[1]) / size, (top[2] - at[2]) / size
    # (as wide apart as the shoulders, the elbows back and a little out, the hand in one line with the forearm; the board
    # falls away from it at 30 degrees, and the hand lies along it)
    flat = dict(w=(.212, y, z + .040), f=(-.05, -.90, -.36), n=(.04, .36, -.93), c=(.06, .08, .11, .16), s=.32, t=-.05, e=(.42, 1.0, -.25), loose=0.0)
    return flat


def call_pose(t, hands):
    b, s, c, lids = living(t, (.7, 4.2, 7.1, 9.9))
    jaw, purse = CALL.at(t)
    said = CALL.loud(t)
    grave = track(t, [(6.2, 0), (7.4, 1), (9.6, 1), (10.6, 0)])
    lift = blend_arm(hands, A["half"], track(t, [(5.0, 0), (6.0, .42), (6.8, .36), (8.4, 0)]), track(t, [(5.2, 0), (6.2, .5), (6.9, .4), (8.4, 0)]))
    return dict(left=hands, right=lift, breath=b, lamp=1 + .5 * b - .3 * grave, jaw=jaw, purse=purse, lean=.05 + .02 * grave, tilt=.006 * s, turn=.015 * c,
                yaw=track(t, [(1.0, 0), (2.0, -.10), (3.6, .03), (4.8, .03), (6.0, .16), (7.6, -.03)]) + .015 * c,
                bow=-.07 + .09 * said + track(t, [(1.0, .02), (1.6, .07), (2.4, 0), (6.2, 0), (7.4, .07), (9.6, .07), (10.6, .02)]) + .008 * s,
                roll=track(t, [(1.0, 0), (2.2, .045), (3.8, 0), (5.4, -.04), (7.4, 0)]) + .006 * c,
                lids=max(lids, .18 + .14 * grave), brow=.35 * grave,
                look=glances(t, [(3.3, -.7, -.1), (4.35, 0, 0), (5.7, .6, -.25), (7.0, 0, 0), (10.3, -.4, .1), (10.75, 0, 0)]))


# ---------------------------------------------------------------------------------------------
# the room


def room(G):
    """The new bridge, with the desk that is made for a standing person, and nobody in it."""
    import bridge_room as BR
    BR.shell()
    BR.desk(BR._materials())
    return BR


def lamps_on_mask(B, pal, head, k, power=1.0, shine=True):
    """The three lamps the Warden has always had for itself, brought down with it. head: its place in the room."""
    R = math.radians
    for d, w, col, size, rot in (((-2.6, -4.2, 2.3), 260, pal("glow", 28), 2.0, (52, 0, -30)), ((3.4, -3.0, .1), 110, pal("warden", 12), 3.0, (80, 0, 48)),
                                 ((-1.8, 3.2, 1.9), 500, pal("glow", 22), 1.5, (-62, 0, -150))):
        o = B.lamp(tuple(h + v * k for h, v in zip(head, d)), w * k * k * power, col, kind="AREA", size=size * k, rot=tuple(R(v) for v in rot))
        o.visible_glossy = shine or d[1] < 0


def more(what, a, G):
    import bpy
    import blend as B
    import figure as F
    from blend import pal
    OUT, SIZE, shoot, R = G["OUT"], G["SIZE"], G["shoot"], math.radians
    s = bpy.context.scene
    opt = dict(v.split("=") for v in a[1:] if "=" in v)
    if what == "row":                                             # the Warden and the three pilots on one line
        X = (-1.44, -.48, .48, 1.44)
        cam = G["studio"](tuple((x, 0) for x in X), wide=True)
        cam.location, cam.rotation_euler = (0, -11, 1.16), (R(89), 0, 0)
        cam.data.lens = 36 * 11 / 4.1
        W = F.Warden()
        for o in W.desk:
            bpy.data.objects.remove(o)
        W.settle(STAND)
        W.root.location.x = X[0]
        roots = [W.root]
        print("NOTE Warden", G["tallest"](W.root))
        for x, w in zip(X[1:], "ABC"):
            r = G["pilot"](w)
            print("NOTE pilot", w, G["tallest"](r))
            r.location.x = x
            roots.append(r)
        # a scale behind them: a line at each half metre, a brighter one at the Warden's height
        for z in (.5, 1.0, 1.5, 1.85):
            B.box((0, .03, z), (4.2, .002, .004 if z < 1.85 else .006), B.glow("mark%g" % z, pal("steel", 9) if z < 1.85 else pal("glow", 20), .5 if z < 1.85 else 1.0))
        G["gpu"](96)
        for n, turn in (("front", (8, 8, 8, 8)), ("back", (150, 150, 150, 150))):
            for r, d in zip(roots, turn):
                r.rotation_euler.z = R(d)
            shoot(os.path.join(OUT, "row_%s.png" % n), 2400, 1230)
        return
    BR = room(G)
    F.EYES, F.FACE = opt.get("eyes", F.EYES), opt.get("face", F.FACE)
    F.SHAPE, F.COLOUR = opt.get("shape", F.SHAPE), opt.get("colour", F.COLOUR)
    W = F.Warden()
    for o in W.desk:
        bpy.data.objects.remove(o)
    W.root.scale = (SIZE,) * 3
    cam = s.camera
    samples = int(opt.get("samples", 64))
    if what in ("desk", "call", "eyes", "arms"):
        at = (0, .31, .06)
        W.root.location = at
        hands = desk_arms(SIZE, at, (0, -.13, BR.DESK_TOP + .005))
        head = (0, .31, .06 + 1.62 * SIZE)
    if what == "arms":                                            # the stance at the desk: front, side, above, the room's
        p = dict(STAND, left=hands, right=hands, lean=.06, turn=0, breath=.5, bow=-.04)
        W.settle(p, steps=16)
        m = V((0, W.head.matrix_basis.translation.y, 0))
        nose = W.head.matrix_basis.to_3x3() @ V((0, -1, 0))
        W.pose(dict(p, bow=.3))
        down = W.head.matrix_basis.to_3x3() @ V((0, -1, 0))
        print("NOTE bow -.04 looks", tuple(round(v, 3) for v in nose), " bow .3 looks", tuple(round(v, 3) for v in down))
        W.pose(p)
        lamps_on_mask(B, pal, head, .307 * 1.6, .7, False)
        G["gpu"](samples)
        for n, loc, look, lens in (("front", (0, -8.2, 2.2), (0, 0, 1.62), 118), ("side", (-7.6, -.2, 2.0), (0, -.05, 1.62), 108),
                                   ("above", (-3.6, -5.6, 5.0), (0, 0, 1.5), 100)):
            cam.location = loc
            cam.rotation_euler = (V(look) - V(loc)).to_track_quat("-Z", "Y").to_euler()
            cam.data.lens = lens
            shoot(os.path.join(OUT, "arms_%s.png" % n), 1200, 900)
        cam.location = BR.EYE
        cam.rotation_euler, cam.data.lens = (R(90 - BR.DOWN), 0, 0), BR.LENS
        W.pose(dict(p, bow=-.20))
        shoot(os.path.join(OUT, "arms_room.png"), 1920, 1080)
        return
    if what == "eyes":
        W.settle(dict(STAND, left=hands, right=hands, lean=.06, turn=0, bow=-.06), steps=12)
        lamps_on_mask(B, pal, head, .307, 1.0)
        G["gpu"](samples)
        base = dict(STAND, left=hands, right=hands, lean=.06, turn=0, bow=-.06, tilt=0, breath=.4)
        k = (F.SHAPE + (F.COLOUR or "")) if F.FACE else F.EYES
        cam.location = BR.EYE
        cam.rotation_euler, cam.data.lens = (R(90 - BR.DOWN), 0, 0), BR.LENS
        W.pose(dict(base, bow=-.20))
        shoot(os.path.join(OUT, "eyes_%s_room.png" % k), 1920, 1080)
        cam.location = (0, -7.0, head[2] - .16)
        wide = 1.48 * SIZE
        mid = head[2] + .275 * SIZE - wide * 9 / 16 / 2
        cam.rotation_euler, cam.data.lens = (V((0, .2, mid)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler(), 36 * 7.2 / wide
        W.pose(base)
        shoot(os.path.join(OUT, "eyes_%s_call.png" % k), 1920, 1080)
        if F.FACE and "quick" not in opt:
            W.pose(dict(base, yaw=.55, bow=-.04))
            shoot(os.path.join(OUT, "eyes_%s_quarter.png" % k), 1920, 1080)
        if F.FACE:                                                # the whole head, close
            cam.rotation_euler, cam.data.lens = (V((0, .1, head[2] - .01)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler(), 36 * 7.2 / .52
            for n, q in (("front", {}), ("three", dict(yaw=.55, bow=-.04))):
                W.pose(dict(base, **q))
                shoot(os.path.join(OUT, "eyes_%s_%s.png" % (k, n)), 1100, 1000)
        cam.rotation_euler, cam.data.lens = (V((0, .1, head[2] + .035)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler(), 36 * 7.2 / .40
        for n, q in (("rest", {}), ("half", dict(lids=.62)), ("shut", dict(lids=1.0)), ("glad", dict(lids=.30, brow=.30)), ("glance", dict(look=(-1, -.2), yaw=-.10)), ("speak", dict(jaw=.55)),
                     ("turned", dict(yaw=.55))):
            if n not in opt.get("views", n).split(","):
                continue
            W.pose(dict(base, **q))
            shoot(os.path.join(OUT, "eyes_%s_%s.png" % (k, n)), 900, 560)
        return
    if what == "desk":
        p = dict(STAND, left=hands, right=hands, lean=.12, yaw=-.30, turn=-.05, breath=.5, bow=-.20, lids=.12)
        W.settle(p)
        r = G["pilot"](opt.get("pilot", "A"))
        r.scale = (SIZE,) * 3
        r.location, r.rotation_euler.z = (-1.85, -.75, .012), R(75)
        lamps_on_mask(B, pal, head, .307 * 1.6, .7, False)
        G["gpu"](samples)
        shoot(os.path.join(OUT, "room_game.png"), 1920, 1080)    # as the room's own camera has it
        cam.location = (-1.2, -9.6, 3.5)
        cam.rotation_euler = (V((-.55, 0, 1.12)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 60
        shoot(os.path.join(OUT, "room_near.png"), 1920, 1080)
        return
    if what == "call":
        import bpy
        for o in bpy.data.objects:                                # the sill's middle pot would grow out of its shoulder
            if o.type == "MESH":
                c = [o.matrix_world @ V(p) for p in o.bound_box]
                x, y, z = ([p[i] for p in c] for i in range(3))
                m, far = (min(x) + max(x)) / 2, BR.BACK - .22
                if .12 < m < .9 and max(x) - min(x) < 1 and min(z) > BR.SILL and max(z) < 2.6 and abs((min(y) + max(y)) / 2 - far) < .45:
                    o.hide_render = True
        W.settle(call_pose(0, hands), steps=20)
        lamps_on_mask(B, pal, head, .307, 1.0)
        # the picture is 1.48 m wide at the face, the cap's top a little under its upper edge
        wide = 1.48 * SIZE
        cam.location = (0, -7.0, head[2] - .16)
        mid = head[2] + .275 * SIZE - wide * 9 / 16 / 2
        cam.rotation_euler = (V((0, .2, mid)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 36 * 7.2 / wide
        length, pose, d = CALL_LENGTH, (lambda t: call_pose(t, hands)), "call"
    if what == "talk":
        W.root.location, W.root.rotation_euler.z = (2.30, -1.95, .012), R(-26)
        r = G["pilot"](opt.get("pilot", "A"))
        r.scale = (SIZE,) * 3
        r.location, r.rotation_euler.z = (.28, -1.95, .012), R(74)
        W.settle(talk_pose(0), steps=20)
        lamps_on_mask(B, pal, (2.30, -1.95, 1.62 * SIZE), .307 * 1.7, .7)
        cam.location = (.9, -9.6, 2.55)
        cam.rotation_euler = (V((1.42, -1.9, 1.29)) - V(cam.location)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 36 * 7.75 / 5.35
        length, pose, d = TALK_LENGTH, talk_pose, "talk"
    G["gpu"](samples)
    d = os.path.join(OUT, d)
    os.makedirs(d, exist_ok=True)
    if what == "talk" and "only" not in opt:                      # one whole picture, then only the part that moves
        if not os.path.exists(d + "_plate.png"):
            shoot(d + "_plate.png", 1920, 1080)
        s.render.use_border = s.render.use_crop_to_border = True
        s.render.border_min_x, s.render.border_max_x, s.render.border_min_y, s.render.border_max_y = 990 / 1920, 1570 / 1920, 0, 1
    only = [int(v) for v in opt["only"].split(",")] if "only" in opt else None
    part, parts = (int(v) for v in opt.get("part", "0/1").split("/"))      # (several at once share the frames)
    for i in range(int(length * FPS)):
        f = os.path.join(d, "%04d.png" % i)
        W.pose(pose(i / FPS))
        if (only and i not in only) or (not only and (os.path.exists(f) or i % parts != part)):
            continue
        shoot(f if not only else os.path.join(OUT, "%s_%04d.png" % (what, i)), 1920, 1080)
        bpy.ops.outliner.orphans_purge(do_recursive=True) if i % 50 == 49 else None
        if only and i >= max(only):
            break
