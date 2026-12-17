"""Draws the pack's drawn pictures with the Python standard library alone: every picture that is not one of
the eight painted ones (those are made by tools/pictures.py).

    python3 tools/art.py [<out folder: the pack's directory>]

    pictures/frame.png         the backdrop of the menus' pages, Settings and the file dialog
    pictures/trade_back.png    the trading page's backdrop: a night gradient, stars and the panels' frames
    pictures/trade_sheet.png   the trading page's pieces: the six goods' icons, the buttons, the marker, the bar
    pictures/talk_buttons.png  the conversation's buttons (the choices, the two right-hand buttons, the scrolls)
    pictures/ending.png        the planet that rises at the ending (the ending fades its ramp, entries 64 to 95)
    scenes/2d/quayfolk.png     Pell's four frames: the speaker of the first people's talk
    scenes/2d/wickers.png      Ila's four frames: the speaker of the second people's talk

All use the pack's one palette (tools/palette.py): the drawn parts take only its fixed entries (216 to 255
and the planet's 64 to 95), and so every picture of the pack shows the same colours. Nothing here is random:
the stars of the backdrop come from a fixed formula. The same files come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio

HERE = os.path.dirname(os.path.abspath(__file__))
E = palette.ENTRY


class Canvas:
    """A picture of palette indices; 0 is clear."""

    def __init__(self, width, height, fill=0):
        self.width, self.height = width, height
        self.rows = [[fill] * width for _ in range(height)]

    def dot(self, x, y, c):
        if 0 <= x < self.width and 0 <= y < self.height:
            self.rows[y][x] = c

    def rect(self, x, y, w, h, c):
        for yy in range(max(0, y), min(self.height, y + h)):
            row = self.rows[yy]
            for xx in range(max(0, x), min(self.width, x + w)):
                row[xx] = c

    def frame(self, x, y, w, h, c, thick=1):
        self.rect(x, y, w, thick, c)
        self.rect(x, y + h - thick, w, thick, c)
        self.rect(x, y, thick, h, c)
        self.rect(x + w - thick, y, thick, h, c)

    def ellipse(self, cx, cy, rx, ry, c, shade=None):
        """A filled ellipse; `shade(dx, dy)` may give another colour for a pixel (dx, dy in -1..1)."""
        for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
                dx, dy = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                if dx * dx + dy * dy <= 1.0:
                    self.dot(x, y, shade(dx, dy) if shade else c)

    def polygon(self, points, c):
        low = int(min(p[1] for p in points))
        high = int(max(p[1] for p in points))
        for y in range(low, high + 1):
            cuts = []
            for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1]):
                if (y0 <= y + 0.5 < y1) or (y1 <= y + 0.5 < y0):
                    cuts.append(x0 + (y + 0.5 - y0) * (x1 - x0) / (y1 - y0))
            cuts.sort()
            for a, b in zip(cuts[::2], cuts[1::2]):
                for x in range(int(round(a)), int(round(b))):
                    self.dot(x, y, c)

    def line(self, x0, y0, x1, y1, c, thick=1):
        steps = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(steps + 1):
            x = x0 + (x1 - x0) * i / steps
            y = y0 + (y1 - y0) * i / steps
            self.rect(int(round(x - (thick - 1) / 2)), int(round(y - (thick - 1) / 2)), thick, thick, c)

    def paste(self, other, x, y):
        for yy, row in enumerate(other.rows):
            for xx, v in enumerate(row):
                if v:
                    self.dot(x + xx, y + yy, v)

    def save(self, path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        pngio.write_indexed(path, self.width, self.height, self.rows, palette.table())
        print(os.path.relpath(path), self.width, "x", self.height, os.path.getsize(path), "bytes")


def panel(c, x, y, w, h, ground, edge, inner=None):
    c.rect(x, y, w, h, ground)
    c.frame(x, y, w, h, edge)
    if inner is not None:
        c.frame(x + 2, y + 2, w - 4, h - 4, inner)


# ------------------------------------------------------------------------------- the window pages' backdrop

def frame_back():
    c = Canvas(640, 360)
    for y in range(360):
        c.rect(0, y, 640, 1, E[("ink", "navy_1", "navy_1", "navy_2")[min(3, y * 4 // 360)]])
    for i in range(60):
        c.dot((i * 173 + 29) % 640, (i * 89 + 7) % 360, E["edge_dim"] if i % 3 else E["white"])
    panel(c, 110, 44, 420, 272, E["ink"], E["edge"], E["navy_3"])
    c.save(os.path.join(OUT, "pictures/frame.png"))


# ---------------------------------------------------------------------------------------------- trade page

def trade_back():
    c = Canvas(640, 360)
    # a night sky in four bands, the edges between them dithered with a 4 x 4 pattern; from y 270 the
    # ground is the one colour navy_2, which the layout's `panel` clears buttons to
    shades = ["ink", "navy_1", "navy_1", "navy_2"]
    bayer = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
    for y in range(360):
        for x in range(640):
            if y >= 270:
                shade = 3
            else:
                position = y / 90.0
                shade = int(position) + (1 if (position - int(position)) * 16 > bayer[y % 4][x % 4] else 0)
            c.dot(x, y, E[shades[min(3, shade)]])
    # stars: a fixed formula, so the same picture comes out each time
    for i in range(70):
        x, y = (i * 211 + 37) % 640, (i * 97 + 11) % 360
        c.dot(x, y, E["edge_dim"] if i % 3 else E["white"])
    panel(c, 26, 63, 186, 206, E["navy_1"], E["edge_dim"])        # the player's list
    panel(c, 429, 63, 186, 206, E["navy_1"], E["edge_dim"])       # the other people's list
    panel(c, 215, 60, 210, 200, E["navy_1"], E["edge_dim"], E["navy_3"])   # the table
    panel(c, 20, 10, 600, 32, E["navy_1"], E["edge"])             # the title's bar
    c.rect(20, 290, 600, 2, E["amber_dark"])
    panel(c, 80, 330, 480, 24, E["navy_1"], E["edge_dim"])        # the caption's bar
    c.save(os.path.join(OUT, "pictures/trade_back.png"))


def icon_fuel(c, x, y):
    c.rect(x + 7, y + 8, 18, 20, E["red"])
    c.frame(x + 7, y + 8, 18, 20, E["red_dark"])
    c.rect(x + 18, y + 4, 8, 5, E["red_dark"])
    c.rect(x + 20, y + 2, 4, 3, E["grey_3"])
    c.rect(x + 10, y + 16, 12, 3, E["amber_light"])
    c.ellipse(x + 16, y + 22, 3, 3, E["amber"])


def icon_oil(c, x, y):
    c.rect(x + 12, y + 3, 8, 5, E["cloth_dark"])
    c.rect(x + 13, y + 8, 6, 5, E["teal"])
    c.polygon([(x + 13, y + 12), (x + 19, y + 12), (x + 26, y + 20), (x + 26, y + 28), (x + 6, y + 28),
               (x + 6, y + 20)], E["teal"])
    c.polygon([(x + 8, y + 20), (x + 24, y + 20), (x + 24, y + 27), (x + 8, y + 27)], E["amber"])
    c.rect(x + 10, y + 21, 3, 5, E["amber_light"])


def icon_glass(c, x, y):
    c.polygon([(x + 7, y + 5), (x + 25, y + 5), (x + 21, y + 17), (x + 11, y + 17)], E["teal"])
    c.polygon([(x + 9, y + 7), (x + 23, y + 7), (x + 20, y + 15), (x + 12, y + 15)], E["teal_dark"])
    c.rect(x + 15, y + 17, 2, 8, E["teal"])
    c.rect(x + 9, y + 25, 14, 3, E["teal"])
    c.line(x + 10, y + 7, x + 12, y + 13, E["white"])


def icon_wire(c, x, y):
    c.ellipse(x + 16, y + 16, 12, 12, E["cloth_dark"])
    c.ellipse(x + 16, y + 16, 10, 10, E["cloth"])
    c.ellipse(x + 16, y + 16, 7, 7, E["cloth_dark"])
    c.ellipse(x + 16, y + 16, 5, 5, E["cloth"])
    c.ellipse(x + 16, y + 16, 2, 2, E["ink"])
    c.line(x + 20, y + 24, x + 29, y + 28, E["cloth"], 2)


def icon_tea(c, x, y):
    for k, tone in enumerate(("green_dark", "green", "green_dark")):
        c.ellipse(x + 10 + k * 6, y + 14, 6, 10, E[tone])
    c.line(x + 16, y + 10, x + 16, y + 28, E["green_dark"])
    c.rect(x + 6, y + 24, 20, 5, E["cloth_dark"])
    c.rect(x + 6, y + 24, 20, 1, E["cloth"])


def icon_cloth(c, x, y):
    for k, tone in enumerate(("violet_dark", "violet", "violet_dark")):
        c.rect(x + 5, y + 6 + k * 8, 22, 7, E[tone])
        c.ellipse(x + 27, y + 9.5 + k * 8, 3, 3.5, E["violet"])
    c.line(x + 8, y + 9, x + 24, y + 9, E["white"])


def trade_sheet():
    c = Canvas(232, 250)
    for i, icon in enumerate((icon_fuel, icon_oil, icon_glass, icon_wire, icon_tea, icon_cloth)):
        icon(c, i * 32, 0)
    # three buttons of 64 x 24: resting, marked and the blinking mark's other colour
    for i, (ground, edge) in enumerate((("button", "edge_dim"), ("button_lit", "gold"), ("navy_5", "amber"))):
        x = i * 64
        panel(c, x, 40, 64, 24, E[ground], E[edge])
        c.rect(x + 2, 42, 60, 1, E["edge"] if i == 0 else E["white"])
    # the value marker: a small arrow pointing down
    c.polygon([(200, 40), (208, 40), (204, 53)], E["amber"])
    c.rect(203, 40, 2, 4, E["amber_light"])
    # the scroll bar, filled from its top as far as the list is seen
    c.rect(216, 40, 5, 204, E["edge"])
    c.save(os.path.join(OUT, "pictures/trade_sheet.png"))


# -------------------------------------------------------------------------------------- conversation buttons

def talk_buttons():
    c = Canvas(560, 116)
    for y, ground, edge in ((0, "button", "edge_dim"), (28, "button_lit", "gold")):
        panel(c, 0, y, 560, 28, E[ground], E[edge])
    for x, ground, edge, y in ((0, "button", "edge_dim", 56), (270, "button_lit", "gold", 56)):
        panel(c, x, y, 270, 28, E[ground], E[edge])
    # scroll buttons: up, down, then their lit forms; the arrow is drawn in entry grey_2, which the
    # layout recolours while there are words that way
    for i, (ground, edge) in enumerate((("button", "edge_dim"), ("button", "edge_dim"),
                                        ("button_lit", "gold"), ("button_lit", "gold"))):
        x = i * 28
        panel(c, x, 84, 28, 32, E[ground], E[edge])
        if i % 2 == 0:
            c.polygon([(x + 14, 92), (x + 22, 104), (x + 6, 104)], E["grey_2"])
        else:
            c.polygon([(x + 6, 94), (x + 22, 94), (x + 14, 106)], E["grey_2"])
    c.save(os.path.join(OUT, "pictures/talk_buttons.png"))


# -------------------------------------------------------------------------------------------- the ending

def planet():
    size = 220
    c = Canvas(size, size)
    centre, radius = size / 2, size / 2 - 3
    top, count = palette.PLANET_FIRST, palette.PLANET_LAST - palette.PLANET_FIRST

    def shade(dx, dy):
        nz = math.sqrt(max(0.0, 1.0 - dx * dx - dy * dy))
        light = max(0.0, -0.55 * dx - 0.5 * dy + 0.7 * nz)
        band = 0.5 + 0.5 * math.sin(dy * 9.0 + math.sin(dx * 3.0) * 1.4)
        v = 0.10 + 0.9 * light * (0.62 + 0.38 * band)
        return top + max(0, min(count, int(round(v * count))))

    c.ellipse(centre, centre, radius, radius, 0, shade)
    c.save(os.path.join(OUT, "pictures/ending.png"))


# ---------------------------------------------------------------------------------------------- speakers

FRAME_W, FRAME_H = 96, 150


def pell(mouth, blink):
    c = Canvas(FRAME_W, FRAME_H)
    c.polygon([(8, 150), (14, 96), (30, 84), (66, 84), (82, 96), (88, 150)], E["cloth"])       # coat
    c.polygon([(30, 84), (66, 84), (58, 100), (38, 100)], E["navy_4"])                          # collar
    c.rect(28, 100, 40, 50, E["amber_dark"])                                                    # apron
    c.rect(30, 102, 36, 3, E["amber"])
    c.rect(41, 76, 14, 12, E["skin_dark"])                                                      # neck
    c.ellipse(48, 56, 24, 28, 0, lambda dx, dy: E["skin"] if (dx * 0.7 + dy * 0.5) < 0.55 else E["skin_dark"])
    c.ellipse(24, 58, 4, 7, E["skin_dark"])                                                     # ears
    c.ellipse(72, 58, 4, 7, E["skin_dark"])
    c.polygon([(22, 40), (74, 40), (70, 24), (52, 16), (44, 16), (26, 24)], E["navy_3"])        # cap
    c.rect(18, 38, 60, 6, E["navy_4"])
    eye = E["white"]
    for ex in (38, 58):
        if blink:
            c.rect(ex - 5, 54, 10, 2, E["ink"])
        else:
            c.ellipse(ex, 54, 6, 4, eye)
            c.ellipse(ex + 1, 54, 2.5, 3, E["ink"])
    c.line(32, 47, 44, 49, E["ink"], 2)                                                         # brows
    c.line(52, 49, 64, 47, E["ink"], 2)
    c.polygon([(32, 70), (48, 66), (64, 70), (60, 74), (48, 72), (36, 74)], E["cloth_dark"])    # moustache
    if mouth == 0:
        c.line(40, 78, 56, 78, E["red_dark"], 2)
    elif mouth == 1:
        c.ellipse(48, 79, 7, 3, E["red_dark"])
    else:
        c.ellipse(48, 80, 8, 6, E["red_dark"])
        c.rect(42, 76, 12, 2, E["white"])
    return c


def ila(mouth, blink):
    c = Canvas(FRAME_W, FRAME_H)
    c.polygon([(4, 150), (16, 88), (34, 70), (62, 70), (80, 88), (92, 150)], E["violet_dark"])  # cloak
    c.polygon([(30, 80), (66, 80), (74, 150), (22, 150)], E["violet"])
    c.line(48, 82, 48, 150, E["violet_dark"], 2)
    c.ellipse(48, 52, 30, 36, E["violet_dark"])                                                 # hood
    c.ellipse(48, 56, 20, 26, E["skin_dark"])
    c.ellipse(46, 54, 18, 24, E["skin"], lambda dx, dy: E["skin"] if dx < 0.3 else E["skin_dark"])
    for ex in (40, 56):
        if blink:
            c.rect(ex - 4, 52, 8, 2, E["ink"])
        else:
            c.ellipse(ex, 52, 5, 4, E["amber_light"])
            c.ellipse(ex, 52, 2, 3, E["ink"])
    c.line(46, 58, 50, 64, E["skin_dark"], 1)                                                   # nose
    if mouth == 0:
        c.line(42, 72, 54, 72, E["red_dark"], 1)
    elif mouth == 1:
        c.ellipse(48, 72, 5, 2, E["red_dark"])
    else:
        c.ellipse(48, 73, 6, 4, E["red_dark"])
    c.line(76, 98, 76, 114, E["grey_3"], 2)                                                     # the lamp
    c.ellipse(76, 124, 11, 13, E["amber_dark"])
    c.ellipse(76, 124, 8, 10, E["amber"])
    c.ellipse(76, 123, 4, 5, E["amber_light"])
    return c


def speaker(draw, name):
    sheet = Canvas(FRAME_W * 4, FRAME_H)
    for i, (mouth, blink) in enumerate(((0, False), (1, False), (2, False), (0, True))):
        sheet.paste(draw(mouth, blink), i * FRAME_W, 0)
    sheet.save(os.path.join(OUT, "scenes/2d/" + name + ".png"))


def main(argv):
    global OUT
    OUT = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.abspath(os.path.join(HERE, ".."))
    frame_back()
    trade_back()
    trade_sheet()
    talk_buttons()
    planet()
    speaker(pell, "quayfolk")
    speaker(ila, "wickers")
    return 0


OUT = None

if __name__ == "__main__":
    sys.exit(main(sys.argv))
