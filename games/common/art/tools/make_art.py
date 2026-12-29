#!/usr/bin/env python3
"""Makes the program's built-in pictures (goods, planets, marks) and their ledger, ASSETS.toml.

    python3 -I games/common/art/tools/make_art.py <folder of Kenney's All-in-1 assets> [--blender <program>]

The folder is the one that holds "2D assets", "3D assets", "Icons" and "UI assets". Needs Pillow and Blender. The
goods are rendered from 3D models (render_goods.py); the planets and the marks are Kenney's pictures made smaller.
Everything is of kits whose License.txt says CC0; the script stops if one does not.
"""
import argparse
import hashlib
import pathlib
import subprocess
import tempfile

from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
ART = HERE.parent
GOODS, PLANET, MARK = 96, 320, 64
KITS = ["2D assets/Planets", "3D assets/Factory Kit", "3D assets/Food Kit", "3D assets/Furniture Kit",
        "3D assets/Holiday Kit", "3D assets/Platformer Kit", "3D assets/Space Kit", "3D assets/Survival Kit",
        "Icons/Board Game Icons", "Icons/Game Icons", "UI assets/Fantasy UI Borders"]
BOARD, GAME = "Icons/Board Game Icons/PNG/Double (128px)/", "Icons/Game Icons/PNG/White/2x/"
MARKS = {"talk": BOARD + "pawns.png", "trade": BOARD + "pouch.png", "mine": GAME + "import.png",
         "ship": GAME + "zoom.png", "leave": GAME + "exitRight.png", "other": GAME + "star.png"}
BORDERS = "UI assets/Fantasy UI Borders/PNG/Double/"


def save(picture, name, colours=256):
    path = ART / name
    path.parent.mkdir(exist_ok=True)
    if colours:
        picture = picture.quantize(colours, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    picture.save(path, optimize=True)


def white(picture):
    """The shape alone: the program gives a mark its colour."""
    made = Image.new("RGBA", picture.size, (255, 255, 255, 0))
    made.putalpha(picture.convert("RGBA").getchannel("A"))
    return made


def mark(picture):
    shape = white(picture)
    shape = shape.crop(shape.getchannel("A").getbbox())
    shape.thumbnail((MARK - 4, MARK - 4), Image.Resampling.LANCZOS)
    made = Image.new("RGBA", (MARK, MARK), (255, 255, 255, 0))
    made.paste(shape, ((MARK - shape.width) // 2, (MARK - shape.height) // 2))
    return made


def fly_mark():
    """An arrowhead, drawn here."""
    big = Image.new("RGBA", (512, 512), (255, 255, 255, 0))
    ImageDraw.Draw(big).polygon([(256, 30), (450, 470), (256, 380), (62, 470)], fill=(255, 255, 255, 255))
    return mark(big)


def ledger():
    lines = ["# The program's built-in pictures, with what made each, its SHA-256 and its licence. Written by",
             "# tools/make_art.py. Everything is of kits by Kenney (kenney.nl), CC0; LICENSE lists them.", "",
             "[ledger]", "version = 1", 'allowed = ["CC0-1.0"]']
    # (The C++ beside the pictures is the program's own source, not art.)
    apart = {".cpp", ".h", ".pyc", ".toml"}
    for path in sorted(p for p in ART.rglob("*") if p.is_file() and p.suffix not in apart):
        name = path.relative_to(ART).as_posix()
        lines += ["", "[[file]]", f'path = "{name}"']
        if path.suffix == ".png":
            lines += ['generator = "tools/make_art.py"',
                      'command = "python3 -I games/common/art/tools/make_art.py <kits folder>"']
        else:
            lines += ['generator = "hand-written"']
        lines += [f'sha256 = "{hashlib.sha256(path.read_bytes()).hexdigest()}"', 'licence = "CC0-1.0"']
    (ART / "ASSETS.toml").write_text("\n".join(lines) + "\n")


def main():
    asked = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    asked.add_argument("kits", type=pathlib.Path)
    asked.add_argument("--blender", default="blender")
    asked = asked.parse_args()
    for kit in KITS:
        licence = asked.kits / kit / "License.txt"
        if "Creative Commons Zero" not in licence.read_text(errors="replace"):
            raise SystemExit(f"{licence} does not say Creative Commons Zero, so nothing of that kit may be used.")
    # (Beside the pictures: a Blender in a sandbox has a /tmp of its own.)
    with tempfile.TemporaryDirectory(dir=ART) as made:
        subprocess.run([asked.blender, "-b", "--factory-startup", "-P", HERE / "render_goods.py", "--", asked.kits, made],
                       check=True, stdout=subprocess.DEVNULL)
        rendered = 0
        for picture in sorted(pathlib.Path(made).glob("*.png")):
            rendered += 1
            save(Image.open(picture).resize((GOODS, GOODS), Image.Resampling.LANCZOS), f"goods/{picture.name}")
        if not rendered:
            raise SystemExit("Blender rendered no goods: run render_goods.py by hand to see what it says.")
    for n in range(10):
        planet = Image.open(asked.kits / f"2D assets/Planets/Planets/planet0{n}.png").convert("RGBA")
        save(planet.resize((PLANET, PLANET), Image.Resampling.LANCZOS), f"planets/{n}.png")
    for name, path in MARKS.items():
        save(mark(Image.open(asked.kits / path)), f"marks/{name}.png", 0)
    save(fly_mark(), "marks/fly.png", 0)
    save(white(Image.open(asked.kits / BORDERS / "Border/panel-border-005.png")), "marks/frame.png", 0)
    divider = white(Image.open(asked.kits / BORDERS / "Divider Fade/divider-fade-000.png"))
    divider = divider.crop(divider.getchannel("A").getbbox())
    save(divider, "marks/divider.png", 0)
    ledger()


if __name__ == "__main__":
    main()
