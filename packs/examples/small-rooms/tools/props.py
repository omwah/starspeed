"""Draws the things of Small Rooms' rooms that move or change, on the pack's palette, with the Python standard library
alone.

    python3 tools/props.py [<out folder: the pack's directory>]

    sprites/tide_clock.png, .json  the chandlery's tide clock: a hooded case 52 by 132, its dial (one hand, from LOW
                                   round to HIGH water) over a glass trunk with a pendulum. Tags: stopped (the hand at
                                   low water, the pendulum still), winding (the hand jumps as the key turns, twice
                                   through, then ends), running (the pendulum swings for ever) and chime (the pendulum
                                   and the bell's ring, three times, firing "chime" as each ring begins). The origin is
                                   the foot of the case; the point "head" over its hood, where its words stand
    sprites/key.png, .json         the winding key on its peg in the workshop: one frame, its origin the top of its
                                   ring (the peg); pointed at by its pixels
    sprites/fire.png, .json        the stove's fire: tags low and high, three frames each, for ever
    sprites/lantern.ase            the workshop's signal lantern on its stand, 64 by 150, of indexed colour; tags dark,
                                   red, green and white (two frames each, the flame flickering behind the shutter), a
                                   slice "origin" at the foot of the stand and a slice "head" over its cap. The game
                                   reads this file as it is

Entries 1 to 239 of the palette only; nothing here is random: the same files come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import aseio
import palette
from draw import Canvas
from figures import write_sprite

S = palette.shade
INK = 1


# ---- the tide clock -----------------------------------------------------------------------------------------------

CW, CH = 52, 132


def tide_clock(hand=0.0, swing=0, ring=False, key=None):
    """`hand` from 0 (low water) to 1 (high); `swing` -2 to 2, the pendulum; `key` the winding key's turn (0-3)."""
    c = Canvas(CW, CH)
    mid = CW // 2
    # The trunk, its glass, the pendulum behind it.
    c.rect(mid - 14, 52, 28, 74, S("wood", 6))
    c.rect(mid - 14, 52, 3, 74, S("wood", 9))
    c.rect(mid + 11, 52, 3, 74, S("wood", 3))
    c.rect(mid - 9, 60, 18, 56, S("wood", 2))
    bob_x = mid + swing * 3
    c.line(mid, 60, bob_x, 104, S("brass", 7))
    c.ellipse(bob_x, 106, 5, 5, S("brass", 11))
    c.ellipse(bob_x - 1, 105, 2, 2, S("brass", 15))
    for y in range(60, 116, 3):                                     # the glass's sheen
        c.dot(mid - 7 + (y - 60) // 8, y, S("glass", 12))
    c.rect(mid - 17, 122, 34, 6, S("wood", 8))                      # the plinth
    c.rect(mid - 17, 128, 34, 3, S("wood", 4))
    # The hood and its dial.
    c.polygon([(mid - 22, 10), (mid, 0), (mid + 22, 10)], S("wood", 9))
    c.rect(mid - 22, 10, 44, 44, S("wood", 7))
    c.rect(mid - 22, 10, 3, 44, S("wood", 10))
    c.rect(mid + 19, 10, 3, 44, S("wood", 3))
    c.ellipse(mid, 31, 17, 17, S("brass", 10))
    c.ellipse(mid, 31, 14, 14, S("rope", 14))
    for i in range(12):                                             # the hours of the tide
        a = math.pi * (0.75 + i / 6.0)
        c.dot(round(mid + 11 * math.cos(a)), round(31 + 11 * math.sin(a)), S("wood", 3))
    c.rect(mid - 4, 21, 9, 2, S("sea", 5))                          # HIGH, a wave at the top
    c.rect(mid - 4, 40, 9, 2, S("sea", 9))                          # LOW, at the bottom
    a = math.pi * (0.5 - hand)
    c.line(mid, 31, round(mid + 10 * math.cos(a)), round(31 + 10 * math.sin(a)), S("hair", 0))
    c.ellipse(mid, 31, 2, 2, S("brass", 6))
    if key is not None:                                             # the winding key in the dial
        k = [(4, 0), (3, 3), (0, 4), (-3, 3)][key]
        c.line(mid + 6, 36, mid + 6 + k[0], 36 + k[1], S("brass", 14), 2)
    if ring:                                                        # the bell's ring
        for side in (-1, 1):                                        # sparks of the ring beside the hood
            for i in range(3):
                c.line(mid + side * (13 + i * 3), 6 - i * 2 + 2, mid + side * (15 + i * 3), 3 - i * 2 + 2,
                       S("lamp", 15))
        c.ellipse(mid, 5, 4, 3, S("brass", 14))
    c.outline(INK)
    return c


def clock_sprite():
    frames, tags, events = [], {}, {}

    def run(name, made, ticks, **tag):
        first = len(frames)
        frames.extend(zip(made, ticks))
        tags[name] = dict({"from": first, "to": len(frames) - 1}, **tag)

    run("stopped", [tide_clock()], [70])
    run("winding", [tide_clock(0.0, 0, key=k) for k in range(4)], [9, 9, 9, 9], repeat=2)
    run("running", [tide_clock(0.35, s) for s in (-2, -1, 0, 1, 2, 1, 0, -1)], [6] * 8)
    run("chime", [tide_clock(0.35, s, ring=r) for s, r in ((-2, True), (0, False), (2, False), (0, False))],
        [12, 10, 12, 10], repeat=3)
    events["chime"] = {str(tags["chime"]["from"]): "chime"}
    return frames, tags, {"head": {"at": [CW // 2, 0]}}, CH - 2, events


# ---- the key and the fire -----------------------------------------------------------------------------------------

def key_sprite():
    c = Canvas(16, 34)
    c.ellipse(8, 7, 6, 6, S("brass", 11))
    c.ellipse(8, 7, 3, 3, 0)
    c.rect(7, 12, 3, 18, S("brass", 9))
    c.rect(7, 12, 1, 18, S("brass", 14))
    c.rect(10, 24, 4, 3, S("brass", 8))
    c.rect(10, 28, 3, 2, S("brass", 8))
    c.dot(5, 4, S("brass", 15))
    c.outline(INK)
    return [(c, 70)], {"idle": {"from": 0, "to": 0}}, {}, 1


def fire(size, step):
    c = Canvas(48, 32)
    for i, (x, h) in enumerate([(10, 10), (18, 16), (25, 20), (32, 14), (39, 9)]):
        h = int(h * size) + [0, 3, -2, 2, -1, 1][(i + step) % 6]
        for y in range(h):
            half = max(1, int(4 * (1 - y / max(1, h))))
            level = 15 - (y * 12) // max(1, h)
            c.rect(x - half + (step + y // 4) % 2, 29 - y, half * 2, 1, S("lamp", max(0, level)))
    c.rect(4, 28, 40, 4, S("stone", 2))                              # the grate's embers
    for x in range(6, 42, 4):
        c.rect(x + step % 2, 29, 2, 2, S("rust", 12))
    return c


def fire_sprite():
    frames = [(fire(0.6, s), 8) for s in range(3)] + [(fire(1.15, s), 6) for s in range(3)]
    return frames, {"low": {"from": 0, "to": 2}, "high": {"from": 3, "to": 5}}, {}, 31


# ---- the signal lantern, an Aseprite file -----------------------------------------------------------------------

LW, LH = 64, 150
SHUTTERS = {"dark": None, "red": "rust", "green": "glass", "white": "lamp"}


def lantern(shutter, flicker):
    c = Canvas(LW, LH)
    mid = LW // 2
    c.polygon([(mid - 2, 148), (mid - 22, 148), (mid - 3, 128)], S("stone", 4))   # the tripod's feet
    c.polygon([(mid + 2, 148), (mid + 22, 148), (mid + 3, 128)], S("stone", 3))
    c.rect(mid - 2, 60, 5, 88, S("stone", 5))
    c.rect(mid - 2, 60, 1, 88, S("stone", 9))
    c.rect(mid - 6, 92, 13, 3, S("brass", 8))                       # the crank
    c.line(mid + 6, 93, mid + 14, 100, S("brass", 9), 2)
    c.ellipse(mid + 15, 101, 2, 2, S("wood", 8))
    # The lamp's body: a drum with a lens, a cap with a vent, a ring to carry it.
    c.rect(mid - 20, 18, 40, 42, S("brass", 6))
    c.rect(mid - 20, 18, 4, 42, S("brass", 10))
    c.rect(mid + 16, 18, 4, 42, S("brass", 3))
    c.polygon([(mid - 22, 18), (mid + 22, 18), (mid + 12, 8), (mid - 12, 8)], S("brass", 9))
    c.rect(mid - 4, 2, 8, 6, S("brass", 7))
    c.ellipse(mid, 2, 5, 3, S("brass", 4))
    ramp = SHUTTERS[shutter]
    if ramp is None:
        c.ellipse(mid, 39, 14, 14, S("stone", 2))
        c.ellipse(mid - 4, 35, 4, 4, S("stone", 5))
    else:
        top = 15 if ramp == "lamp" else 13
        for r in range(14, 0, -1):
            level = top - (r * 6) // 14 - flicker
            c.ellipse(mid, 39, r, r, S(ramp, max(0, level)))
        c.ellipse(mid - 4, 35, 3, 3, S(ramp, 15))
    c.rect(mid - 20, 38, 2, 2, S("brass", 14))                      # rivets
    c.rect(mid + 18, 38, 2, 2, S("brass", 12))
    c.outline(INK)
    return c


def write_lantern(out):
    shown, ticks, tags = [], [], []
    for name in ("dark", "red", "green", "white"):
        first = len(shown)
        for flicker, t in ((0, 11), (1, 7)):
            shown.append(lantern(name, flicker if name != "dark" else 0))
            ticks.append(t)
        tags.append((name, first, len(shown) - 1, 0, 0))
    ms, total, made = [], 0, 0
    for t in ticks:
        total += t
        end = round(total * 1000 / 70)
        ms.append(end - made)
        made = end
    for canvas in shown:
        assert all(v < 240 for row in canvas.rows for v in row)
    slices = [("origin", [(0, LW // 2, LH - 2, 1, 1, None)]), ("head", [(0, LW // 2, 0, 1, 1, None)])]
    aseio.write_indexed(os.path.join(out, "sprites", "lantern.ase"), LW, LH,
                        [(m, c.rows) for m, c in zip(ms, shown)], palette.table(), tags=tags, slices=slices)
    print("wrote sprites/lantern.ase")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    os.makedirs(os.path.join(out, "sprites"), exist_ok=True)
    frames, tags, points, foot, events = clock_sprite()
    write_sprite(out, "tide_clock", frames, tags, points, foot, events)
    frames, tags, points, foot = key_sprite()
    write_sprite(out, "key", frames, tags, points, foot)
    frames, tags, points, foot = fire_sprite()
    write_sprite(out, "fire", frames, tags, points, foot, hit="box")
    write_lantern(out)


if __name__ == "__main__":
    main()
