"""Writes tools/palette.json: the one palette every indexed picture of the game shares.

Entry 0 is clear. Entries 1 to 224 are the game's 224 colours, in named ramps that run from dark to
light. Entries 225 to 239 are left black and unused, and 240 to 255 belong to the toolkit, so no
picture names them. Usage: palette.py [out.json] (default: palette.json beside this script).
"""
import json
import os
import sys

sys.dont_write_bytecode = True

# name, first entry, count, anchor colours (sRGB) the ramp is drawn through, and whether it turns
# round (a loop, for runs that are cycled) instead of running dark to light.
RAMPS = [
    ("grey", 1, 16, [(6, 6, 9), (92, 94, 104), (250, 250, 246)], False),
    ("steel", 17, 16, [(8, 12, 22), (58, 82, 112), (198, 220, 232)], False),
    ("paint", 33, 16, [(22, 9, 6), (150, 78, 30), (246, 208, 132)], False),
    ("dust", 49, 15, [(7, 5, 24), (86, 52, 132), (232, 176, 214)], False),
    ("glow", 64, 32, [(2, 1, 1), (96, 14, 6), (226, 104, 14), (255, 206, 84), (255, 250, 214)], False),
    ("vellid", 96, 16, [(20, 14, 36), (128, 110, 150), (246, 238, 214)], False),
    ("orrow", 112, 16, [(20, 4, 4), (150, 40, 22), (255, 164, 80)], False),
    ("sesh", 128, 16, [(2, 18, 22), (20, 112, 98), (176, 240, 190)], False),
    ("warden", 144, 16, [(6, 10, 30), (40, 76, 150), (170, 208, 250)], False),
    ("signal", 160, 16, [(0, 14, 18), (0, 132, 150), (190, 255, 250)], False),
    ("shimmer_warm", 176, 8, [(120, 30, 8), (255, 150, 30), (255, 236, 150), (255, 150, 30)], True),
    ("shimmer_cool", 184, 8, [(16, 50, 120), (60, 150, 220), (210, 246, 255), (60, 150, 220)], True),
    ("ice", 192, 16, [(10, 22, 40), (96, 150, 190), (240, 250, 255)], False),
    ("go", 208, 8, [(4, 26, 8), (40, 170, 60), (190, 255, 170)], False),
    ("stop", 216, 8, [(34, 2, 4), (200, 30, 30), (255, 170, 150)], False),
    ("mark", 224, 1, [(255, 238, 60)], False),
]


def _lerp(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def ramp(anchors, count, loop):
    if count == 1:
        return [tuple(anchors[0])]
    out = []
    pts = list(anchors) + ([anchors[0]] if loop else [])
    spans = len(pts) - 1
    for i in range(count):
        t = i / count if loop else i / (count - 1)
        f = t * spans
        k = min(int(f), spans - 1)
        c = _lerp(pts[k], pts[k + 1], f - k)
        out.append(tuple(int(round(v)) for v in c))
    return out


def build():
    colours = [(0, 0, 0)] * 256
    names = {}
    for name, first, count, anchors, loop in RAMPS:
        for i, c in enumerate(ramp(anchors, count, loop)):
            colours[first + i] = c
        names[name] = [first, count]
    return {
        "clear": 0,
        "first": 1,
        "last": 224,
        "free": [225, 239],
        "toolkit": [240, 255],
        "ramps": names,
        "cycled": ["shimmer_warm", "shimmer_cool"],
        "colours": [list(c) for c in colours[:240]],
    }


def load(path=None):
    path = path or os.path.join(os.path.dirname(os.path.abspath(__file__)), "palette.json")
    with open(path) as f:
        return json.load(f)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "palette.json")
    p = build()
    used = set()
    for name, (first, count) in p["ramps"].items():
        for i in range(first, first + count):
            assert i not in used and 1 <= i <= 224, name
            used.add(i)
    assert len(used) == 224
    with open(out, "w") as f:
        f.write("{\n")
        keys = list(p)
        for k in keys[:-1]:
            f.write('  "%s": %s,\n' % (k, json.dumps(p[k])))
        f.write('  "colours": [\n')
        rows = [p["colours"][i:i + 8] for i in range(0, 240, 8)]
        f.write(",\n".join("    " + ", ".join(json.dumps(c) for c in r) for r in rows))
        f.write("\n  ]\n}\n")


if __name__ == "__main__":
    main()
