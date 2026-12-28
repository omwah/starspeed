"""Makes the ship models' colours agree with the shared palette, and checks that they do.

    python3 tools/colours.py            # sets each colour of ships_colours.json to the palette entry nearest it
    python3 tools/colours.py --check    # exits 1 if a colour is not the entry it names, or no palette entry

The models are flat colours and the pictures are indexed on one palette (palette.py). A model shown over
a picture, or drawn beside the colours of a picture's own lamps and paint, should use colours the picture
can hold, so every colour of `ships_colours.json` is one of the palette's entries 1 to 224 (on a ramp its fleet may use), and the file
names the entry (`entries`). The nearest entry is the one nearest in Oklab. After a change, rebuild the
models (ships.py) and the ledger (models_ledger.py). Standard library only.
"""

import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, "ships_colours.json")
FIRST, LAST = 1, 224

# Which of the palette's ramps (palette.py) the colours of each fleet may be taken from, by the start of
# the colour's name, so that a colour keeps what it is for (the Vellid stay lilac, the Sesh teal, the
# Orrow iron and ember) and no two fleets' colours fall on one entry.
RAMPS = {
    "orrow_": ["orrow", "grey", "paint", "glow"],
    "sesh_": ["sesh", "ice", "glow", "grey"],
    "vellid_": ["vellid", "dust", "stop"],
    "human_": ["grey", "steel", "paint", "signal", "stop", "ice", "glow"],
    "bolt_": ["glow", "paint"],
    "tug_": ["paint", "steel", "signal", "ice", "glow", "go", "stop"],
}


def oklab(rgb):
    """sRGB 0 to 255 to Oklab."""
    lin = []
    for v in rgb:
        v = v / 255.0
        lin.append(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4)
    r, g, b = lin
    l = (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b) ** (1 / 3)
    m = (0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b) ** (1 / 3)
    s = (0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b) ** (1 / 3)
    return (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s)


def hexed(rgb):
    return "#%02x%02x%02x" % tuple(rgb)


def parsed(text):
    return tuple(int(text[i:i + 2], 16) for i in (1, 3, 5))


def load():
    with open(FILE, encoding="utf-8") as f:
        return json.load(f)


def palette():
    with open(os.path.join(HERE, "palette.json"), encoding="utf-8") as f:
        return json.load(f)["colours"]


def allowed(name):
    """The entries a colour of this name may take."""
    with open(os.path.join(HERE, "palette.json"), encoding="utf-8") as f:
        ramps = json.load(f)["ramps"]
    for start, names in RAMPS.items():
        if name.startswith(start):
            return sorted(i for ramp in names for i in range(ramps[ramp][0], ramps[ramp][0] + ramps[ramp][1]))
    raise SystemExit("%s: no ramps are named for it in RAMPS" % name)


def nearest(name, rgb, colours):
    here = oklab(rgb)
    return min(allowed(name), key=lambda i: (sum((a - b) ** 2 for a, b in zip(here, oklab(colours[i]))), i))


def check(data, colours):
    problems = []
    entries = data.get("entries", {})
    for name, value in data["colours"].items():
        entry = entries.get(name)
        if not isinstance(entry, int) or not FIRST <= entry <= LAST:
            problems.append("%s: names no palette entry" % name)
        elif hexed(colours[entry]) != value:
            problems.append("%s: is %s, palette entry %d is %s" % (name, value, entry, hexed(colours[entry])))
    for name, entry in entries.items():
        if name in data["colours"] and entry not in allowed(name):
            problems.append("%s: entry %s is not on a ramp its fleet may use" % (name, entry))
        if name not in data["colours"]:
            problems.append("%s: has an entry and no colour" % name)
    return problems


def main():
    data = load()
    colours = palette()
    if "--check" in sys.argv:
        problems = check(data, colours)
        for line in problems:
            print(line)
        print("the ship colours %s the palette" % ("do not agree with" if problems else "agree with"))
        sys.exit(1 if problems else 0)
    entries = {}
    for name, value in data["colours"].items():
        entry = nearest(name, parsed(value), colours)
        entries[name] = entry
        data["colours"][name] = hexed(colours[entry])
    data["entries"] = entries
    with open(FILE, "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n  \"note\": %s,\n  \"colours\": {\n" % json.dumps(data["note"]))
        names = list(data["colours"])
        for i, name in enumerate(names):
            f.write("    %s: %s%s\n" % (json.dumps(name), json.dumps(data["colours"][name]), "," if i + 1 < len(names) else ""))
        f.write("  },\n  \"entries\": {\n")
        for i, name in enumerate(names):
            f.write("    %s: %d%s\n" % (json.dumps(name), entries[name], "," if i + 1 < len(names) else ""))
        f.write("  }\n}\n")
    print("wrote ships_colours.json")


if __name__ == "__main__":
    main()
