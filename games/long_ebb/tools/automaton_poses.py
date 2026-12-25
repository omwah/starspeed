"""The automatons' frames on the bridge: which there are of each, how long each is shown, and the pose of each.

A frame is <what>_<way>_<step>. All facings are drawn: what an automaton carries is on one side of it, so none can be
another's mirror picture."""
import math

TURN = {"s": 0, "e": 90, "n": 180, "w": 270, "ne": 135, "nw": 225}
WAYS = ("s", "n", "e", "w")
STEPS = 16                       # the walk's
KINDS = ("fitter", "porter", "loader", "mender", "damage_control", "gardener", "sweeper", "surveyor")
# What each does besides standing and walking: (what, frames, facings).
MORE = {
    "fitter": (("work", 12, WAYS + ("ne", "nw")), ("look", 6, WAYS + ("ne", "nw"))),
    "porter": (("hold", 1, WAYS), ("carry", STEPS, WAYS), ("lift", 8, WAYS), ("reach", 8, WAYS), ("part", 1, WAYS)),
}
# The tags, in the frames above and the ticks (70 a second) of each: a walk's round is 96, 1.37 seconds.
STILL, STEP = 350, 6
_UP, _DOWN = tuple(range(8)), tuple(range(7, -1, -1))
TAGS = {
    "stand": (("stand", (0,), STILL),), "walk": (("walk", tuple(range(STEPS)), STEP),),
    "work": (("work", tuple(range(12)), 12),),
    "look": (("look", tuple(range(6)), 9), ("look", (5,), 105), ("look", tuple(range(4, -1, -1)), 9)),
    "hold": (("hold", (0,), STILL),), "carry": (("carry", tuple(range(STEPS)), STEP),),
    "lift": (("lift", _UP, 9),), "reach": (("reach", _UP, 9),),
    "set": (("lift", _DOWN, 5), ("reach", _DOWN, 5)),
}
ONCE = {"look": "work", "lift": "hold", "set": "stand", "reach": None}   # played once, and what comes after; the others go round


def frames(kind):
    out = [("stand", w, 0) for w in WAYS] + [("walk", w, i) for w in WAYS for i in range(STEPS)]
    return out + [(what, w, i) for what, n, ways in MORE.get(kind, ()) for w in ways for i in range(n)]


def tags(kind):
    """(tag, [(frame, ticks)]) of a kind, in the sheet's order."""
    mine = {f[0] for f in frames(kind)}
    out = []
    for what, runs in TAGS.items():
        if runs[0][0] not in mine:
            continue
        for w in dict.fromkeys(w for q, w, _ in frames(kind) if q == runs[0][0]):
            out.append((what + "_" + w, [((q, w, i), t) for q, steps, t in runs for i in steps]))
    return out


def ease(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------------------------------------
# The poses (inside Blender)

CARRY, LOW = (0, -0.33, 1.06), (0, -0.65, 0.7)    # where the porter's part is carried, and where it is set down


def grip(c):
    """Both hands on a part whose middle is at c."""
    from mathutils import Vector as V
    c = V(c)
    return {k: (c + V((k * 0.185, 0.1, 0.012)), (-k * 0.12, -1, -0.05), (-k, -0.1, 0)) for k in (-1, 1)}


def fitter_work(k, up):
    """Eight frames screwing home, four drawing back and setting again; `up` (0 to 1) it stops and looks round. The
    pose, and how far round the driver is."""
    from mathutils import Matrix, Vector as V

    import automaton as A
    R = math.radians
    inv = (Matrix.Translation((-3.02, 0.42, 0)) @ Matrix.Rotation(R(-128), 4, "Z")).inverted()
    rot = inv.to_3x3()
    press = 0.0 if k < 8 else (0.045, 0.085, 0.06, 0.02)[k - 8]
    aim = V((-0.86, 0.42, -0.08)).normalized()
    hold = inv @ (V((-3.86, 1.0, 1.2)) - aim * (0.40 + press + 0.05 * up))
    al = rot @ aim                       # the driver lies along the thumb's side of the fist
    fingers = al.cross(V((0, 0, 1))).normalized() * 0.55 + V((0, 0, 0.35))
    fingers = (fingers - al * fingers.dot(al)).normalized()
    palm = al.cross(fingers)
    rock = Matrix.Rotation(R((-25, -8, 10, 28)[k % 4] if k < 8 else 0), 3, al)   # the wrist, a quarter turn at a time
    fingers, palm = rock @ fingers, rock @ palm
    hm = A.frame((0, 0, 0), fingers, palm)
    if (hm.to_3x3() @ V((-1, 0, 0))).dot(al) < 0:
        palm = -palm
        hm = A.frame((0, 0, 0), fingers, palm)
    other = inv @ V((-3.42, 0.93, 1.5))
    return dict(drop=0.05, lean=0.16 - 0.1 * up, twist=R(3 * math.sin(k * math.pi / 6) + 36 * up), yaw=R(4 + 80 * up),
                pitch=0.16 - 0.3 * up, roll=0.07 * (1 - up), feet={-1: (-0.09, 0, 0), 1: (0.07, 0, 0)},
                hands={1: (hold - hm.to_3x3() @ V((0, -0.034, 0.088)), fingers, palm),
                       -1: (other, rot @ V((-0.35, 0.5, 0.7)), rot @ V((-0.5, 0.6, -0.1)))}), R(-15 * min(k, 7))


class Actor:
    """One automaton with what it works with, told to stand as a frame has it."""
    def __init__(self, kind):
        import automaton as A
        self.a = A.Automaton(kind, kind)
        self.driver = A.driver(self.a, 1) if kind == "fitter" else None
        self.part = None
        if kind == "porter":
            import blend as B
            from blend import pal
            self.part = A.part(dict(dark=B.mat("pdark", pal("steel", 5), 0.5, 0.5, grain=0.3), steel=self.a.steel,
                                    copper=B.mat("pcopper", pal("orrow", 9), 0.35, 1.0, grain=0.2), amber=B.glow("pamber", pal("glow", 20), 2.0)))
            self.part.parent = self.a.root

    def tall(self):
        """How high the shell of its head reaches as it stands, at size 1."""
        import bpy
        from mathutils import Vector as V
        self.pose("stand", 0, 0.0)
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        obs = [o for o in self.a.bones["head"].children_recursive if o.name.startswith("head")]
        return max((o.evaluated_get(dg).matrix_world @ V(c)).z for o in obs for c in o.evaluated_get(dg).bound_box)

    def pose(self, what, i, heading, at=(0, 0)):
        from mathutils import Matrix, Vector as V

        import automaton as A
        import automaton_kit as kit
        a, held = self.a, None
        if what == "stand":
            kw = dict(a.stand, pitch=0.05) if a.kind == "porter" else a.stand
        elif what == "walk":
            kw = kit.stride(a, (i + 0.25) / STEPS)
        elif what in ("work", "look"):
            kw, round_ = fitter_work(i if what == "work" else 0, ease((i + 1) / 6) if what == "look" else 0.0)
            self.driver.matrix_basis = (Matrix.Translation((0, -0.034, 0.088)) @ Matrix.Rotation(-math.pi / 2, 4, "Y")
                                        @ Matrix.Rotation(round_, 4, "Z"))
        elif what == "hold":
            held, kw = V(CARRY), dict(hands=grip(CARRY), pitch=0.08)
        elif what == "carry":
            kw = A.walk((i + 0.25) / STEPS, load=True)
            held = V(CARRY) + V((kw["shift"] * 0.6, 0, -0.6 * (kw["drop"] - 0.031)))
            kw.update(hands=grip(held), pitch=0.08)
        elif what == "part":
            kw, held = {}, V(LOW)
        else:                            # lift: from down there up to be carried; reach: down there with empty hands
            t = ease(i / 7)
            u = 1 - t if what == "lift" else t
            c = V(CARRY).lerp(V(LOW), u)
            g = grip(c)
            if what == "lift":
                held = c
            else:
                rest = {s: (V((s * 0.31, -0.08, 0.86)), V((s * 0.05, -0.3, -1)), V((-s, -0.1, 0))) for s in (-1, 1)}
                g = {s: tuple(V(p).lerp(V(q), u ** 0.6) for p, q in zip(rest[s], g[s])) for s in (-1, 1)}
            kw = dict(lean=0.62 * u, drop=0.03 + 0.1 * u, hands=g, pitch=0.08 + 0.32 * u)
        a.pose(at, heading, **kw)
        if self.part:
            show = held is not None
            for o in self.part.children_recursive:
                o.hide_render = not show
            for o in a.root.children_recursive:
                if o is not self.part and o.parent is not self.part:
                    o.hide_render = what == "part"
            if show:
                self.part.matrix_basis = Matrix.Translation(held)
