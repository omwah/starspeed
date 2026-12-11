# Makes fonts/body.png: the 95 printable ASCII glyphs in 8x12 cells, 16 columns, drawn from a TrueType font at 10 pixels
# with no smoothing, so each glyph is a hard-edged 1-bit shape. Usage: make_font.py <font.ttf> <out.png> (needs Pillow).
# The font in the repository is DejaVu Sans Mono (see fonts/LICENSE-DejaVu.txt).
import sys

from PIL import Image, ImageDraw, ImageFont

cell_w, cell_h, cols, count, size = 8, 12, 16, 95, 10
rows = (count + cols - 1) // cols
font = ImageFont.truetype(sys.argv[1], size)
sheet = Image.new("P", (cell_w * cols, cell_h * rows), 0)
sheet.putpalette([0, 0, 0, 255, 255, 255] + [0] * 762)
pen = ImageDraw.Draw(sheet)
pen.fontmode = "1"
for g in range(count):
    # The baseline sits 9 pixels down the cell, leaving three rows for the tails of g, j, p, q and y: the font's
    # measures say height 11 (the rows drawn, down to the lowest tail) and descender 1.
    pen.text(((g % cols) * cell_w + 1, (g // cols) * cell_h + 9), chr(32 + g), font=font, fill=1, anchor="ls")
sheet.save(sys.argv[2], optimize=True)
