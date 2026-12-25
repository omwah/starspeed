"""The mouth's shapes for a line of words: letters in, one shape for each tick (70 a second) out.

    python3 mouth_track.py "Good, you made it up from the airlock."

A letter takes 4 ticks, as the talk page counts. Each group of letters asks for a shape at its middle; between two
such places the jaw moves evenly eased; each tick shows the rendered shape nearest to where the jaw is. The jaw
shuts on m, b and p, at commas and at full stops, and a shape stays for two ticks at least."""
import math
import sys

PER_LETTER, COMMA, STOP = 4, 8, 8      # ticks: a letter's; the rest at a comma; the closing after the last letter
# The rendered shapes: how far the jaw is open, how far the mouth is narrowed (frames.py's poses).
SHAPES = {"s0": (0, 0), "s1": (.12, 0), "s2": (.27, 0), "s3": (.44, 0), "s4": (.62, 0), "s5": (.81, 0), "s6": (1, 0),
          "n1": (.16, .55), "n2": (.58, 1), "n3": (.44, .5)}
NARROW = (.58, 1)
GROUPS = {"oo": NARROW, "ou": NARROW, "ow": NARROW, "ew": NARROW, "w": (.16, .55), "wh": (.16, .55), "qu": (.2, .55),
          "ai": (.85, 0), "ay": (.85, 0), "ea": (.55, 0), "ee": (.42, 0), "ie": (.42, 0), "ei": (.6, 0), "oa": (.8, 0),
          "au": (.8, 0), "oi": (.7, .2), "a": (1, 0), "o": (.85, 0), "e": (.66, 0), "i": (.58, 0), "u": (.62, 0),
          "y": (.27, 0), "th": (.14, 0), "sh": (.16, .3), "ch": (.16, .3), "ck": (.2, 0), "m": (0, 0), "b": (0, 0),
          "p": (0, 0), "f": (.06, 0), "v": (.06, 0), "l": (.3, 0), "r": (.27, .1)}
OTHER = (.18, 0)
SMALL = {"a", "an", "the", "it", "is", "of", "to", "in", "at", "and", "or", "from", "for", "you", "her", "as", "we", "do"}
VOWELS = "aeiouy"


def units(word):
    """The word's groups of letters: (letters, shape)."""
    w, out, k = word.lower(), [], 0
    letters = "".join(c for c in w if c.isalpha())
    while k < len(letters):
        two, one = letters[k:k + 2], letters[k]
        silent = one == "e" and k == len(letters) - 1 and k >= 2 and any(c in VOWELS for c in letters[:k])
        if silent and out:                       # (a last e is not said: the letter before it holds)
            out[-1] = (out[-1][0] + "e", out[-1][1])
            k += 1
            continue
        g = two if len(two) == 2 and two in GROUPS else one
        o, n = GROUPS.get(g, OTHER)
        if letters in SMALL and g[0] in VOWELS and n < 1:
            o *= .85
        out.append((g, (o, n)))
        k += len(g)
    return out


def keys(line):
    """The places the jaw is asked to be at, [(tick, open, narrow)], and [(first tick, last tick)] of each word."""
    t, out, words = 0, [(0, 0, 0)], []
    for word in line.split():
        first = t
        said = units(word)
        weigh = [len(g) * (1.0 if o == 0 else 1.5 if g[0] in VOWELS else .75) for g, (o, _) in said]
        whole = PER_LETTER * sum(len(g) for g, _ in said)
        for (g, (o, n)), share in zip(said, weigh):
            span = whole * share / sum(weigh)    # (a vowel is given twice a consonant's time, the word its letters')
            if o == 0 and span:                  # shut: held for the middle of the letter
                out += [(t + span * .25, 0, 0), (t + span * .8, 0, 0)]
            else:
                out.append((t + span / 2, o, n))
            t += span
        words.append((round(first), round(t)))
        if word[-1] in ",;:.!?":
            rest = COMMA if word[-1] in ",;:" else STOP
            out += [(t + rest * .55, 0, 0), (t + rest, 0, 0)]
            t += rest
    out.append((t + 1, 0, 0))
    return out, words


def track(line):
    """One shape's name for each tick of the line, and the words' ticks."""
    ks, words = keys(line)
    where, way = 0, []
    for tick in range(int(math.ceil(ks[-1][0])) + 1):
        while where + 2 < len(ks) and ks[where + 1][0] <= tick:
            where += 1
        (t0, o0, n0), (t1, o1, n1) = ks[where], ks[where + 1]
        s = min(1.0, max(0.0, (tick - t0) / max(1e-6, t1 - t0)))
        s = s * s * (3 - 2 * s)
        o, n = o0 + (o1 - o0) * s, n0 + (n1 - n0) * s
        way.append((o, n))
    out, held = [], 99
    for tick in range(len(way)):
        # (a jaw has weight: its way is rounded over the ticks beside)
        near = [(way[max(0, min(len(way) - 1, tick + d))], w) for d, w in ((-2, 1), (-1, 3), (0, 4), (1, 3), (2, 1))]
        o, n = (sum(p[k] * w for p, w in near) / 12 for k in (0, 1))
        best = min(SHAPES, key=lambda k: (SHAPES[k][0] - o) ** 2 + .18 * (SHAPES[k][1] - n) ** 2)
        if out and best != out[-1] and held < 2:
            best = out[-1]
        held = held + 1 if out and best == out[-1] else 1
        out.append(best)
    return out, words


if __name__ == "__main__":
    shapes, words = track(sys.argv[1])
    print(len(shapes), "ticks", len(shapes) / 70, "s")
    for (a, b), w in zip(words, sys.argv[1].split()):
        print("%-10s" % w, " ".join(shapes[a:b]))
