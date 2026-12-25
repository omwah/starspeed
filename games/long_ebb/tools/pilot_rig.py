"""Puts a pilot in a pose: every mesh of the figure is bent by the bones it lies on, from how it stands in its suit's
own file. Angles are in degrees; forward is where the pilot faces."""
import math

import bpy
import numpy as np
from mathutils import Matrix, Vector

import parts
from pilot_frames import KINDS, STEPS

BONES = ["pelvis", "chest", "head"] + [b + s for s in "lr" for b in ("upper", "fore", "hand", "thigh", "shin", "foot", "toe")]
AT = {b: i for i, b in enumerate(BONES)}
SIDE = {"l": -1, "r": 1}
# Half the trunk's width and depth, the arm's and the leg's radius, and above which height things ride on the head.
BUILD = {"A": (.165, .12, .055, .085, 1.475), "B": (.225, .18, .085, .11, 1.54), "C": (.19, .14, .068, .10, 1.50)}
SOFT = ("suit", "coat", "strap", "stitches", "neckseal", "hand", "boot", "sole", "hose", "tube", "capstan", "lace", "hood", "wraps")

_made = {}
_plain = parts.skeleton


def _skeleton(*a, **k):
    _made["J"] = _plain(*a, **k)
    return _made["J"]


parts.skeleton = _skeleton      # (the suit moves some joints after: the same table is read when it is done)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def to_line(p, points):
    """How far each place is from a line through the points."""
    out = np.full(len(p), 1e9)
    for a, b in zip(points, points[1:]):
        a, b = np.array(a), np.array(b)
        d = b - a
        t = np.clip(((p - a) @ d) / (d @ d), 0, 1)
        out = np.minimum(out, np.linalg.norm(p - a - t[:, None] * d, axis=1))
    return out


class Rig:
    def __init__(self, which, obs):
        self.which, self.J, self.items, self.lights = which, _made["J"], [], []
        self.size = BUILD[which]
        deps = bpy.context.evaluated_depsgraph_get()
        for o in obs:
            if o.type == "LIGHT":
                self.lights.append((o, o.matrix_world.copy()))
                continue
            m = bpy.data.meshes.new_from_object(o.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
            n = len(m.vertices)
            co = np.empty(n * 3, np.float32)
            m.vertices.foreach_get("co", co)
            m.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", co)
            mw = np.array(o.matrix_world)
            at = co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
            name, new = o.name.split(".")[0], bpy.data.objects.new(o.name + "_posed", m)
            if np.linalg.det(mw[:3, :3]) < 0:
                m.flip_normals()
            new.parent = o.parent
            bpy.context.scene.collection.objects.link(new)
            mats = [s.name for s in m.materials if s]
            self.items.append((new, at, self.weights(name, mats, at)))
            bpy.data.objects.remove(o)
        # what is painted by its place keeps the place it had as the figure stood
        for m in bpy.data.materials:
            if not m.node_tree:
                continue
            nt = m.node_tree
            for link in list(nt.links):
                if link.from_node.type == "TEX_COORD" and link.from_socket.name == "Object":
                    a = nt.nodes.get("rest") or nt.nodes.new("ShaderNodeAttribute")
                    a.name = a.attribute_name = "rest"
                    nt.links.new(a.outputs["Vector"], link.to_socket)

    # ---- which bones each place follows
    def weights(self, name, mats, p):
        soft = name.startswith(SOFT)
        if not soft:
            p = ((p.min(0) + p.max(0)) / 2)[None]
        J, (tw, td, ra, rl, top) = self.J, self.size
        n = len(p)
        W = np.zeros((n, len(BONES)))
        x, y, z = p.T
        hoses = name.startswith(("hose", "tube", "capstan")) and not (name == "capstan" and self.which == "C")
        lead = 1.18 if hoses else top - .02
        head = step(lead, top + .06, z) if soft else (z > top).astype(float)
        if name == "sole" or name == "boot" or name == "hand":
            head *= 0
        if self.which == "A" and name == "box" and "a_rubber" in mats:
            head[:] = 1
        chest = step(.97, 1.17, z)
        arm, leg = {}, {}
        for s in "lr":
            k = SIDE[s]
            line = [J["shoulder", k], J["elbow", k], J["wrist", k], J["wrist", k] + (J["wrist", k] - J["elbow", k]).normalized() * .12]
            q = to_line(p, line) - ra
            u = (np.sqrt((x / tw) ** 2 + (y / td) ** 2) - 1) * min(tw, td)
            u = np.where(z < .95, to_line(p, [J["hip", k], J["knee", k], J["ankle", k]]) - rl, u)
            soften = .012 + .03 * step(1.22, 1.36, z)
            a = step(-soften, soften, u - q) * (x * k > 0) * (z > .6) * (1 - head)
            if name == "hand":
                a = (x * k > 0).astype(float)
            if hoses or name in ("hood", "neckseal", "boot", "sole"):
                a = a * 0
            if name == "pauldron":
                a = np.full(n, .62) * (x * k > 0)
            arm[s] = a
            leg[s] = step(-.02, .02, x * k) * step(.97, .82, z)
        for s in "lr":
            k = SIDE[s]
            a, l = arm[s], leg[s] * (1 - arm["l"] - arm["r"])
            e, w = np.array(J["elbow", k]), np.array(J["wrist", k])
            d = np.array((J["wrist", k] - J["shoulder", k]).normalized())
            t1, t2 = step(-.05, .05, (p - e) @ d), step(-.015, .02, (p - w) @ np.array((J["wrist", k] - J["elbow", k]).normalized()))
            W[:, AT["upper" + s]] = a * (1 - t1)
            W[:, AT["fore" + s]] = a * t1 * (1 - t2)
            W[:, AT["hand" + s]] = a * t1 * t2
            knee, ankle, toe = J["knee", k], J["ankle", k], J["toe", k]
            t1, t2 = step(knee.z + .075, knee.z - .075, z), step(ankle.z + .05, ankle.z - .015, z)
            if name in ("sole", "toecap"):
                t2 = np.ones(n)
            ahead = np.array((toe.x - ankle.x, toe.y - ankle.y, 0))
            ahead /= np.linalg.norm(ahead)
            t3 = step(-.035, .035, (p - np.array(toe)) @ ahead - self.ball)
            W[:, AT["thigh" + s]] = l * (1 - t1)
            W[:, AT["shin" + s]] = l * t1 * (1 - t2)
            W[:, AT["foot" + s]] = l * t1 * t2 * (1 - t3)
            W[:, AT["toe" + s]] = l * t1 * t2 * t3
        left = np.clip(1 - W.sum(1), 0, 1)
        W[:, AT["head"]] = left * head
        W[:, AT["chest"]] = left * (1 - head) * chest
        W[:, AT["pelvis"]] = left * (1 - head) * (1 - chest)
        W /= W.sum(1, keepdims=True)
        return W if soft else W[0]

    ball = 0.0            # how far before the toe's joint the foot bends

    # ---- the pose
    def bones(self, a):
        """The bones' places for a table of angles."""
        J = self.J

        def about(at, *turns):
            m = Matrix.Identity(4)
            for deg, axis in turns:
                m = m @ Matrix.Rotation(math.radians(deg), 4, axis)
            at = Vector(at)
            return Matrix.Translation(at) @ m @ Matrix.Translation(-at)
        M = {}
        M["pelvis"] = Matrix.Translation((a["sway"], 0, 0)) @ about((0, 0, .95), (a["yaw"], "Z"), (a["roll"], "Y"), (a["tilt"], "X"))
        M["chest"] = M["pelvis"] @ about((0, .01, 1.03), (a["twist"] - a["yaw"], "Z"), (-a["roll"] * 1.4, "Y"), (a["lean"] - a["tilt"], "X"))
        M["chest"] = Matrix.Translation((0, 0, a["breath"])) @ M["chest"]
        M["head"] = M["chest"] @ about(J["neck"], (a["look"] - a["twist"], "Z"), (a["cock"], "Y"), (a["nod"] - a["lean"], "X"))
        for i, s in enumerate("lr"):
            k = SIDE[s]
            M["upper" + s] = M["chest"] @ about(J["shoulder", k], (-k * a["out"][i], "Y"), (-a["swing"][i], "X"))
            M["fore" + s] = M["upper" + s] @ about(J["elbow", k], (k * a["inward"][i], "Z"), (-a["elbow"][i], "X"))
            M["hand" + s] = M["fore" + s] @ about(J["wrist", k], (k * a["palm"][i], "Z"), (-a["wrist"][i], "X"))
            M["thigh" + s] = M["pelvis"] @ about(J["hip", k], (-a["yaw"], "Z"), (-a["roll"], "Y"), (-a["thigh"][i] - a["tilt"], "X"))
            M["shin" + s] = M["thigh" + s] @ about(J["knee", k], (a["knee"][i], "X"))
            flat = a["thigh"][i] - a["knee"][i]                     # how far the shin has carried the foot
            M["foot" + s] = M["shin" + s] @ about(J["ankle", k], (flat - a["foot"][i], "X"))
            t = Vector(J["toe", k])
            M["toe" + s] = M["foot" + s] @ about((t.x, t.y, .02), (min(0.0, a["foot"][i]), "X"))
        # the lower foot stands on the floor
        low = 1e9
        for s in "lr":
            k = SIDE[s]
            an, to = J["ankle", k], J["toe", k]
            d = Vector((to.x - an.x, to.y - an.y, 0)).normalized()
            low = min(low, (M["foot" + s] @ (Vector((an.x, an.y, 0)) - d * .07)).z, (M["foot" + s] @ Vector((to.x, to.y, 0))).z,
                      (M["toe" + s] @ (Vector((to.x, to.y, 0)) + d * .05)).z)
        down = Matrix.Translation((0, 0, -low))
        return np.array([np.array(down @ M[b]) for b in BONES])

    def pose(self, name):
        what, way, k = name.split("_")
        self.set(turning(way, int(k)) if what == "turn" else angles(self.which, what, int(k)))

    def set(self, a):
        M = self.bones(a)
        for o, at, W in self.items:
            if W.ndim == 1:                       # a stiff thing moves whole
                m = np.tensordot(W, M, 1)
                u, _, v = np.linalg.svd(m[:3, :3])
                mid = (at.min(0) + at.max(0)) / 2
                out = (at - mid) @ (u @ v).T + m[:3, :3] @ mid + m[:3, 3]
            else:
                m = np.tensordot(W, M[:, :3], 1)
                out = np.einsum("nij,nj->ni", m[:, :, :3], at) + m[:, :, 3]
            o.data.vertices.foreach_set("co", out.astype(np.float32).ravel())
            o.data.update()
        for o, mw in self.lights:
            o.matrix_local = Matrix(M[AT["head"]].tolist()) @ mw


# The step, a leg's angles over it from the heel's touching down: thigh, knee, and the foot's sole (toe up is more than 0).
THIGH = (25, 19, 7, -6, -17, -11, 12, 26)
KNEE = (4, 14, 9, 6, 12, 34, 53, 29)
FOOT = (17, 0, 0, 0, -16, -40, -22, 8)
STRIDE = {"A": 1.0, "B": .82, "C": .94}


# The movements while words are read and chosen: where a joint is, in degrees, at ticks from the movement's beginning; it
# is at 0 before the first and after the last. A hand gets ready, may wait, makes its short quick stroke (the head and the
# chest go a little with it), stays, and sinks back slowly. The wrist comes a frame or so after the forearm, and the
# shoulder's turns begin and end apart from the elbow's, so that a hand goes in an arc. One arm leads; the other is
# still or hardly shifts, at times of its own, and never does again what the first did.
MOVES = {
    "talk": {                                     # the left hand comes up and marks a word with a short beat down
        "elbow l": ((0, 0), (40, 32), (54, 32), (68, 20), (84, 22), (140, 0)),
        "swing l": ((4, 0), (46, 7), (56, 7), (72, 4), (128, 0)),
        "inward l": ((0, 0), (32, -7), (52, -5), (70, 3), (134, 0)),
        "wrist l": ((8, 0), (34, -6), (58, -8), (75, 11), (92, 5), (138, 0)),
        "palm l": ((52, 0), (74, 12), (130, 0)),
        "swing r": ((20, 0), (100, -3), (140, 0)), "elbow r": ((20, 0), (100, 4), (140, 0)),
        "nod": ((48, 0), (68, 5), (100, 1), (130, 0)), "look": ((0, 0), (50, -3), (130, 0)),
        "lean": ((50, 0), (70, 1.2), (120, 0)), "twist": ((0, 0), (60, -1.5), (130, 0))},
    "open": {                                     # the right hand turns outward, low; it waits half way down
        "elbow r": ((0, 0), (36, 24), (56, 29), (78, 27), (110, 7), (126, 0)),
        "inward r": ((0, 0), (34, -4), (58, 10), (80, 9), (118, 0)),
        "out r": ((6, 0), (38, 2), (60, 6), (82, 5), (124, 0)),
        "palm r": ((34, 0), (62, 20), (84, 17), (122, 0)),
        "wrist r": ((8, 0), (38, 5), (64, -8), (86, -5), (124, 0)),
        "swing l": ((0, 0), (62, -2.5), (126, 0)),
        "cock": ((30, 0), (58, 2.5), (120, 0)), "nod": ((36, 0), (56, 2.5), (100, 0)),
        "twist": ((10, 0), (58, 2.5), (126, 0))},
    "weigh": {                                    # the right hand beats twice, unevenly; the left is raised a little
        "elbow r": ((0, 0), (42, 21), (59, 15), (80, 27), (96, 14), (112, 15), (150, 0)),
        "swing r": ((0, 0), (46, 4), (62, 3), (84, 7), (100, 4), (144, 0)),
        "inward r": ((0, 0), (38, -4), (78, -9), (98, -3), (146, 0)),
        "wrist r": ((8, 0), (44, -4), (66, 5), (84, -7), (104, 11), (122, 4), (150, 0)),
        "elbow l": ((30, 0), (90, 9), (150, 0)), "out l": ((30, 0), (96, 2), (150, 0)),
        "nod": ((42, 0), (59, 2), (78, 0), (96, 5.5), (140, 0)), "look": ((0, 0), (70, 3), (150, 0)),
        "lean": ((78, 0), (97, 1.3), (140, 0))},
    "nod": {                                      # a nod and a smaller one after it, one wrist turning slightly
        "nod": ((0, 0), (22, 9), (42, 1.5), (60, 5), (96, 0)),
        "lean": ((0, 0), (24, 1), (60, .5), (96, 0)),
        "wrist l": ((8, 0), (34, 9), (70, 4), (96, 0)),
        "palm l": ((8, 0), (38, 8), (94, 0)),
        "elbow l": ((4, 0), (30, 4), (92, 0))},
}


def along(points, t):
    """Where a joint is at tick `t`: from each point to the next with the least jerk, as a hand moves by nature (its speed
    a bell: Flash and Hogan 1985)."""
    if t <= points[0][0] or t >= points[-1][0]:
        return 0.0
    for (a, u), (b, v) in zip(points, points[1:]):
        if t <= b:
            s = (t - a) / (b - a)
            return u + (v - u) * s ** 3 * (10 - 15 * s + 6 * s * s)


def turning(way, k):
    """A turn on the spot, one foot raised a little and set down again: the one for `se`, the other for `en`."""
    a = still()
    i, up = ("se", "en").index(way), (.6, 1.0, .5)[k]
    a["thigh"][i], a["knee"][i], a["foot"][i] = 13 * up, 27 * up, -10 * up
    a["swing"][1 - i], a["elbow"] = 5 * up, [4 * up, 4 * up]
    a["lean"], a["nod"] = 1.5 * up, 1.5 * up
    return a


def still():
    return dict(sway=0.0, yaw=0.0, roll=0.0, tilt=0.0, lean=0.0, twist=0.0, look=0.0, cock=0.0, nod=0.0, breath=0.0,
                out=[0, 0], swing=[0, 0], inward=[0, 0], elbow=[0, 0], palm=[0, 0], wrist=[0, 0], thigh=[0, 0], knee=[0, 0], foot=[0, 0])


def angles(which, what, k):
    a = still()
    if what == "stand":
        a["breath"] = .005 * k
        a["nod"] = 1.5 * k
        a["elbow"] = [2 * k, 2 * k]
    elif what in MOVES:
        ticks = KINDS[what]
        t = sum(ticks[:k]) + ticks[k] / 2                         # the middle of the frame's time
        for key, way in MOVES[what].items():
            name, _, arm = key.partition(" ")
            if arm:
                a[name]["lr".index(arm)] = along(way, t)
            else:
                a[name] = along(way, t)
    elif what == "walk":
        g = STRIDE[which]
        for i in (0, 1):
            j = (k + i * STEPS // 2) % STEPS
            a["thigh"][i], a["knee"][i], a["foot"][i] = THIGH[j] * g, KNEE[j] * (g + 1) / 2, FOOT[j] * g
            swing = math.cos(2 * math.pi * (j - .3) / STEPS)       # an arm goes against its own leg
            a["swing"][i] = (-17 * swing + 1) * g
            a["elbow"][i] = 11 - 7 * swing
            a["out"][i] = 3 if which != "B" else 5
        t = 2 * math.pi * (k - .3) / STEPS
        a["yaw"], a["twist"] = 5 * g * math.cos(t), -5 * g * math.cos(t)
        a["sway"] = -.016 * math.sin(t + .4)
        a["roll"] = 2.0 * math.sin(t + .4)
        a["lean"], a["nod"] = 4 if which != "B" else 6, 2
        if which == "C":
            a["lean"], a["nod"] = 6, 5
    return a
