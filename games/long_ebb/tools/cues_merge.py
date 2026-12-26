"""Writes cues.json: tools/cues.fragment.json with the names the program asks for.

    python3 tools/cues_merge.py            # writes cues.json
    python3 tools/cues_merge.py --check    # exits 1 if cues.json is not what this would write

The sound notes (audio.md) named the effects for what they are. The program's screens ask for a sound
by the name in `games/common/audio/cue_names.h`, and the code that plays an effect by number looks the
number up in the game's `numbers`, so this script gives each sound the program's name and writes the
program's numbers. The mapping is RENAMES and NUMBERS below, and is printed in README.md. Standard
library only.
"""

import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# The fragment's name -> the names the program asks for (one or more). A name that is not here is
# kept as it is: it is the game's own (the program has no name for a hail, a menu step or a deal).
RENAMES = {
    "effect.fight.lance": ["effect.cockpit.main_gun"],
    "effect.fight.explosion": ["effect.cockpit.explosion"],
    "music.ending.won": ["music.ending.outcome_1", "music.ending.outcome_2", "music.ending.outcome_3"],
}

# The sound numbers the program's fights and screens send, and the name each plays here. Only the
# sounds the game has are given (the game's other `effect.fight.*` and `effect.trade.*` sounds are asked
# for by name). Every number names a cue. In this game's fights the numbers 10 and 15 are sent only by
# two hulls bumping (`bump_sound` and `heavy_sound` of rules/fight_world.json), so they play the bump
# and the heavy bump; a shot that lands on the tug is asked for by name (`effect.cockpit.hit`). The
# number 3 is a bolt leaving a barrel: a craft's blasters (the hornet's), and the turret's.
NUMBERS = {
    "3": "effect.fight.blaster",
    "5": "effect.cockpit.launch",
    "6": "effect.cockpit.main_gun",
    "9": "effect.cockpit.explosion",
    "10": "effect.fight.bump",
    "15": "effect.fight.bump_heavy",
    # A talk plays its people's tune by number, and the silence by number when it is left (the program
    # takes the tune from the species' `talk_tune` in species.json, 240 and the species' number, and
    # the silence from the effect number of `control.silence`'s driver source): numbers no fight sends.
    "240": "control.silence",
    "242": "music.talk.vellid",
    "243": "music.talk.orrow",
    "244": "music.talk.sesh",
    "245": "music.talk.warden",
}

# Cues the program asks for that the fragment has no sound for under that name: the blow on the tug is
# heard both as a hit and as a part lost (the second is the fragment's own `system_damaged`).
EXTRA = {
    "effect.cockpit.hit": {"priority": 4, "volume": 0.6, "sources": [{"recording": "audio/hit_taken.wav"}]},
    # The end of a talk (and of the ending, and of the ship viewer): the tune fades out over a second,
    # on the MT-32 as from a recording or MIDI file. The driver source plays nothing in this game (it has
    # no original driver); it is there for its number, by which a talk asks for the silence.
    "control.silence": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 240}]},
}


def merged():
    with open(os.path.join(HERE, "cues.fragment.json"), encoding="utf-8") as f:
        fragment = json.load(f)
    cues = {}
    for name, cue in fragment["cues"].items():
        for new in RENAMES.get(name, [name]):
            if new in cues:
                raise SystemExit("two cues named " + new)
            cues[new] = cue
    for name, cue in EXTRA.items():
        if name in cues:
            raise SystemExit("two cues named " + name)
        cues[name] = cue
    for number, name in NUMBERS.items():
        if name not in cues:
            raise SystemExit("number %s names %s, which is no cue" % (number, name))
    return {"soundfont": fragment["soundfont"], "cues": cues, "numbers": NUMBERS, "places": fragment["places"]}


def text():
    out = merged()
    lines = ["{", '  "soundfont": %s,' % json.dumps(out["soundfont"]), '  "cues": {']
    items = list(out["cues"].items())
    for i, (name, cue) in enumerate(items):
        lines.append("    %s: %s%s" % (json.dumps(name), json.dumps(cue), "," if i + 1 < len(items) else ""))
    lines += ["  },", '  "numbers": {']
    numbers = list(out["numbers"].items())
    for i, (number, name) in enumerate(numbers):
        lines.append("    %s: %s%s" % (json.dumps(number), json.dumps(name), "," if i + 1 < len(numbers) else ""))
    lines += ["  },", '  "places": {']
    places = list(out["places"].items())
    for i, (screen, name) in enumerate(places):
        lines.append("    %s: %s%s" % (json.dumps(screen), json.dumps(name), "," if i + 1 < len(places) else ""))
    lines += ["  }", "}", ""]
    return "\n".join(lines)


def main():
    path = os.path.join(ROOT, "cues.json")
    want = text()
    if "--check" in sys.argv:
        with open(path, encoding="utf-8") as f:
            if f.read() != want:
                print("cues.json is not what cues_merge.py writes")
                sys.exit(1)
        print("cues.json is as written")
        return
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(want)
    print("wrote cues.json,", len(merged()["cues"]), "cues")


if __name__ == "__main__":
    main()
