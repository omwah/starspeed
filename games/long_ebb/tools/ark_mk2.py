"""The ark Patient Hand as she is rebuilt for her model: triangles and what each is made of, her hit boxes and
where the tug docks.

    import ark_mk2
    parts = ark_mk2.build(detail=1)                # the model's shape (models/ark.glb, under LIMIT triangles)
    parts = ark_mk2.build(detail=1, sails=True)    # the same ship with her four sails spread out of the ring
                                                   # (models/ark_unfurled.glb, under SAILS_LOANS_LIMIT)
    parts = ark_mk2.build(detail=3)                # the same ship with round things rounder, for a picture
    parts = ark_mk2.build(detail=3, mended=True)   # and with the wound plated over and welded (the ending's)
    parts = ark_mk2.build(detail=1, loans=("weld", "line"))   # as she is with those loans home (LOANS)

This is the ark of the set `bodies` (tools/bodies3d.py writes models/ark.glb from it), of the fight's space
(her hit boxes and her docking mark in content/cockpit.json) and of her pictures: her disc in the cockpit's
window (tools/bodies.py), Harbour's page (tools/systems.py) and the ending (tools/ending_art.py) are drawn from
`build(3)`. tools/ark.py, the ship as she was first built, is kept for what this file takes from it (her size,
her place, her pull, her colours and the helpers).

She is as long as ark.py's ark and of the same colours, and she is another shape: a hull of flat sides with decks
in tiers (flanks, shoulders, a flat back with deckhouses on it and a keel under it), not a drum; rows of windows
along the whole of it, a row a deck, most of them dark; four orange bands; the wound forward of her middle, on her
right side and her shoulder, with the bare frames, the deck floors and the bulkheads showing in it; the airlock
flush in her right flank between two bands, an eight-sided port in a dark frame with lamps round it; the great
ring on four spokes at a hub abaft her hull, with her four sails stowed in it: where each spoke meets the ring the
ring is orange and has a sail's housing set into its inner rim, with a lamp before and abaft, and in its outer
rim the two slots the sail's two arms come out of, a lamp beside each; and the drive astern of the ring, four cold
bells in a bundle (one above, one below, one to each side: from her side or from above three show). Nothing stands
on her back but the deckhouses: she has no mast. With `sails` the four sails are spread: each a flat panel that
stands straight out from the ring across her axis, held by two arms out of its two slots: each arm goes out to a
corner of the panel's end by the ring and on as the spar along that side of it, with a lamp at the spar's end. The
panel is dark with battens slanted across it and a glow in nine bands that is brightest by the ring. The game
draws the furled ship only; the spread one is a model beside it that nothing reads yet, and it alone reaches
beyond the unit circle the set's models keep to (tools/bodies3d.md).

Axes are ark.py's: +y up, +z forward (the bow), so +x is her left. The origin is on the hull's axis at
the middle of her length. One unit is the radius of the picture's circle; she is LENGTH units from her nose to
the bells' mouths. A place is given here as (along, across, up) in units of ark.py's K (2,210 units of the fight,
92 m): along from the middle of her length to the bow, across to her left, up. A triangle's corners wind so that
its face looks outward. Needs numpy only; the same on every run (nothing is random).
"""
import zlib

import numpy as np

import ark as A

K = A.K
LENGTH = A.LENGTH
BODY = A.BODY
MASS = A.MASS
TUG = A.TUG
Parts = A.Parts
# The most triangles her model may have, less one (tools/bodies3d.md says why it is hers alone).
LIMIT = 3500
# What the loans brought home to her put on her, in this order: the tide chart a dome to sight the stars by and her bow
# lit; the keel weld new plate over the wound in the Orrow's darker iron, its weld still glowing; the wake line a
# harness and a line at her bow. With each one more of her windows and of her ring's lamps burn.
LOANS = ("chart", "weld", "line")
# And the most triangles the model may have with any of them, less one.
LOANS_LIMIT = 3800
# And with all of them and the sails spread.
SAILS_LOANS_LIMIT = 4300
# Half her length, in units of K: her nose and the bells' mouths are this far from her middle.
HALF = LENGTH / K / 2
# Materials, as ark.py has them.
HULL, HULL_DARK, PLATE = A.HULL, A.HULL_DARK, A.PLATE
BAND, FRAME = A.BAND, A.FRAME
DARK, BELL, SOOT = A.DARK, A.BELL, A.SOOT
FOIL, FOIL_DARK = A.FOIL, A.FOIL_DARK
PANE, WINDOW = A.PANE, A.WINDOW
DOCK_LAMP, RIM_LAMP = A.DOCK_LAMP, A.RIM_LAMP
DECK = ("lit", "steel", 0.36)
HATCH = ("lit", "steel", 0.7)
COLLAR = ("lit", "grey", 0.2)
NECK = ("lit", "grey", 0.36)
HOUSING = ("lit", "paint", 0.66)
WELD = ("lamp", "glow", 0.56)
BATTEN = ("lit", "paint", 0.42)
# The new plate over the wound (two tones, a sheet of each here and there), the dome's glass and its frame, and the
# harness, its ring and the line's pennants and lamps.
PATCH, PATCH_B = ("lit", "grey", 0.42), ("lit", "grey", 0.52)
# (Its weld is a colour that is the same however it is lit, but no lamp: a lamp's glow is as large as its face is long.)
FORGED_WELD = ("fire", "glow", 0.6)
DOME, DOME_FRAME = ("lamp", "dust", 0.72), ("lit", "grey", 0.5)
HARNESS, HARNESS_RING = ("lit", "sesh", 0.7), ("lit", "glow", 0.66)
PENNANTS = (("lit", "glow", 0.66), ("lit", "paint", 0.8), ("lit", "sesh", 0.7))
LINE_LAMP = ("lamp", "glow", 0.95)
# How much of her windows burns with one, two and three loans home, and the ring's lamps that join RIM_LIT.
SHARE = (0.0, 0.13, 0.34, 0.66)
RIM_MORE = ((), (2, 5), (2, 5, 8, 11), (2, 5, 8, 11, 3, 6, 9))
# Where the harness's lines meet before her nose, and where the line's end is (along, across, up). It goes up and to
# her left, away from the way the tug comes in by down her right side.
HARNESS_EYE = (8.1, 0.05, -0.12)
# A sail's face from its end by the ring outward: places on the glow ramp, each one colour however it is lit.
SAIL_GLOW = (0.5, 0.454, 0.408, 0.361, 0.315, 0.269, 0.223, 0.176, 0.13)
# The hull's section: its corners (across, up) from the foot of her right flank over her back to the foot of her
# left one. Side n is from corner n to the next: 0 her right bilge, 1 and 2 her right flank (lower, upper), 3 her
# right shoulder, 4 and 5 her back (right, left), 6 to 9 the same down her left, 10 her bottom.
SECTION = ((-0.62, -0.80), (-0.95, -0.42), (-0.95, 0.0), (-0.95, 0.42), (-0.62, 0.80), (0.0, 0.80),
           (0.62, 0.80), (0.95, 0.42), (0.95, 0.0), (0.95, -0.42), (0.62, -0.80))
SIDES = len(SECTION)
# Where the hull begins (inside the hub) and where its plain length ends and the bow begins.
HULL_FROM, HULL_TO = -3.4, 5.12
# The four bands: their middles along her, half their width, and how far they stand proud (of 1).
BANDS = (-2.95, -0.56, 1.30, 4.95)
BAND_HALF, BAND_PROUD = 0.17, 1.045
# The bow: (along, across's scale, up's scale, how far its middle is dropped) to the flat of her nose.
BOW = ((6.0, 0.92, 0.88, -0.03), (6.55, 0.74, 0.66, -0.08), (6.85, 0.5, 0.42, -0.12), (HALF, 0.3, 0.2, -0.14))
# The wound: where its pieces begin and end along her, the sides each piece has lost, and the sides of which a
# piece keeps half a plate (a torn edge).
WOUND = (2.75, 3.05, 3.36, 3.67, 3.98, 4.29, 4.6)
WOUND_OPEN = ((3,), (2, 3), (1, 2, 3, 4), (1, 2, 3, 4), (2, 3, 4), (2,))
WOUND_TORN = {(0, 2): 0, (1, 1): 0, (4, 1): 1, (5, 3): 1, (1, 4): 0, (5, 1): 1}
# The decks that show in the wound (up), and the wall of her dark inside (across).
DECKS = (-0.62, -0.33, -0.11, 0.1, 0.31, 0.58)
CORE = -0.12
# The airlock, flush in her right flank between the second and third bands: its middle along her (it is at the
# height of her axis), the half widths of its frame and of its hatch over their flat sides, and how far its
# collar stands out of the flank.
AIRLOCK = {"along": 0.37, "frame": 0.30, "hatch": 0.20, "proud": 0.02}
# Where the middle of the tug's crew door lies from the tug's middle, in the fight's units, ahead and up: ships.py
# puts the door in its left side 13.2 m forward and 1.3 m up of its frame, whose middle is the model's origin 0.23 m
# aft of and 0.61 m above it (a metre is 24 units).
CREW_DOOR = {"ahead": int(round((13.2 + 0.2347) * 24)), "up": int(round((1.3 - 0.6138) * 24))}
# How far the docked tug's near side lies from the collar's face, in the fight's units: so far that a tug within
# the dock's tolerance (40 units) and turned as far as the dock lets it be (2,048: 11 degrees, which brings a
# corner of its hull 98 units nearer) touches nothing.
DOCK_GAP = 170
# The great ring and its hub: where along her, the ring's radius, half its section (along her, and from her axis),
# and the hub's radius.
RING = {"along": -3.8, "radius": 2.85, "half_along": 0.24, "half_out": 0.18, "hub": 1.12, "pieces": 20}
# The lamps of the ring's rim that still burn, of twelve.
RIM_LIT = A.RIM_LIT
# A sail's housing in the ring's inner rim, where a spoke meets the ring: half its length round the ring, half its
# width along her, and how far it stands in from the rim; and the two slots in the outer rim: how far each is
# to its side of the spoke's line, and half its length and width.
STOWED = {"half_round": 0.52, "half_along": 0.3, "deep": 0.26, "slots": 0.3, "slot": (0.11, 0.05)}
# A sail spread: how far off the ring's outer rim the panel begins, how long each of its glowing bands is (there
# is one for each entry of SAIL_GLOW), how wide the panel is at its end by the ring and how much wider each band
# is than the one before, half the thickness of its two spars and of the frame's two ends, and how far apart the
# battens that slant across it begin.
SAILS = {"from": 0.3, "band": 2.95 / 6, "wide": 1.4, "wider": 0.2 / 6, "spar": 0.06, "frame": 0.035, "batten": 0.59}
# The drive: the core the bells stand round, the four nacelles (how far from her axis, and (along, radius, what
# of) from the hub to the bell's mouth), and the bells' throats.
DRIVE = {"core": 0.6, "from": -4.45, "off": 0.66, "mouth": 0.46,
         "nacelle": ((-4.55, 0.16, None), (-4.8, 0.4, HULL), (-5.0, 0.4, HULL), (-5.0, 0.44, BAND), (-5.3, 0.44, BAND),
                     (-5.3, 0.4, BAND), (-5.75, 0.4, HULL_DARK), (-5.75, 0.27, DARK), (-6.15, 0.27, NECK),
                     (-6.15, 0.23, DARK), (-HALF, 0.46, BELL)),
         "throat": (-6.45,)}
# The deckhouses on her back and the keel under her: (from, to) along her, half the width at the hull and at the
# house's own top, and how far up (or down) from the hull's axis the top is.
HOUSES = (((-2.6, -0.95), 0.42, 0.34, 0.98), ((-2.25, -1.4), 0.24, 0.18, 1.1), ((1.62, 2.6), 0.42, 0.34, 0.98),
          ((5.3, 5.95), 0.36, 0.26, 0.96), ((-2.6, 4.7), 0.42, 0.34, -0.98))


def P(along, across=0.0, up=0.0):
    """A place given in units of K from the middle of her length, in the model's axes."""
    return np.array([across * K, up * K, along * K])


def way(along=0.0, across=0.0, up=0.0):
    """A direction given as P takes a place, in the model's axes."""
    return np.array([across, up, along], dtype=np.float64)


def stations():
    """The hull's stations from stern to bow: (along, across's scale, up's scale, drop, what the plate from the
    station before to this one is made of)."""
    out = [(HULL_FROM, 1.0, 1.0, 0.0, None)]
    cuts = {HULL_TO: HULL}
    for band in BANDS:
        cuts[round(band - BAND_HALF, 6)] = HULL
        cuts[round(band + BAND_HALF, 6)] = BAND
    for cut in WOUND:
        cuts[cut] = HULL
    for cut in sorted(cuts):
        if cuts[cut] is BAND:                               # (the band's forward edge: down to the hull again)
            out.append((cut, BAND_PROUD, BAND_PROUD, 0.0, BAND))
            out.append((cut, 1.0, 1.0, 0.0, BAND))
        elif any(abs(cut - (band - BAND_HALF)) < 1e-6 for band in BANDS):
            out.append((cut, 1.0, 1.0, 0.0, HULL))
            out.append((cut, BAND_PROUD, BAND_PROUD, 0.0, BAND))   # (its after edge: up from the hull)
        else:
            out.append((cut, 1.0, 1.0, 0.0, HULL))
    for along, wide, high, drop in BOW:
        out.append((along, wide, high, drop, HULL))
    return out


def shape_at(along):
    """The hull's scales and drop at a place along her (between two stations, as the plate between them runs)."""
    rows = stations()
    for a, b in zip(rows, rows[1:]):
        if a[0] <= along <= b[0] and b[0] > a[0]:
            t = (along - a[0]) / (b[0] - a[0])
            return tuple(a[k] + (b[k] - a[k]) * t for k in (1, 2, 3))
    return rows[-1][1:4]


def corner(n, shape):
    across, up = SECTION[n % SIDES]
    return across * shape[0], up * shape[1] + shape[2]


def on_hull(along, side, t, stand=0.0):
    """A place on the hull's side `side`, `t` of the way from its first corner to its next, `stand` off the plate."""
    shape = shape_at(along)
    a, b = np.array(corner(side, shape)), np.array(corner(side + 1, shape))
    out = np.array([(b - a)[1], -(b - a)[0]])
    out = out / np.sqrt((out * out).sum())
    if (out * (a + b)).sum() < 0:
        out = -out
    at = a + (b - a) * t + out * stand
    return P(along, at[0], at[1]), way(0, out[0], out[1])


def wound_piece(along):
    """Which piece of the wound a place along her is in, or -1."""
    for n in range(len(WOUND) - 1):
        if WOUND[n] <= along <= WOUND[n + 1]:
            return n
    return -1


def hull_plates(parts, mended=False, forged=False):
    """The hull from where it leaves the hub to the flat of her nose, with the bands, less the wound's plates; or,
    `mended`, with new plate where the wound was and a weld round each end of it (`forged`: the keel weld's plate,
    sheets of darker iron with the weld along their joints and her keel too)."""
    rows = stations()
    for a, b in zip(rows, rows[1:]):
        mat = b[4]
        piece = wound_piece((a[0] + b[0]) / 2) if b[0] > a[0] else -1
        for side in range(SIDES):
            p = [P(a[0], *corner(side, a[1:4])), P(b[0], *corner(side, b[1:4])),
                 P(b[0], *corner(side + 1, b[1:4])), P(a[0], *corner(side + 1, a[1:4]))]
            if b[0] == a[0]:
                out = way(1.0 if a[1] > b[1] else -1.0)
            else:
                _, out = on_hull((a[0] + b[0]) / 2, side, 0.5)
                out = out + way((a[1] - b[1]) * 0.9 / (b[0] - a[0]))
            tone = mat
            if mat is HULL:
                tone = PLATE if side in (3, 6) else HULL_DARK if side in (0, 9, 10) else HULL
            if piece >= 0 and mended and side in (1, 2, 3, 4):
                tone = PLATE if not forged else (PATCH, PATCH_B)[chance("plate", piece, side) > 0.6]
            elif piece >= 0 and side in WOUND_OPEN[piece]:
                if (piece, side) in WOUND_TORN:             # (half the plate is left, torn across)
                    keep = (p[0], p[1], p[3]) if WOUND_TORN[(piece, side)] == 0 else (p[1], p[2], p[3])
                    parts.tri(keep[0], keep[1], keep[2], out, tone)
                continue
            parts.quad(p[0], p[1], p[2], p[3], out, tone)
    if mended:
        for along in (WOUND[0], WOUND[-1]):
            for side in (1, 2, 3, 4):
                a, b = np.array(SECTION[side]) * 1.012, np.array(SECTION[side + 1]) * 1.012
                parts.quad(P(along - 0.035, *a), P(along + 0.035, *a), P(along + 0.035, *b), P(along - 0.035, *b),
                           way(0, *(a + b)), FORGED_WELD if forged else WELD)
    if forged:
        for (across, up), (from_, to), half in (((-0.965, 0.42), (WOUND[0], WOUND[-1]), 0.016),
                                                ((-0.965, -0.42), (WOUND[0], WOUND[-1]), 0.016),
                                                ((-0.63, 0.812), (WOUND[0], WOUND[-1]), 0.016),
                                                ((-0.43, -0.82), (-2.5, WOUND[-1]), 0.024)):
            beam(parts, P(from_, across, up), P(to, across, up), way(0, 1.0, 0) * half * K, way(0, 0, 1.0) * half * K, FORGED_WELD)
    nose = rows[-1]
    for side in range(1, SIDES - 1):
        parts.tri(P(nose[0], *corner(0, nose[1:4])), P(nose[0], *corner(side, nose[1:4])),
                  P(nose[0], *corner(side + 1, nose[1:4])), way(1.0), HULL)


def plate(parts, lo, hi, out, mat):
    """A flat plate between two corners (along, across, up) of which one number is the same in both."""
    flat = [k for k in range(3) if lo[k] == hi[k]][0]
    a, b = [k for k in range(3) if k != flat]
    c = []
    for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)):
        at = list(lo)
        at[a] = hi[a] if u else lo[a]
        at[b] = hi[b] if v else lo[b]
        c.append(P(*at))
    parts.quad(c[0], c[1], c[2], c[3], way(*out), mat)


def block(parts, lo, hi, mat, skip=(), top=None):
    """A box between two corners (along, across, up); `skip` names faces left out (0 to 5: -along, +along, -across,
    +across, -up, +up); `top` is another material for its +up face."""
    faces = (((lo[0], lo[1], lo[2]), (lo[0], hi[1], hi[2]), (-1, 0, 0)), ((hi[0], lo[1], lo[2]), (hi[0], hi[1], hi[2]), (1, 0, 0)),
             ((lo[0], lo[1], lo[2]), (hi[0], lo[1], hi[2]), (0, -1, 0)), ((lo[0], hi[1], lo[2]), (hi[0], hi[1], hi[2]), (0, 1, 0)),
             ((lo[0], lo[1], lo[2]), (hi[0], hi[1], lo[2]), (0, 0, -1)), ((lo[0], lo[1], hi[2]), (hi[0], hi[1], hi[2]), (0, 0, 1)))
    for n, (a, b, out) in enumerate(faces):
        if n not in skip:
            plate(parts, a, b, out, top if top and n == 5 else mat)


def house(parts, run, wide, narrow, top):
    """A deckhouse on her back (or the keel under her, `top` under 0): its sides lean in, its ends are upright."""
    foot = 0.8 if top > 0 else -0.8
    out_up = 1.0 if top > 0 else -1.0
    a0, a1 = run
    roof = HULL if top > 0 else HULL_DARK
    parts.quad(P(a0, -narrow, top), P(a1, -narrow, top), P(a1, narrow, top), P(a0, narrow, top), way(0, 0, out_up), roof)
    for side in (-1.0, 1.0):
        parts.quad(P(a0, side * wide, foot), P(a1, side * wide, foot), P(a1, side * narrow, top), P(a0, side * narrow, top),
                   way(0, side, 0.3 * out_up), HULL_DARK if top > 0 else DECK)
    for along, out in ((a0, -1.0), (a1, 1.0)):
        parts.quad(P(along, -wide, foot), P(along, wide, foot), P(along, narrow, top), P(along, -narrow, top),
                   way(out), HULL_DARK)


def turned(parts, profile, sides, mats, middle=(0.0, 0.0), turn=0.0, wobble=None):
    """A shape turned about a line along her through `middle` (across, up): `profile` is (along, radius) points,
    `mats` a material for each stretch between two of them (None: none) or a function of (stretch, side).
    `wobble(point, side)` scales a point's radius."""
    step = 2 * np.pi / sides

    def at(n, j):
        along, radius = profile[n]
        if wobble:
            radius = radius * wobble(n, j % sides)
        t = turn + j * step
        return P(along, middle[0] + radius * np.cos(t), middle[1] + radius * np.sin(t))

    for n in range(len(profile) - 1):
        (a0, r0), (a1, r1) = profile[n], profile[n + 1]
        for j in range(sides):
            mat = mats(n, j) if callable(mats) else mats[n]
            if mat is None:
                continue
            mid = turn + (j + 0.5) * step
            if abs(a1 - a0) < 1e-9:
                out = way((1.0 if r0 > r1 else -1.0) * (1.0 if profile[-1][0] > profile[0][0] else -1.0))
            else:
                out = way((r0 - r1) / (a1 - a0), np.cos(mid), np.sin(mid))
            parts.quad(at(n, j), at(n + 1, j), at(n + 1, j + 1), at(n, j + 1), out, mat)


def beam(parts, a, b, u, v, mat, ends=False):
    """A square beam from `a` to `b` (the model's axes) whose section is `u` and `v` each way."""
    a, b, u, v = (np.asarray(k, dtype=np.float64) for k in (a, b, u, v))
    for p, q in ((u, v), (v, -u), (-u, -v), (-v, u)):
        parts.quad(a + p - q, b + p - q, b + p + q, a + p + q, p, mat)
    if ends:
        for end, out in ((a, a - b), (b, b - a)):
            parts.quad(end - u - v, end + u - v, end + u + v, end - u + v, out, mat)


def chance(*what):
    """A number from 0 to 1 that is the same on every run for the same `what`."""
    return zlib.crc32(repr(what).encode("ascii")) / 2 ** 32


def lit_window(row, n, side):
    """Whether window `n` of a row still burns: few do, and fewer on her left."""
    return (n * 7 + row * 13) % 29 == 3 and (side < 5 or n % 2 == 0) or (n + row * 5) % 61 == 17 and side < 5


def windows(parts, fine, loans=()):
    """The rows of windows along the hull, a row a deck: six down each flank, two on each shoulder and two on
    each bilge, in runs of five with a blank between; along the deckhouses; and the wider panes of her bow. With
    `loans` home more of them burn, and with the chart home her bow's do."""
    share = SHARE[len(loans)]

    def burns(along, *what):
        return bool(loans) and chance("window", *what) < share + (0.75 if "chart" in loans and along > 5.15 else 0.0)

    rows = [(1, 1 / 6), (1, 3 / 6), (1, 5 / 6), (2, 1 / 6), (2, 3 / 6), (2, 5 / 6), (3, 0.26), (3, 0.6), (0, 0.42), (0, 0.76)]
    rows = rows + [(9 - side, 1 - t) for side, t in rows]
    pitch, wide, high = 0.19, 0.06, 0.034
    for row, (side, t) in enumerate(rows):
        count = int((HULL_TO + 0.75 - (HULL_FROM + 0.32)) / pitch)
        for n in range(count):
            along = HULL_FROM + 0.32 + n * pitch + (0.05 if (row % 10) % 2 else 0.0)
            if n % 6 == 5 or any(abs(along - band) < BAND_HALF + wide + 0.04 for band in BANDS):
                continue
            if side in (1, 2) and abs(along - AIRLOCK["along"]) < 0.74:
                continue
            pieces = {wound_piece(along + d) for d in (-wide - 0.03, 0.0, wide + 0.03)} - {-1}
            if any(side in WOUND_OPEN[piece] for piece in pieces) or pieces and "weld" in loans and side in (1, 2, 3, 4):
                continue
            on = lit_window(row % 10, n, side) or burns(along, row, n)
            pane(parts, along, side, t, wide, high, WINDOW if on else PANE, on)
    # the bow's panes: wider, in two rows on each flank and one on each shoulder, and the bridge's at her nose
    for side, t, alongs, half in ((2, 0.3, (6.12, 6.34), 0.085), (2, 0.72, (6.12, 6.34), 0.085), (3, 0.45, (6.12, 6.34), 0.085),
                                  (2, 0.5, (6.67,), 0.07), (3, 0.5, (6.66,), 0.06), (4, 0.5, (6.66,), 0.06)):
        for mirror in (False, True):
            for n, along in enumerate(alongs):
                on = not mirror and side == 2 and t == 0.72 and n == 0 or burns(along, side, t, n, mirror)
                pane(parts, along, 9 - side if mirror else side, 1 - t if mirror else t, half, 0.05, WINDOW if on else PANE, on)
    # the deckhouses' windows, a row along each side
    for run, wide_at, narrow, top in HOUSES:
        if top < 1.0 and top > 0 and run[1] - run[0] > 0.8:
            count = int((run[1] - run[0] - 0.2) / 0.19)
            for side in (-1.0, 1.0):
                lean = np.array([side * (wide_at - narrow), -(top - 0.8)])
                out = way(0, side * (top - 0.8), wide_at - narrow)
                out = out / np.sqrt((out * out).sum())
                for n in range(count):
                    along = run[0] + 0.2 + n * 0.19
                    mid = P(along, side * (wide_at + narrow) / 2, (0.8 + top) / 2) + out * 0.012 * K
                    up = way(0, -lean[0], -lean[1])
                    up = up / np.sqrt((up * up).sum())
                    on = (n * 5 + int(run[0] * 10)) % 17 == 2 and side < 0 or burns(along, run[0], side, n)
                    A.lamp_quad(parts, mid, way(1.0) * K, up * K, 0.055, 0.03, out, WINDOW if on else PANE)
                    if on:
                        parts.lamps.append((mid, 0.05 * K, WINDOW[2]))


def pane(parts, along, side, t, wide, high, mat, on=False):
    """A window on the hull's plate: its four corners lie on the plate, a little off it."""
    shape = shape_at(along)
    a, b = np.array(corner(side, shape)), np.array(corner(side + 1, shape))
    span = np.sqrt(((b - a) ** 2).sum())
    stand = 0.012
    c = [on_hull(along + da, side, t + dt * high / span, stand)[0] for da, dt in ((-wide, -1), (wide, -1), (wide, 1), (-wide, 1))]
    mid, out = on_hull(along, side, t, stand)
    parts.quad(c[0], c[1], c[2], c[3], out, mat)
    if on:
        parts.lamps.append((mid, 0.06 * K, mat[2]))


def wound(parts):
    """What shows where her plate is gone: the dark of her inside, the deck floors with their edges to the light,
    three bulkheads, the bare ribs and the stringers."""
    a0, a1 = WOUND[0] + 0.04, WOUND[-1] - 0.04
    plate(parts, (a0, CORE, -0.8), (a1, CORE, 0.8), (0, -1, 0), SOOT)

    def edge(up):
        """How far out the hull's inside is at a height (across, on her right)."""
        if abs(up) <= 0.42:
            return -0.93
        return -(0.93 - 0.33 * (abs(up) - 0.42) / 0.38)

    for up in DECKS:
        out = edge(up)
        plate(parts, (a0, out, up), (a1, CORE, up), (0, 0, 1), DECK)
        plate(parts, (a0, out, up - 0.06), (a1, CORE, up - 0.06), (0, 0, -1), SOOT)
        plate(parts, (a0, out, up - 0.06), (a1, out, up), (0, -1, 0), PLATE)
    plate(parts, (a0, -0.6, 0.77), (a1, 0.02, 0.77), (0, 0, 1), DECK)      # (the deck under her back)
    plate(parts, (a0, 0.02, 0.5), (a1, 0.02, 0.77), (0, -1, 0), SOOT)
    for along in (WOUND[1] + 0.02, WOUND[3], WOUND[5] - 0.02):
        for face in (-1.0, 1.0):
            parts.quad(P(along, -0.93, -0.42), P(along, CORE, -0.42), P(along, CORE, 0.77), P(along, -0.93, 0.42),
                       way(face), HULL_DARK)
            parts.tri(P(along, -0.93, 0.42), P(along, CORE, 0.77), P(along, -0.6, 0.77), way(face), HULL_DARK)
    # the ribs, a frame at each end of a piece, along the sides that are open beside it
    deep = 0.1
    for n, along in enumerate(WOUND):
        beside = set()
        for piece in (n - 1, n):
            if 0 <= piece < len(WOUND_OPEN):
                beside |= set(WOUND_OPEN[piece])
        if n in (0, len(WOUND) - 1):
            continue
        for side in sorted(beside):
            a, b = np.array(SECTION[side]) * 0.985, np.array(SECTION[side + 1]) * 0.985
            inner_a, inner_b = a * (1 - deep), b * (1 - deep)
            out = np.array([(b - a)[1], -(b - a)[0]])
            out = out if (out * (a + b)).sum() > 0 else -out
            parts.quad(P(along - 0.04, *a), P(along + 0.04, *a), P(along + 0.04, *b), P(along - 0.04, *b),
                       way(0, out[0], out[1]), FRAME)
            for face in (-0.04, 0.04):
                parts.quad(P(along + face, *a), P(along + face, *b), P(along + face, *inner_b), P(along + face, *inner_a),
                           way(face), FRAME)
    # the stringers along her, at the open sides' corners
    spans = {2: (WOUND[2], WOUND[4]), 3: (WOUND[1], WOUND[5]), 4: (WOUND[0], WOUND[6]), 5: (WOUND[2], WOUND[5])}
    for at, (s0, s1) in spans.items():
        mid = np.array(SECTION[at]) * 0.975
        parts.quad(P(s0, *(mid * 1.01)), P(s1, *(mid * 1.01)), P(s1, *(mid * 0.94)), P(s0, *(mid * 0.94)),
                   way(0, -mid[1], mid[0]), FRAME)
        parts.quad(P(s0, *(mid * 1.01)), P(s1, *(mid * 1.01)), P(s1, *(mid * 0.94)), P(s0, *(mid * 0.94)),
                   way(0, mid[1], -mid[0]), FRAME)
        u = np.array([-mid[1], mid[0]]) / np.sqrt((mid * mid).sum()) * 0.03
        parts.quad(P(s0, *(mid * 1.01 - u)), P(s1, *(mid * 1.01 - u)), P(s1, *(mid * 1.01 + u)), P(s0, *(mid * 1.01 + u)),
                   way(0, mid[0], mid[1]), FRAME)
    # (a stringer half way up each flank piece and half way over the shoulder, so the frames make a grid)
    for side, (s0, s1) in ((1, (WOUND[2], WOUND[4])), (2, (WOUND[1], WOUND[5])), (3, (WOUND[0], WOUND[6]))):
        a, b = np.array(SECTION[side]) * 0.98, np.array(SECTION[side + 1]) * 0.98
        mid, half = (a + b) / 2, (b - a) / np.sqrt(((b - a) ** 2).sum()) * 0.03
        out = np.array([(b - a)[1], -(b - a)[0]])
        out = out if (out * (a + b)).sum() > 0 else -out
        parts.quad(P(s0, *(mid - half)), P(s1, *(mid - half)), P(s1, *(mid + half)), P(s0, *(mid + half)),
                   way(0, out[0], out[1]), FRAME)


def airlock(parts):
    """The airlock in her right flank: the collar (an eight-sided dark frame that stands a little out of the
    plate), the hatch inside it with the seams of its four leaves, a lamp along each side of the frame, and a
    panel of two lamps before it and abaft it."""
    flank = -0.95
    mid, frame, hatch, proud = AIRLOCK["along"], AIRLOCK["frame"], AIRLOCK["hatch"], AIRLOCK["proud"]

    def at(u, v, off):
        return P(mid + u, flank - off, v)

    out = way(0, -1, 0)

    def eight(half):
        r = half / np.cos(np.pi / 8)
        return [(r * np.cos(np.pi / 8 + k * np.pi / 4), r * np.sin(np.pi / 8 + k * np.pi / 4)) for k in range(8)]

    outer, inner = eight(frame), eight(hatch)
    for k in range(8):
        n = (k + 1) % 8
        parts.quad(at(*outer[k], proud), at(*outer[n], proud), at(*inner[n], proud), at(*inner[k], proud), out, COLLAR)
        rim = way(outer[k][0] + outer[n][0], 0, outer[k][1] + outer[n][1])
        parts.quad(at(*outer[k], 0), at(*outer[n], 0), at(*outer[n], proud), at(*outer[k], proud), rim, DARK)
        parts.quad(at(*inner[k], 0.004), at(*inner[n], 0.004), at(*inner[n], proud), at(*inner[k], proud), -rim, SOOT)
        # the lamp along this side of the frame
        a, b = np.array(outer[k]), np.array(outer[n])
        c = (a + b) / 2 * (frame + hatch) / 2 / frame
        along_side = (b - a) * 0.27
        across_side = (a + b) / np.sqrt(((a + b) ** 2).sum()) * 0.016
        p = [c - along_side - across_side, c + along_side - across_side, c + along_side + across_side, c - along_side + across_side]
        parts.quad(at(*p[0], proud + 0.004), at(*p[1], proud + 0.004), at(*p[2], proud + 0.004), at(*p[3], proud + 0.004),
                   out, DOCK_LAMP)
        parts.lamps.append((at(*c, proud + 0.004), 0.03 * K, DOCK_LAMP[2]))
    for k in range(1, 7):
        parts.tri(at(*inner[0], 0.004), at(*inner[k], 0.004), at(*inner[k + 1], 0.004), out, HATCH)
    seam = 0.008
    parts.quad(at(-hatch, -seam, 0.007), at(hatch, -seam, 0.007), at(hatch, seam, 0.007), at(-hatch, seam, 0.007), out, DARK)
    parts.quad(at(-seam, -hatch, 0.007), at(seam, -hatch, 0.007), at(seam, hatch, 0.007), at(-seam, hatch, 0.007), out, DARK)
    for side in (-1.0, 1.0):
        u = side * (frame + 0.2)
        parts.quad(at(u - 0.085, -0.1, 0.008), at(u + 0.085, -0.1, 0.008), at(u + 0.085, 0.1, 0.008), at(u - 0.085, 0.1, 0.008),
                   out, COLLAR)
        for v in (-0.04, 0.04):
            parts.quad(at(u - 0.055, v - 0.016, 0.012), at(u + 0.055, v - 0.016, 0.012), at(u + 0.055, v + 0.016, 0.012),
                       at(u - 0.055, v + 0.016, 0.012), out, DOCK_LAMP)
            parts.lamps.append((at(u, v, 0.012), 0.03 * K, DOCK_LAMP[2]))


def ring(parts, fine, loans=()):
    """The great ring (a square section, orange where a spoke meets it), its four spokes (up, down and to each
    side), the hub they stand on, and the lamps of the rim that still burn."""
    at, radius, half_along, half_out = RING["along"], RING["radius"], RING["half_along"], RING["half_out"]
    pieces = RING["pieces"] * (2 if fine else 1)
    orange = 2 if fine else 1
    for i in range(pieces):
        a0, a1 = 2 * np.pi * i / pieces, 2 * np.pi * (i + 1) / pieces
        am = (a0 + a1) / 2
        quarter = pieces // 4
        mat = BAND if i % quarter < orange or i % quarter >= quarter - orange else (HULL if (i // quarter) % 2 else HULL_DARK)
        for (d0, r0), (d1, r1), out in (((-half_along, half_out), (half_along, half_out), way(0, np.cos(am), np.sin(am))),
                                        ((-half_along, -half_out), (half_along, -half_out), way(0, -np.cos(am), -np.sin(am))),
                                        ((half_along, -half_out), (half_along, half_out), way(1.0)),
                                        ((-half_along, -half_out), (-half_along, half_out), way(-1.0))):
            p = [P(at + d, (radius + r) * np.cos(a), (radius + r) * np.sin(a)) for d, r, a in
                 ((d0, r0, a0), (d1, r1, a0), (d1, r1, a1), (d0, r0, a1))]
            parts.quad(p[0], p[1], p[2], p[3], out, mat)
    for k in range(4):
        a = k * np.pi / 2
        c, s = np.cos(a), np.sin(a)
        beam(parts, P(at, 0.9 * c, 0.9 * s), P(at, (radius - half_out) * c, (radius - half_out) * s),
             way(0.11) * K, way(0, -s, c) * 0.09 * K, HULL)
        stowed(parts, a)
    hub = RING["hub"]
    turned(parts, [(at - 0.65, 0.62), (at - 0.45, hub), (at + 0.45, hub), (at + 0.65, 0.8)], 16 if fine else 8,
           [HULL_DARK, HULL, HULL_DARK], turn=np.pi / 8 if not fine else np.pi / 16)
    for k in RIM_LIT + RIM_MORE[len(loans)]:
        a = 2 * np.pi * (k + 0.3) / 12
        for face in (-1.0, 1.0):
            mid = P(at + face * (half_along + 0.015), radius * np.cos(a), radius * np.sin(a))
            A.lamp_quad(parts, mid, way(0, -np.sin(a), np.cos(a)) * K, way(0, np.cos(a), np.sin(a)) * K, 0.1, 0.08,
                        way(face), RIM_LAMP)
        parts.lamps.append((P(at, radius * np.cos(a), radius * np.sin(a)), 0.1 * K, RIM_LAMP[2]))


def stowed(parts, a):
    """A sail's housing where the spoke at the angle `a` meets the ring: a case set into the ring's inner rim,
    a little wider than the ring, and in the outer rim the dark slot the sail comes out of."""
    at, radius, half_out = RING["along"], RING["radius"], RING["half_out"]
    round_, along, deep = STOWED["half_round"], STOWED["half_along"], STOWED["deep"]
    out, side = np.array([np.cos(a), np.sin(a)]), np.array([-np.sin(a), np.cos(a)])

    def at_(d, r, t):
        """A place `d` along her from the ring's middle, `r` from her axis and `t` round the ring."""
        return P(at + d, *(out * r + side * t))

    r0, r1 = radius - half_out - deep, radius - half_out + 0.03
    parts.quad(at_(-along, r0, -round_), at_(along, r0, -round_), at_(along, r0, round_), at_(-along, r0, round_),
               way(0, -out[0], -out[1]), HOUSING)
    for t in (-round_, round_):
        parts.quad(at_(-along, r0, t), at_(along, r0, t), at_(along, r1, t), at_(-along, r1, t),
                   way(0, side[0] * t, side[1] * t), BAND)
    for d in (-along, along):
        parts.quad(at_(d, r0, -round_), at_(d, r0, round_), at_(d, r1, round_), at_(d, r1, -round_), way(d), HOUSING)
        # (its lamp, before and abaft)
        face = d + (0.006 if d > 0 else -0.006)
        mid = (r0 + r1) / 2
        parts.quad(at_(face, mid - 0.07, -0.2), at_(face, mid - 0.07, 0.2), at_(face, mid + 0.07, 0.2),
                   at_(face, mid + 0.07, -0.2), way(d), DOCK_LAMP)
        parts.lamps.append((at_(face, mid, 0.0), 0.07 * K, DOCK_LAMP[2]))
    # (the part of its outer face that shows beside the ring, before it and abaft it)
    for d0, d1 in ((-along, -RING["half_along"]), (RING["half_along"], along)):
        parts.quad(at_(d0, r1, -round_), at_(d1, r1, -round_), at_(d1, r1, round_), at_(d0, r1, round_),
                   way(0, out[0], out[1]), BAND)
    # the two slots in the outer rim, and the lamp beside each
    long, wide = STOWED["slot"]
    rim = radius + half_out + 0.004
    for t in (-STOWED["slots"], STOWED["slots"]):
        parts.quad(at_(-wide, rim, t - long), at_(wide, rim, t - long), at_(wide, rim, t + long), at_(-wide, rim, t + long),
                   way(0, out[0], out[1]), SOOT)
        beside = t + (long + 0.07 if t > 0 else -long - 0.07)
        parts.quad(at_(-0.09, rim, beside - 0.035), at_(0.09, rim, beside - 0.035), at_(0.09, rim, beside + 0.035),
                   at_(-0.09, rim, beside + 0.035), way(0, out[0], out[1]), DOCK_LAMP)
        parts.lamps.append((at_(0.0, rim, beside), 0.05 * K, DOCK_LAMP[2]))


def spread_sails(parts):
    """The four sails spread out of their slots: each a flat panel across her axis, straight out from the ring,
    held at two places: an arm out of each of its two slots goes to a corner of the panel's end by the ring and
    on as the spar along that side of the panel, with a lamp at the spar's end. Between the spars the panel's face
    glows by the ring and darkens outward in bands, the same before and behind, with battens slanted across it and
    a bar across each of its ends."""
    at, radius, half_out = RING["along"], RING["radius"], RING["half_out"]
    rim = radius + half_out
    bands = len(SAIL_GLOW)
    r0 = rim + SAILS["from"]
    r1 = r0 + SAILS["band"] * bands
    spar, frame = SAILS["spar"], SAILS["frame"]

    def half(r):
        """Half the panel's width, `r` from her axis."""
        return (SAILS["wide"] + SAILS["wider"] * (r - r0) / SAILS["band"]) / 2

    for k in range(4):
        a = k * np.pi / 2
        out, side = np.array([np.cos(a), np.sin(a)]), np.array([-np.sin(a), np.cos(a)])

        def at_(r, t, d=0.0):
            """A place `r` from her axis, `t` round the ring from the spoke's line and `d` along her."""
            return P(at + d, *(out * r + side * t))

        for hand in (-1.0, 1.0):
            # the arm from its slot to the panel's corner, and the spar on from there, with its lamp
            across = way(0, *(side * spar)) * K
            beam(parts, at_(rim - 0.02, hand * STOWED["slots"]), at_(r0, hand * half(r0)), way(spar) * K, across, FRAME)
            beam(parts, at_(r0, hand * half(r0)), at_(r1 + spar, hand * half(r1 + spar)), way(spar) * K, across, FRAME,
                 ends=True)
            box_, t = 0.11, hand * half(r1 + spar)
            e0, e1 = r1 + spar, r1 + spar + 2 * 0.11
            for face in (-1.0, 1.0):
                parts.quad(at_(e0, t - box_, face * box_), at_(e1, t - box_, face * box_), at_(e1, t + box_, face * box_),
                           at_(e0, t + box_, face * box_), way(face), DOCK_LAMP)
                parts.quad(at_(e0, t + face * box_, -box_), at_(e1, t + face * box_, -box_), at_(e1, t + face * box_, box_),
                           at_(e0, t + face * box_, box_), way(0, *(side * face)), COLLAR)
            parts.quad(at_(e1, t - box_, -box_), at_(e1, t + box_, -box_), at_(e1, t + box_, box_), at_(e1, t - box_, box_),
                       way(0, *out), COLLAR)
            parts.lamps.append((at_((e0 + e1) / 2, t), 0.11 * K, DOCK_LAMP[2]))
        # the face, in bands from the ring outward
        for n, glow in enumerate(SAIL_GLOW):
            ra, rb = r0 + SAILS["band"] * n, r0 + SAILS["band"] * (n + 1)
            for face in (-1.0, 1.0):
                parts.quad(at_(ra, -half(ra)), at_(rb, -half(rb)), at_(rb, half(rb)), at_(ra, half(ra)),
                           way(face), ("fire", "glow", glow))
        # the bars across its two ends, and the battens
        for r in (r0, r1):
            A.bar(parts, at_(r, -half(r)), at_(r, half(r)), frame * K, 4, FRAME)
        n = 0
        while r0 + SAILS["batten"] * (n + 0.15) < r1 - 0.2:
            ra = r0 + SAILS["batten"] * (n + 0.15)
            rb = min(r1, ra + SAILS["batten"] * 1.3)
            for face in (-0.012, 0.012):
                parts.quad(at_(ra, -half(ra), face), at_(ra + 0.035, -half(ra), face), at_(rb, half(rb), face),
                           at_(rb - 0.035, half(rb), face), way(face), BATTEN)
            n += 1


def drive(parts, fine):
    """The drive astern of the hub: a dark core and round it four nacelles, each with a band and a cold bell."""
    sides = 14 if fine else 8
    core, start, off = DRIVE["core"], DRIVE["from"], DRIVE["off"]
    turned(parts, [(-6.25, 0.0), (-6.25, core), (start + 0.05, core)], sides, [SOOT, DARK], turn=np.pi / sides)
    nacelle = DRIVE["nacelle"]
    profile = [(along, radius) for along, radius, _ in nacelle]
    mats = [mat for _, _, mat in nacelle[1:]]
    for k in range(4):
        a = k * np.pi / 2
        middle = (off * np.cos(a), off * np.sin(a))
        turned(parts, profile, sides, mats, middle=middle, turn=np.pi / sides)
        # the bell's lip, and its inside to its throat
        along = DRIVE["throat"][0]
        for j in range(sides):
            t0, t1 = np.pi / sides + 2 * np.pi * j / sides, np.pi / sides + 2 * np.pi * (j + 1) / sides
            lip, mouth = profile[-1][1], profile[-1][1] * 0.84
            parts.quad(P(-HALF, middle[0] + lip * np.cos(t0), middle[1] + lip * np.sin(t0)),
                       P(-HALF, middle[0] + lip * np.cos(t1), middle[1] + lip * np.sin(t1)),
                       P(-HALF, middle[0] + mouth * np.cos(t1), middle[1] + mouth * np.sin(t1)),
                       P(-HALF, middle[0] + mouth * np.cos(t0), middle[1] + mouth * np.sin(t0)), way(-1.0), NECK)
            parts.tri(P(along, *middle), P(-HALF + 0.004, middle[0] + mouth * np.cos(t0), middle[1] + mouth * np.sin(t0)),
                      P(-HALF + 0.004, middle[0] + mouth * np.cos(t1), middle[1] + mouth * np.sin(t1)), way(-1.0), SOOT)


def sighting_dome(parts, fine):
    """The tide chart's: a dome of lilac glass on a low drum on her forward deckhouse, in a frame of three hoops."""
    along, foot, up, radius = 5.62, 0.92, 1.0, 0.21
    sides, rows = (24, 8) if fine else (10, 3)

    def at(a, t, r=radius):
        return P(along + r * np.cos(t) * np.cos(a), r * np.cos(t) * np.sin(a), up + r * np.sin(t))

    step = 2 * np.pi / sides
    for j in range(sides):
        a, b = j * step, (j + 1) * step
        out = way(np.cos((a + b) / 2), np.sin((a + b) / 2), 0.0)
        drum = [P(along + 0.27 * np.cos(v), 0.27 * np.sin(v), u) for v, u in ((a, foot), (b, foot), (b, up), (a, up))]
        parts.quad(*drum, out, DOME_FRAME)
        parts.tri(P(along, 0.0, up), drum[2], drum[3], way(0, 0, 1.0), DOME_FRAME)
        for i in range(rows):
            t0, t1 = i * np.pi / 2 / rows, (i + 1) * np.pi / 2 / rows
            face = out * np.cos((t0 + t1) / 2) + way(0, 0, np.sin((t0 + t1) / 2))
            if i == rows - 1:
                parts.tri(at(a, t0), at(b, t0), P(along, 0.0, up + radius), face, DOME)
            else:
                parts.quad(at(a, t0), at(b, t0), at(b, t1), at(a, t1), face, DOME)
    turns = 16 if fine else 6
    for k in range(3):
        a = k * np.pi / 3 + (0.0 if fine else step / 2)
        side = way(-np.sin(a), np.cos(a), 0.0) * 0.014 * K
        for i in range(turns):
            t0, t1 = i * np.pi / turns, (i + 1) * np.pi / turns
            out = way(np.cos(a), np.sin(a), 0.0) * np.cos((t0 + t1) / 2) + way(0, 0, np.sin((t0 + t1) / 2))
            p, q = at(a, t0, radius * 1.05), at(a, t1, radius * 1.05)
            parts.quad(p - side, p + side, q + side, q - side, out, DOME_FRAME)
    parts.lamps.append((P(along, 0.0, up + 0.1), radius * K, DOME[2]))


def harness(parts, fine):
    """The wake line's: two teal straps round her before the fore band, four lines from them to a ring ahead of her
    nose, and from the ring the line itself, with pennants and lamps on it."""
    for along in (5.2, 5.3):
        shape = shape_at(along)
        for side in range(SIDES):
            a, b = np.array(corner(side, shape)) * 1.03, np.array(corner(side + 1, shape)) * 1.03
            out = np.array([(b - a)[1], -(b - a)[0]])
            out = out if (out * (a + b)).sum() > 0 else -out
            parts.quad(P(along - 0.03, *a), P(along + 0.03, *a), P(along + 0.03, *b), P(along - 0.03, *b), way(0, *out), HARNESS)
            for end in (-0.03, 0.03):
                parts.quad(P(along + end, *a), P(along + end, *b), P(along + end, *(b * 0.96)), P(along + end, *(a * 0.96)),
                           way(end), HARNESS)
    eye = np.array(HARNESS_EYE)

    def cord(points, half):
        """A square cord through places (along, across, up)."""
        for p, q in zip(points, points[1:]):
            ahead = (q - p) / np.sqrt(((q - p) ** 2).sum())
            u = np.cross(ahead, (0.0, 0.0, 1.0) if abs(ahead[2]) < 0.9 else (0.0, 1.0, 0.0))
            u = u / np.sqrt((u * u).sum())
            beam(parts, P(*p), P(*q), way(*(u * half)) * K, way(*(np.cross(ahead, u) * half)) * K, HARNESS)

    for across, up in ((-0.99, 0.0), (0.99, 0.0), (0.0, 0.84), (0.0, -0.84)):
        cord([np.array((5.25, across, up)), np.array((6.6, across * 0.86, up * 0.84)), eye], 0.018)
    sides = 16 if fine else 8
    for j in range(sides):
        a, b = 2 * np.pi * j / sides, 2 * np.pi * (j + 1) / sides
        p, q = (eye + 0.12 * np.array((0.0, np.cos(v), np.sin(v))) for v in (a, b))
        mid = way(0, np.cos((a + b) / 2), np.sin((a + b) / 2))
        beam(parts, P(*p), P(*q), way(0.035) * K, mid * 0.035 * K, HARNESS_RING)
    count = 24 if fine else 10
    points = [eye + np.array((3.4 * t, 0.7 * np.sin(t * 2.2) * t, 0.5 * np.sin(t * 5.0) * (0.3 + t))) for t in np.linspace(0, 1, count + 1)]
    cord(points, 0.032)
    for k, t in enumerate((0.3, 0.6, 0.9)):
        along, across, up = points[int(round(t * count))]
        for face in (-1.0, 1.0):
            parts.tri(P(along - 0.16, across + 0.01 * face, up + 0.02), P(along + 0.16, across + 0.01 * face, up + 0.02),
                      P(along, across + 0.01 * face, up + 0.34), way(0, face), PENNANTS[k])
        block(parts, (along - 0.045, across - 0.045, up - 0.14), (along + 0.045, across + 0.045, up - 0.05), LINE_LAMP)
        parts.lamps.append((P(along, across, up - 0.095), 0.05 * K, LINE_LAMP[2]))


def build(detail=1, sails=False, mended=False, loans=()):
    """The ark. `detail` 1 is the model; 3 has the round things rounder. With `sails` her four sails are spread
    out of the ring; `mended`, the wound is plated over and welded; `loans` are those of LOANS that have been
    brought home to her, each with what it puts on her, in any order."""
    fine = detail > 1
    parts = Parts()
    forged = "weld" in loans
    mended = mended or forged
    hull_plates(parts, mended, forged)
    for run, wide, narrow, top in HOUSES:
        house(parts, run, wide, narrow, top)
    if not mended:
        wound(parts)
    windows(parts, fine, loans)
    airlock(parts)
    ring(parts, fine, loans)
    drive(parts, fine)
    if sails:
        spread_sails(parts)
    if "chart" in loans:
        sighting_dome(parts, fine)
    if "line" in loans:
        harness(parts, fine)
    return parts


def reach(parts):
    """How far the farthest point is from the origin."""
    return A.reach(parts)


def airlock_face():
    """Where the airlock's collar is in the body's frame (see hull()), in whole units of the fight: the x of its
    face (her right), and (low, high) of y and of z."""
    k = K * BODY["body_radius"]
    return (int(round((0.95 + AIRLOCK["proud"]) * k)),
            (int(round((AIRLOCK["along"] - AIRLOCK["frame"]) * k)), int(round((AIRLOCK["along"] + AIRLOCK["frame"]) * k))),
            (int(round(-AIRLOCK["frame"] * k)), int(round(AIRLOCK["frame"] * k))))


def dock():
    """Where the tug docks, in the body's frame (see hull()): the mark its middle comes to, how it lies there (yaw,
    pitch and roll in 16-bit units from the body's own attitude: not turned at all, so its nose is to her bow, its up
    is hers and its left side, with the crew door, is to her), and the terms of having docked (content/cockpit.json's
    `dock`). The tug lies alongside her right flank at the airlock, outside every box of hers: its left side DOCK_GAP
    units off the collar's face and the middle of its crew door at the middle of the airlock. It comes up her right
    side from astern, keeping a little farther out than the mark until it is past her drive block. It has docked when its middle has been within `tolerance`
    units of the mark, its nose and its up within `lined` (2,048: 11 degrees) of the mark's and its speed at most
    `speed`, for `hold` frames; within `approach` of the mark her boxes do not keep it out (they do not touch it
    there in any case)."""
    face, (y0, y1), (z0, z1) = airlock_face()
    at = [face + DOCK_GAP + TUG["side"], (y0 + y1) // 2 - CREW_DOOR["ahead"], (z0 + z1) // 2 - CREW_DOOR["up"]]
    return {"at": at, "turn": [0, 0, 0], "tolerance": 40, "approach": 120, "speed": 2, "lined": 2048, "hold": 15}


def hull():
    """Her hit boxes as a body of the fight's space (content/cockpit.json's `hull`): boxes in the body's frame, x to
    her right, y to her bow, z up (the model's -x, z and y), in whole units of the fight, of which the model's unit
    is BODY's `body_radius`. A box is `from` (its low corner) and `size`, and `turn` where it is turned about its
    own middle (yaw, pitch, roll in 16-bit units; only rolls, about her length, are used). They follow build():
    the hull's plain length as its flanks, its back and bottom, and a box under each shoulder and over each bilge;
    the four bands; the deckhouses and the keel; the bow in three steps and her nose; the airlock's collar; the
    hub as eight sides (four slabs through her axis); the great ring as the model's own twenty straight pieces
    and its four spokes; the four housings of the sails in the ring's inner rim; and the drive, its nacelles and
    its bells as a cross of two boxes with the core as a third, turned an eighth. The wound is not open. (The
    sails spread have no boxes: the game does not draw them.)"""
    k = K * BODY["body_radius"]

    def box(middle, half, roll=0.0):
        half = [max(1, int(round(h))) for h in half]
        made = {"from": [int(round(m - h)) for m, h in zip(middle, half)], "size": [2 * h for h in half]}
        if roll:
            units = int(round(roll / 360.0 * 65536)) % 65536
            made["turn"] = [0, 0, units - 65536 if units >= 32768 else units]
        return made

    def span(a0, a1, half_across, up0, up1, across=0.0):
        """A square box from `a0` to `a1` along her, `half_across` each way about `across` (to her right) and
        from `up0` to `up1`."""
        return box((across * k, (a0 + a1) / 2 * k, (up0 + up1) / 2 * k),
                   (half_across * k, (a1 - a0) / 2 * k, (up1 - up0) / 2 * k))

    out = [span(HULL_FROM, HULL_TO, 0.95, -0.42, 0.42), span(HULL_FROM, HULL_TO, 0.62, -0.8, 0.8)]
    # (a shoulder, or a bilge: a box whose outer face is the plate, turned to lie along it)
    a, b = np.array(SECTION[3]), np.array(SECTION[4])
    long = float(np.sqrt(((b - a) ** 2).sum()))
    normal = np.array([(b - a)[1], -(b - a)[0]]) / long                    # (across to her left, up), outward
    normal = normal if (normal * (a + b)).sum() > 0 else -normal
    deep = 0.3
    for sx in (1.0, -1.0):
        for sz in (1.0, -1.0):
            n = np.array([-normal[0] * sx, abs(normal[1]) * sz])            # (to her right, up)
            mid = np.array([-(a + b)[0] / 2 * sx, (a + b)[1] / 2 * sz]) - n * deep / 2
            # (a rolled box's own up is (sin roll, cos roll) in (x, z): it is turned to face outward)
            out.append(box((mid[0] * k, (HULL_FROM + HULL_TO) / 2 * k, mid[1] * k),
                           (long / 2 * k, (HULL_TO - HULL_FROM) / 2 * k, deep / 2 * k),
                           float(np.degrees(np.arctan2(n[0], n[1])))))
    for band in BANDS:
        out.append(span(band - BAND_HALF, band + BAND_HALF, 0.95 * BAND_PROUD, -0.42 * BAND_PROUD, 0.42 * BAND_PROUD))
        out.append(span(band - BAND_HALF, band + BAND_HALF, 0.62 * BAND_PROUD, -0.8 * BAND_PROUD, 0.8 * BAND_PROUD))
    for run, wide, narrow, top in HOUSES:
        half = (wide + narrow) / 2
        out.append(span(run[0], run[1], half, min(top, 0.75 if top > 0 else -0.75), max(top, 0.75 if top > 0 else -0.75)))
    rows = [(HULL_TO, 1.0, 1.0, 0.0)] + list(BOW)
    for (a0, w0, h0, d0), (a1, w1, h1, d1) in zip(rows, rows[1:4]):
        wide, high, drop = (w0 + w1) / 2, (h0 + h1) / 2, (d0 + d1) / 2
        out.append(span(a0, a1, 0.95 * wide, -0.42 * high + drop, 0.42 * high + drop))
        out.append(span(a0, a1, 0.62 * wide, -0.8 * high + drop, 0.8 * high + drop))
    (a0, w0, h0, d0), (a1, w1, h1, d1) = BOW[2], BOW[3]
    out.append(span(a0, a1, 0.95 * (w0 + w1) / 2, -0.8 * (h0 + h1) / 2 + d1, 0.8 * (h0 + h1) / 2 + d1))
    face, (y0, y1), (z0, z1) = airlock_face()
    low = int(round(0.9 * k))
    out.append({"from": [low, y0, z0], "size": [face - low, y1 - y0, z1 - z0]})
    # The hub (eight flat sides, their corners RING's `hub` out: its faces are 0.94 of that out, and a slab is
    # half as wide as it is thick, so that its ends lie inside its neighbours).
    at = RING["along"]
    apothem = 0.94 * RING["hub"]
    for n in range(4):
        out.append(box((0, at * k, 0), (apothem * 0.5 * k, 0.65 * k, apothem * k), 90.0 - 45.0 * n))
    # The great ring, a box for each of its straight pieces.
    radius, pieces = RING["radius"], RING["pieces"]
    inner = (radius - RING["half_out"]) * np.cos(np.pi / pieces)
    outer = (radius + RING["half_out"]) * np.cos(np.pi / pieces)
    for n in range(pieces):
        phi = 2 * np.pi * (n + 0.5) / pieces
        # (a rolled box's own up is (sin roll, cos roll) in (x, z): it is turned to point outward)
        out.append(box(((inner + outer) / 2 * k * np.cos(phi), at * k, (inner + outer) / 2 * k * np.sin(phi)),
                       ((radius + RING["half_out"]) * np.sin(np.pi / pieces) * k + 1, RING["half_along"] * k,
                        (outer - inner) / 2 * k), 90.0 - np.degrees(phi)))
    r0, r1 = 0.9, radius - RING["half_out"] + 0.05
    for n in range(4):
        phi = n * np.pi / 2
        out.append(box(((r0 + r1) / 2 * k * np.cos(phi), at * k, (r0 + r1) / 2 * k * np.sin(phi)),
                       (0.09 * k, 0.11 * k, (r1 - r0) / 2 * k), 90.0 - np.degrees(phi)))
    # The sails' housings: each stands in from the ring's inner rim about its spoke's end.
    r0, r1 = radius - RING["half_out"] - STOWED["deep"], radius - RING["half_out"] + 0.03
    for n in range(4):
        phi = n * np.pi / 2
        out.append(box(((r0 + r1) / 2 * k * np.cos(phi), at * k, (r0 + r1) / 2 * k * np.sin(phi)),
                       (STOWED["half_round"] * k, STOWED["half_along"] * k, (r1 - r0) / 2 * k), 90.0 - np.degrees(phi)))
    # The drive: the nacelles and their bells, and the core between them.
    far, thick = DRIVE["off"] + DRIVE["mouth"], DRIVE["mouth"]
    out.append(span(-HALF, DRIVE["from"], far, -thick, thick))
    out.append(span(-HALF, DRIVE["from"], thick, -far, far))
    out.append(box((0, (-6.25 + DRIVE["from"]) / 2 * k, 0), (0.5 * k, (DRIVE["from"] + 6.25) / 2 * k, 0.5 * k), 45.0))
    return out


def inside(boxes, points):
    """Which of `points` (the body's frame, the fight's units) lie in one of `boxes` (as hull() gives them)."""
    points = np.asarray(points, dtype=np.float64)
    hit = np.zeros(len(points), dtype=bool)
    for one in boxes:
        half = np.array(one["size"], dtype=np.float64) / 2
        local = points - (np.array(one["from"], dtype=np.float64) + half)
        roll = one.get("turn", (0, 0, 0))[2] / 65536.0 * 2 * np.pi
        # (the box's own right is (cos roll, -sin roll) and its own up (sin roll, cos roll) in (x, z))
        right = local[:, 0] * np.cos(roll) - local[:, 2] * np.sin(roll)
        up = local[:, 0] * np.sin(roll) + local[:, 2] * np.cos(roll)
        hit |= (np.abs(right) <= half[0] + 1e-6) & (np.abs(local[:, 1]) <= half[1] + 1e-6) & (np.abs(up) <= half[2] + 1e-6)
    return hit


def coverage(parts, boxes, near=0):
    """The share of points spread over her triangles that lie in a box, or within `near` units of one."""
    tris = np.array(parts.tris)
    rnd = np.random.RandomState(7)
    area = np.sqrt((np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]) ** 2).sum(-1)) / 2
    pick = rnd.choice(len(tris), 20000, p=area / area.sum())
    u, v = rnd.rand(20000), rnd.rand(20000)
    over = u + v > 1
    u[over], v[over] = 1 - u[over], 1 - v[over]
    p = tris[pick, 0] + u[:, None] * (tris[pick, 1] - tris[pick, 0]) + v[:, None] * (tris[pick, 2] - tris[pick, 0])
    points = np.stack([-p[:, 0], p[:, 2], p[:, 1]], axis=1) * BODY["body_radius"]
    grown = [dict(b, **{"from": [v - near for v in b["from"]], "size": [v + 2 * near for v in b["size"]]}) for b in boxes]
    return float(inside(grown, points).mean())


def way_is_clear(boxes, spare=40, far=24000):
    """True if no box holds a point of the room the docked tug takes, grown by `spare` units every way (the dock's
    tolerance), or of that room carried `far` units toward her bow: the way out ahead of the docked tug."""
    x, y, z = dock()["at"]
    points = [(px, py, pz)
              for py in np.arange(y - TUG["ahead"] - spare, y + TUG["behind"] + spare + far, 48.0)
              for px in np.linspace(x - TUG["side"] - spare, x + TUG["side"] + spare, 7)
              for pz in np.linspace(z - TUG["down"] - spare, z + TUG["up"] + spare, 7)]
    return not inside(boxes, points).any()


DOCK = dock()
