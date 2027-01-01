"""Draws the picture of the hangar room: pictures/hangar.png, 1280 by 720.

    python3 tools/room.py

Plain shapes with soft shades, drawn with the standard library only, the same on every machine.
"""
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WIDE, HIGH = 1280, 720
FLOOR = 430  # where the wall meets the floor


class Picture:
    def __init__(self):
        self.px = bytearray(WIDE * HIGH * 3)

    def dot(self, x, y, colour):
        if 0 <= x < WIDE and 0 <= y < HIGH:
            at = (y * WIDE + x) * 3
            self.px[at:at + 3] = bytes(max(0, min(255, int(c))) for c in colour)

    def box(self, x, y, w, h, top, bottom=None):
        """A box, shaded from one colour at its top to another at its foot."""
        bottom = bottom or top
        for row in range(h):
            t = row / max(h - 1, 1)
            colour = bytes(int(a + (b - a) * t) for a, b in zip(top, bottom))
            for_row = colour * w
            at = ((y + row) * WIDE + x) * 3
            self.px[at:at + len(for_row)] = for_row

    def save(self, path):
        rows = b"".join(b"\0" + bytes(self.px[y * WIDE * 3:(y + 1) * WIDE * 3]) for y in range(HIGH))

        def chunk(kind, body):
            return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

        with open(path, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", WIDE, HIGH, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def panel(p, x, y, w, h, top, bottom):
    p.box(x, y, w, h, [c * .55 for c in top], [c * .45 for c in bottom])
    p.box(x + 3, y + 3, w - 6, h - 6, top, bottom)
    p.box(x + 3, y + 3, w - 6, 2, [min(255, c * 1.25) for c in top])


def wall(p):
    p.box(0, 0, WIDE, FLOOR, (38, 44, 56), (70, 78, 92))
    for i in range(8):
        panel(p, i * 160, 60, 160, 190, (62, 70, 86), (78, 87, 103))
        panel(p, i * 160, 250, 160, 170, (74, 82, 98), (92, 101, 116))
    p.box(0, 0, WIDE, 60, (26, 30, 40), (40, 46, 58))
    for i in range(4):  # the lamps of the ceiling
        p.box(90 + i * 320, 36, 140, 12, (255, 244, 214), (236, 214, 168))
    p.box(0, FLOOR - 10, WIDE, 10, (196, 92, 44), (150, 66, 32))


def window(p):
    """A wide window on the plain and the night over it."""
    panel(p, 500, 96, 330, 190, (120, 130, 146), (88, 97, 112))
    p.box(516, 112, 298, 110, (10, 12, 28), (48, 40, 70))
    number = 77
    for _ in range(90):
        number = (number * 1103515245 + 12345) % (1 << 31)
        light = 120 + number // 7 % 130
        p.dot(516 + number // 64 % 298, 112 + number // 65536 % 100, (light, light, light))
    for x in range(298):
        hill = 200 + abs((x * 3) % 190 - 95) // 7 + abs((x + 40) % 120 - 60) // 9
        for y in range(hill, 270):
            shade = 1 - (y - hill) / 150
            p.dot(516 + x, y, (150 * shade, 92 * shade, 70 * shade))
    p.box(661, 112, 8, 158, (104, 113, 129), (84, 93, 108))


def door(p):
    """The door to the airlock."""
    panel(p, 80, 150, 190, FLOOR - 150, (108, 117, 133), (82, 91, 107))
    for side in (0, 1):
        panel(p, 98 + side * 77, 172, 77, FLOOR - 172, (150, 158, 170), (112, 121, 136))
        for i in range(5):
            p.box(108 + side * 77, 352 + i * 12, 57, 6, (214, 168, 52) if i % 2 == 0 else (44, 44, 48))
    p.box(160, 158, 30, 6, (96, 226, 128))


def floor(p):
    middle = WIDE / 2
    for y in range(FLOOR, HIGH):
        t = (y - FLOOR) / (HIGH - FLOOR)
        base = (74 + 34 * t, 80 + 36 * t, 92 + 38 * t)
        size = 150 * (.55 + .75 * t)  # how wide a plate of the floor is there
        # (The seams across lie closer together the farther off they are.)
        row = 6 * t / (.45 + .55 * t)
        seam = row % 1 < .05 + .05 * (1 - t)
        for x in range(WIDE):
            along = (x - middle) / size
            dark = seam or abs(along - round(along)) < .012
            shine = 1 + .10 * (1 - abs(x - middle) / middle)
            p.dot(x, y, [c * shine * (.72 if dark else 1) for c in base])


def main():
    p = Picture()
    wall(p)
    window(p)
    door(p)
    floor(p)
    p.save(os.path.join(HERE, "..", "pictures", "hangar.png"))
    print("wrote pictures/hangar.png")


if __name__ == "__main__":
    main()
