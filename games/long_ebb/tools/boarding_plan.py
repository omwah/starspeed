"""Draws where the rooms of tools/boarding_rooms.py lie in the tug: its own model from above and from the side.

    python3 tools/boarding_plan.py <out.png>

The rooms are placed by the measures their pictures are made with. The bow is at the right, so that the lower drawing looks
the way the picture of the airlock room does. Needs Pillow."""
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from PIL import Image, ImageDraw, ImageFont

import boarding_rooms as way
import glb_read

SCALE = 34.0
WIDE, TALL = 1640, 1790
LEFT = 70 + 21.4 * SCALE                          # where the tug's middle is across
ABOVE, BESIDE = 690, 1510                         # and down: its middle line from above, its zero height from the side
MOVED = (0.235, -0.614)                           # the file's middle against tools/ships.py's (forward, up)
DECK = 4.7
SKY, INK, BRIDGE, LOCK, ROUTE, WARN = (17, 20, 30), (226, 230, 238), (90, 200, 215), (246, 178, 64), (255, 92, 92), (255, 140, 140)


def font(size, bold=False):
    return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf" % ("-Bold" if bold else ""), size)


def above(x, z):
    """x to port, z forward (metres), seen from above: port is up, the bow at the right."""
    return LEFT + z * SCALE, ABOVE - x * SCALE


def beside(y, z):
    """Seen from starboard, looking to port."""
    return LEFT + z * SCALE, BESIDE - y * SCALE


def bridge(x, y, z=0.0):
    """A place of the bridge's picture, on the tug: (to port, up, forward)."""
    return -x * way.METRE, DECK + z * way.METRE, 20.9 - (way.FRONT - y) * way.METRE


def lock(x, y, z=0.0):
    return 8.25 - (way.LOCK["y"] - y) * way.METRE, DECK + (z - way.DECKS) * way.METRE, 13.2 + (x - way.LOCK["x"]) * way.METRE


def hull(d, top):
    """The model, plain: every triangle that faces the eye, the farthest first."""
    out = []
    for part in glb_read.read(os.path.join(HERE, "..", "models", "tug.glb")):
        pts = [(x, y - MOVED[1], z - MOVED[0]) for x, y, z in part["points"]]
        for t in part["triangles"]:
            a, b, c = (pts[i] for i in t)
            u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
            n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            long = math.sqrt(sum(k * k for k in n)) or 1.0
            face = (n[1] if top else -n[0]) / long
            if face > 0.02:
                grey = sum(part["colour"]) / 3
                shade = tuple(int(k * (0.45 + 0.4 * face) * (0.5 + 0.8 * grey)) for k in (118, 128, 146))
                out.append((sum(p[1] if top else -p[0] for p in (a, b, c)), [above(p[0], p[2]) if top else beside(p[1], p[2]) for p in (a, b, c)], shade))
    for _, pts, shade in sorted(out, key=lambda o: o[0]):
        d.polygon(pts, fill=shade)


def main():
    im = Image.new("RGB", (WIDE, TALL), SKY)
    d = ImageDraw.Draw(im)
    hull(d, True)
    hull(d, False)
    over = Image.new("RGBA", im.size, (0, 0, 0, 0))
    o = ImageDraw.Draw(over)

    def room(pts, col):
        o.polygon(pts, fill=col + (105,), outline=col + (255,), width=4)
    S, R0 = way.SIDE, way.REAR
    x0, x1 = way.ROOM["x0"], way.ROOM["x1"]
    near = way.LANDED[1] - 1.9                        # (toward the eye of its picture the room is left open: about so far)
    side = [(x0, way.LOCK["y"])] + way.HULL + [(x1, near), (x0, near)]
    room([above(lock(*p)[0], lock(*p)[2]) for p in side], LOCK)
    room([above(bridge(x, y)[0], bridge(x, y)[2]) for x, y in ((-S, way.FRONT), (S, way.FRONT), (S, R0), (-S, R0))], BRIDGE)
    low, z0, z1, tall = lock(0, 0)[1], lock(x0, 0)[2], lock(x1, 0)[2], way.ROOM["z"] * way.METRE
    room([beside(low, z0), beside(low, z1), beside(low + tall, z1), beside(low + tall, z0)], LOCK)
    zb = bridge(0, R0)[2]
    room([beside(DECK, zb), beside(DECK, 20.9), beside(DECK + 2.2, 20.9), beside(DECK + 2.2, zb)], BRIDGE)
    im.paste(over, (0, 0), over)

    # the hoist and its shaft
    f, half = way.HOIST, way.HOIST["w"] / 2 * way.METRE
    lx, _, lz = bridge(f["x"], f["y"])
    d.rectangle([*above(lx + half, lz - half), *above(lx - half, lz + half)], fill=(70, 78, 96), outline=INK, width=4)
    d.rectangle([*beside(DECK, lz - half), *beside(low, lz + half)], outline=INK, width=3)
    for y in (DECK, low):
        d.line([beside(y, lz - half), beside(y, lz + half)], fill=INK, width=8)
    # the crew's lock, the tube and the ark
    zl, w = 13.2, way.LOCK["w"] * way.METRE / 2
    ark = 8.5 + 7.2
    d.rectangle([*above(ark + 1.4, 1.0), *above(ark, 22.2)], fill=(58, 70, 98), outline=(120, 140, 180), width=3)
    d.rectangle([*above(ark, zl - 1.2), *above(8.55, zl + 1.2)], outline=(150, 165, 200), width=3)
    d.rectangle([*above(8.8, zl - w), *above(8.3, zl + w)], fill=LOCK)
    d.rectangle([*beside(low + 2.0, zl - w), *beside(low, zl + w)], outline=LOCK, width=5)

    def arrow(pts, col=ROUTE):
        d.line(pts, fill=col, width=7, joint="curve")
        (ax, ay), (bx, by) = pts[-2:]
        t = math.atan2(by - ay, bx - ax)
        d.polygon([(bx + 16 * math.cos(t), by + 16 * math.sin(t))] + [(bx + 13 * math.cos(t + s), by + 13 * math.sin(t + s)) for s in (2.3, -2.3)], fill=col)
    up, down = [bridge(*p) for p in way.WALKS["tug_bridge"]], [lock(*p) for p in way.WALKS["tug_lock"][:4]]
    up[-1] = bridge(f["x"], f["y"])
    arrow([above(p[0], p[2]) for p in up] + [above(p[0], p[2]) for p in down] + [above(ark + 0.3, zl)])
    arrow([beside(p[1] + 0.12, p[2]) for p in up + down])
    for p in (above(up[0][0], up[0][2]), beside(up[0][1] + 0.12, up[0][2])):
        d.ellipse([p[0] - 9, p[1] - 9, p[0] + 9, p[1] + 9], fill=ROUTE)

    def say(x, y, text, col=INK, size=21, bold=False, to=None):
        if to:
            wide = max(d.textlength(t, font=font(size, bold)) for t in text.split("\n"))
            d.line([(x + wide + 8, y + 13), to], fill=col, width=2)
        d.multiline_text((x, y), text, font=font(size, bold), fill=col, spacing=6)
    say(30, 18, "Where the rooms are in the tug", size=32, bold=True)
    say(30, 64, "Drawn over the game's own 3D model of the tug (43 m long, 17 m across), docked with her left side to the ark.\n"
        "Red: the way the pilot walks. What is not coloured is unused.", size=20)
    say(70, 150, "THE ARK (Patient Hand), 7 m off", (190, 205, 235), 20, to=above(ark + 0.7, 1.0))
    say(330, 270, "A tube between the two", (190, 205, 235), 20, to=above(12.5, zl - 1.2))
    say(330, 330, "The crew door the model has", LOCK, 20, to=above(8.6, zl - w))
    say(30, 1010, "FROM ABOVE\nbow at the right, the tug's left side at the top", size=22, bold=True)
    say(560, 1135, "The bridge: windows on all four sides", BRIDGE, 20, to=beside(DECK + 1.6, zb))
    say(560, 1175, "The hoist: down 4.4 m", INK, 20, to=beside(3.6, lz - half))
    say(560, 1215, "The airlock room", LOCK, 20, to=beside(low + tall, z0 + 0.6))
    say(30, 1722, "FROM THE SIDE\nthe same way the airlock room's picture looks", size=22, bold=True)
    im.save(sys.argv[1])


if __name__ == "__main__":
    main()
