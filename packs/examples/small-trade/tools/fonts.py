"""Draws the pack's fonts (fonts/*.json and the atlases they name) from the DejaVu typefaces.

    python3 tools/fonts.py [<folder holding DejaVuSans.ttf, DejaVuSans-Bold.ttf and DejaVuSerif.ttf>] [<out>]

Needs Pillow (the one tool of this pack that is not the Python standard library alone: the glyphs are
drawn from a TrueType font). The typefaces are DejaVu Sans and DejaVu Serif (see fonts/LICENSE-DejaVu.txt);
the folder defaults to /usr/share/fonts/truetype/dejavu.

Each atlas is 95 cells of the printable ASCII characters from the space, 16 across. Every pixel is how much
of it is ink, 0 to 16, which the game blends at the edges of a letter ("soft": 1). A font is drawn twice as
fine as the page's unit ("detail": 2: its measures are in its own pixels), so the screens, laid out in 640 x
360 units and drawn two pixels to a unit, show it at one font pixel to a pixel.

    body.json     two fonts, the messages' and the game's words (the trade page and the menus use the second)
    talk.json     one face for each of the two peoples the player talks to
    closing.json  the ending's words, and its title
"""
import json
import os
import sys

sys.dont_write_bytecode = True

from PIL import Image, ImageDraw, ImageFont

import pngio

HERE = os.path.dirname(os.path.abspath(__file__))
FIRST, COUNT, COLUMNS = 32, 95, 16

# name: [(atlas, typeface, size in font pixels)]
FONTS = {
    "body": [("body_small", "DejaVuSans.ttf", 18), ("body_large", "DejaVuSans.ttf", 20)],
    "talk": [("talk_quayfolk", "DejaVuSans.ttf", 22), ("talk_wickers", "DejaVuSerif.ttf", 22)],
    "closing": [("closing_text", "DejaVuSans.ttf", 24), ("closing_title", "DejaVuSans-Bold.ttf", 40)],
}


def draw(folder, typeface, size, path):
    font = ImageFont.truetype(os.path.join(folder, typeface), size)
    ascent, descent = font.getmetrics()
    widths = [int(round(font.getlength(chr(FIRST + g)))) + 2 for g in range(COUNT)]
    cell_w, cell_h = max(widths) + 2, ascent + descent + 2
    rows = (COUNT + COLUMNS - 1) // COLUMNS
    sheet = Image.new("L", (cell_w * COLUMNS, cell_h * rows), 0)
    pen = ImageDraw.Draw(sheet)
    for g in range(COUNT):
        pen.text(((g % COLUMNS) * cell_w + 1, (g // COLUMNS) * cell_h + 1), chr(FIRST + g), font=font,
                 fill=255)
    width, height = sheet.size
    data = sheet.load()
    ink = [[(data[x, y] * 16 + 127) // 255 for x in range(width)] for y in range(height)]
    ramp = [(i * 15, i * 15, i * 15) for i in range(17)]
    pngio.write_indexed(path, width, height, ink, ramp)
    return {"atlas": os.path.basename(path), "first_char": FIRST, "glyphs": COUNT, "cell_width": cell_w,
            "cell_height": cell_h, "height": cell_h, "descender": 0, "spacing": 0, "fixed_width": 0,
            "detail": 2, "soft": 1, "widths": widths}


def main(argv):
    folder = argv[1] if len(argv) > 1 else "/usr/share/fonts/truetype/dejavu"
    out = os.path.abspath(argv[2]) if len(argv) > 2 else os.path.abspath(os.path.join(HERE, "../fonts"))
    os.makedirs(out, exist_ok=True)
    for name, faces in FONTS.items():
        record = []
        for atlas, typeface, size in faces:
            record.append(draw(folder, typeface, size, os.path.join(out, atlas + ".png")))
        lines = ["[\n"]
        for i, face in enumerate(record):
            lines.append("  " + json.dumps(face) + (",\n" if i + 1 < len(record) else "\n"))
        lines.append("]\n")
        with open(os.path.join(out, name + ".json"), "w") as written:
            written.write("".join(lines))
        print(name + ".json", [(f["cell_width"], f["cell_height"]) for f in record])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
