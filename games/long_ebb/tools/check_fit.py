"""Checks that the game's long labels fit the places the screens give them, in the made fonts.

    check_fit.py <fonts dir>

Widths are measured as the game measures them: a font's own pixels divided by its detail are
units of the screen. Screens laid out in 960 x 540 take the body font's first size; those laid out
in 1920 x 1080 its second and the four talk faces. Fails if a label is wider than its place.
"""
import sys

sys.dont_write_bytecode = True

import font

CHOICES = ["What do we need?", "What can I pay with?", "How long?", "Fuel", "Cast off.", "Not yet.",
           "Ask the Vellid to take us in.", "Ask the Orrow to take us in.", "Ask the Sesh to take us in.",
           "Tell me of the Ebb.", "Tell me of the others.", "We need a tide chart.", "Ask at Lectern.", "The Orrow?",
           "The Sesh?", "Pay in instruments.", "Carry your archive out.", "I know where the Sesh herd.",
           "Give it, or we take it.", "A second chart.", "Shelter the ark.", "I spoke badly.",
           "I owe the forge nothing.", "I come to incur one.", "My ark is dying.", "Then I will go.",
           "We need a keel weld.", "What of the Sesh?", "Pay in guns.", "I will swear.", "The bounty is done.",
           "I swear.", "No.", "I will hunt them.", "Plating for your pardon.", "One ice.", "A part, then.",
           "I wager I reach the dark before you.", "Ula-of-the-Long-Fall sends me.", "We need a wake line.",
           "What of the Orrow?", "Pay in drive parts.", "Read this chart.", "I will run your gauntlet.",
           "Then we are even."]
ITEMS = ["Spin coil", "Thrust bell", "Lance emitter", "Lance lens", "Fore screen", "Aft screen", "Cell stack",
         "Star compass", "Range eye", "Gnat", "Hornet", "Maul", "Scoop pod", "Hail buoy", "Plating", "Berth chit",
         "Fuel", "Tide chart", "Keel weld", "Wake line", "Ballast ice"]
PLURALS = ["Spin coils", "Thrust bells", "Lance emitters", "Lance lenses", "Fore screens", "Aft screens",
           "Cell stacks", "Star compasses", "Range eyes", "Plating"]
NAMES = ["Vellid", "Orrow", "Sesh", "Warden", "Harbour", "Margin", "Lectern", "Anvil", "Slag", "Shepherd", "Lowwater",
         "Patient Hand", "Marrow", "Fair wind", "Cast off", "Wintering", "The Long Ebb"]
ZONES = ["DRIVE", "LANCE", "SCREENS", "POWER", "EYES"]
BUTTONS = ["Trade", "Leave", "Offer", "Take", "Deal", "Clear", "Values"]
MESSAGES = ["Hail buoy launched", "No reply to the hail buoy", "Toll or tumble.", "State your debt.",
            "Lance emitter knocked out", "The Sesh demand a Thrust bell", "Fuel required: 80", "Fuel on board: 360"]
PROMPTS = ["Save game", "Load game", "Name of the saved game:", "No saved games", "That file exists. Replace it? (Y/N)",
           "The file could not be read", "The file could not be written", "Page up and page down for more",
           "New game", "Settings", "Quit", "Return to the game", "End the game? (Y/N)"]
PROSE = "Seven suns sit in a fold of dust called the Shoal. Every nine centuries a tide of cold dust crosses it."


def main():
    d = sys.argv[1]
    small, large = font.Font(d, "body", 0), font.Font(d, "body", 1)
    talk = [font.Font(d, "talk", i) for i in range(4)]
    bad = []

    def check(what, f, texts, room, k):
        """room in units of a 960 x 540 screen; k = the screen's pixels to such a unit."""
        worst = max(texts, key=f.width)
        got = f.units(worst)
        ok = got <= room * k
        print("%-34s widest %4d of %4d  %s  %r" % (what, got, room * k, "ok " if ok else "BAD", worst))
        if not ok:
            bad.append(what)

    # screens in 960 x 540 (first size of body, a unit is two of its pixels)
    check("cockpit message bar", small, MESSAGES, 600, 1)
    check("file dialog and menu lines", small, PROMPTS, 560, 1)
    check("system page lines", small, NAMES + ["Deposits: Ballast ice (mined)"], 420, 1)
    check("chart bar", small, NAMES, 600, 1)
    # screens in 1920 x 1080 (second size of body: a unit is one pixel, and a 960-unit is two)
    check("talk choice (300 less 8 a side)", large, CHOICES, 284, 2)
    check("talk right-hand button", large, BUTTONS[:2], 136, 2)
    check("trade list row, count and name", large, ["%2d %s" % (12, n) for n in ITEMS], 252, 2)
    check("trade table row", large, ["%2d %s" % (2, n) for n in ITEMS], 140, 2)
    check("trade button", large, BUTTONS, 92, 2)
    check("trade title and caption", large, NAMES + ITEMS, 400, 2)
    check("engine room zone name", large, ZONES, 850, 2)
    check("engine room listing line", large, ["%d ... %s" % (6, n) for n in PLURALS], 540, 2)
    for i, f in enumerate(talk):
        check("speaker's name, talk face %d" % i, f, NAMES, 508, 2)
        check("ending title, talk face %d" % i, f, ["THE LONG EBB", "Fair wind", "Wintering"], 300, 2)
        per_line = 1016 // max(1, f.width(PROSE) // len(PROSE))
        lines = (264 // f.line) + 1
        print("%-34s about %d letters a line, %d lines of %d pixels in the window" % ("prose, talk face %d" % i, per_line, lines, f.line))
        if per_line < 40 or lines < 5:
            bad.append("prose, talk face %d" % i)
    if bad:
        print("DO NOT FIT:", ", ".join(bad))
        sys.exit(1)
    print("every label fits")


if __name__ == "__main__":
    main()
