#!/usr/bin/env python3
"""Stand-in pictures of the three pilots for the new game's pilot page (pictures/pilot_<suit>.png).

    python3 tools/pilot_art.py pictures

Flat figures, to be replaced by rendered ones. What a picture that takes its place must keep: an
8-bit palette PNG, entry 0 clear, the parts a colour scheme repaints in the runs of entries that
`pilot.json` names (here 16..31 the suit's cloth, 32..47 its trim, 48..63 the visor or goggles),
each run from dark to light. Standard library only.
"""
import os
import struct
import sys
import zlib

WIDTH, HEIGHT = 520, 840
CLOTH, TRIM, VISOR = 16, 32, 48
OUTLINE, BOOT, BOOT_LIT, LAMP, DARK, BRASS = 1, 2, 3, 4, 5, 6


def palette():
    colours = [(0, 0, 0)] * 256
    fixed = [(14, 16, 22), (40, 38, 40), (72, 68, 68), (255, 214, 120), (30, 32, 40), (176, 138, 78)]
    colours[1:1 + len(fixed)] = fixed
    for base, colour in ((CLOTH, (128, 136, 150)), (TRIM, (170, 140, 96)), (VISOR, (90, 150, 190))):
        for i in range(16):
            k = 0.35 + 1.3 * i / 15
            colours[base + i] = tuple(min(255, int(c * k)) for c in colour)
    return colours


class Canvas:
    def __init__(self):
        self.pixels = bytearray(WIDTH * HEIGHT)

    def shape(self, box, inside, ink):
        """Fills where `inside` holds, with an outline. A ramp (16 or more) is shaded as a round
        thing lit from the upper left."""
        x0, y0, x1, y1 = box
        for y in range(max(y0 - 3, 0), min(y1 + 3, HEIGHT)):
            for x in range(max(x0 - 3, 0), min(x1 + 3, WIDTH)):
                if inside(x, y):
                    if ink >= CLOTH:
                        across = (x - x0) / max(x1 - x0, 1)
                        down = (y - y0) / max(y1 - y0, 1)
                        light = 1.0 - ((across - 0.3) ** 2 * 1.8 + (down - 0.25) ** 2 * 0.5)
                        self.pixels[y * WIDTH + x] = ink + max(0, min(15, int(light * 15)))
                    else:
                        self.pixels[y * WIDTH + x] = ink
                elif inside(x - 3, y) or inside(x + 3, y) or inside(x, y - 3) or inside(x, y + 3):
                    self.pixels[y * WIDTH + x] = OUTLINE

    def ellipse(self, cx, cy, rx, ry, ink):
        self.shape((cx - rx, cy - ry, cx + rx, cy + ry),
                   lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1, ink)

    def limb(self, ax, ay, bx, by, ra, rb, ink):
        """A tapering capsule from (ax, ay) to (bx, by)."""
        dx, dy = bx - ax, by - ay
        length = dx * dx + dy * dy or 1

        def inside(x, y):
            t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / length))
            r = ra + (rb - ra) * t
            return (x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2 <= r * r

        r = max(ra, rb)
        self.shape((min(ax, bx) - r, min(ay, by) - r, max(ax, bx) + r, max(ay, by) + r), inside, ink)

    def block(self, x0, y0, x1, y1, round_, ink):
        def inside(x, y):
            if not (x0 <= x <= x1 and y0 <= y <= y1):
                return False
            nx = max(x0 + round_ - x, 0, x - (x1 - round_))
            ny = max(y0 + round_ - y, 0, y - (y1 - round_))
            return nx * nx + ny * ny <= round_ * round_

        self.shape((x0, y0, x1, y1), inside, ink)

    def png(self):
        def chunk(kind, body):
            return (struct.pack(">I", len(body)) + kind + body
                    + struct.pack(">I", zlib.crc32(kind + body)))

        rows = b"".join(b"\0" + bytes(self.pixels[y * WIDTH:(y + 1) * WIDTH]) for y in range(HEIGHT))
        return (b"\x89PNG\r\n\x1a\n"
                + chunk(b"IHDR", struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 3, 0, 0, 0))
                + chunk(b"PLTE", bytes(v for c in palette() for v in c))
                + chunk(b"tRNS", b"\0")
                + chunk(b"IDAT", zlib.compress(rows, 9))
                + chunk(b"IEND", b""))


def figure(suit):
    """The flight suit is slim, the work suit heavy, the patched suit between, with a hood."""
    c = Canvas()
    bulk = {"flight": 0, "work": 16, "patched": 7}[suit]
    mid = WIDTH // 2
    for side in (-1, 1):
        c.limb(mid + side * 44, 470, mid + side * 58, 620, 38 + bulk, 28 + bulk, CLOTH)
        c.limb(mid + side * 58, 620, mid + side * 66, 750, 28 + bulk, 22 + bulk, CLOTH)
        c.block(mid + side * 66 - 34 - bulk // 2, 742, mid + side * 66 + 34 + bulk // 2, 806, 22, BOOT)
        c.block(mid + side * 66 - 26, 724, mid + side * 66 + 26, 748, 8, TRIM)
        c.limb(mid + side * (86 + bulk), 236, mid + side * (132 + bulk), 362, 32 + bulk, 25 + bulk, CLOTH)
        c.limb(mid + side * (132 + bulk), 362, mid + side * (146 + bulk), 470, 25 + bulk, 19 + bulk, CLOTH)
        c.ellipse(mid + side * (148 + bulk), 494, 22 + bulk // 2, 30, BOOT_LIT)
        c.ellipse(mid + side * (86 + bulk), 232, 30 + bulk, 24 + bulk // 2, TRIM)
    c.block(mid - 78 - bulk, 200, mid + 78 + bulk, 440, 56, CLOTH)
    c.block(mid - 66 - bulk, 420, mid + 66 + bulk, 500, 30, CLOTH)
    c.block(mid - 70 - bulk, 420, mid + 70 + bulk, 446, 8, TRIM)
    if suit == "flight":
        c.ellipse(mid, 128, 66, 76, CLOTH)
        c.ellipse(mid, 132, 50, 54, VISOR)
        c.limb(mid - 40, 224, mid + 30, 410, 8, 8, TRIM)
        c.block(mid + 16, 258, mid + 58, 292, 6, DARK)
    elif suit == "work":
        c.block(mid - 76, 62, mid + 76, 204, 46, CLOTH)
        c.block(mid - 56, 118, mid + 56, 142, 8, VISOR)
        c.ellipse(mid + 56, 80, 18, 18, LAMP)
        c.block(mid - 62, 264, mid + 62, 366, 14, TRIM)
        for x in (-34, 0, 34):
            c.ellipse(mid + x, 340, 10, 10, BRASS)
    else:
        c.ellipse(mid, 132, 80, 86, CLOTH)
        c.ellipse(mid, 140, 52, 60, DARK)
        for side in (-1, 1):
            c.ellipse(mid + side * 24, 124, 20, 18, VISOR)
        c.block(mid - 30, 152, mid + 30, 196, 16, BOOT_LIT)
        c.block(mid - 58, 270, mid - 8, 322, 6, TRIM)
        c.block(mid + 18, 366, mid + 62, 408, 6, TRIM)
        c.block(mid - 84, 580, mid - 36, 640, 6, TRIM)
        c.limb(mid - 70, 214, mid + 70, 214, 18, 18, TRIM)
    return c


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for suit in ("flight", "work", "patched"):
        with open(os.path.join(sys.argv[1], "pilot_%s.png" % suit), "wb") as out:
            out.write(figure(suit).png())


if __name__ == "__main__":
    main()
