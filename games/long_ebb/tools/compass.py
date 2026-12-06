"""Draws the dials of the tug's cockpit. The Ebb clock: a round dial whose needle goes once round in
the forty days of the run, as a sheet of frames to lay over each other (its face, 64 needles, its
lamp), the plate its words are written on, and the empty seat shown when no clock is fitted; the
frames of the star compass the sheet was first made for (its dark face, its stowed needle and its
bead) are kept in it. The two gauges (the thrusters and the working parts): a smaller dial in the
same style, a needle that sweeps three quarters of a turn, and a face for each.

    compass.py <game dir>                 # pictures/compass_sheet.png, compass.cuts.json, gauge_sheet.png, gauge.cuts.json
    compass.py <game dir> --check         # exits 1 if the four files are not what this would write
    compass.py <game dir> --sheet <png>   # a contact sheet of every frame and state, to look at

Everything is drawn here, from shapes and the palette alone (no renders, no chance: two runs give
the same bytes). A frame is 64 x 64 units of the 960 x 540 screens, clear (entry 0) where it shows
what lies under it; tools/compass.md says how the frames are chosen and laid. Needs numpy, scipy
and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy.ndimage import binary_dilation

import quantise as Q

P = Q.pal()

FRAME = 64                   # a frame's side
FINE = 6                     # each pixel is drawn as FINE x FINE samples and averaged
NEEDLES = 64                 # needle frames in a whole turn, the first straight up, clockwise
ELEVATIONS = 9               # places of the elevation bead: 0 lowest, 4 level, 8 highest
BEAD_STEP = 10.5             # degrees along the slot between two places of the bead
CLOCK_DAYS = 40              # the days the clock's face is marked in: day 0 straight up, clockwise
CLOCK_RED = 30               # the day its red zone begins (the Ebb's last quarter)
STOWED_AT = 225.0            # where the needle lies when no destination is chosen, degrees clockwise from up
COLUMNS = 16
SHEET = (COLUMNS * FRAME, 5 * FRAME)
STRIP = (88, 22)             # the plate
WELL = (4, 2, 80, 18)        # its black well, in the plate
MIDDLE = FRAME / 2.0
OUTER, BEZEL_IN, FACE = 31.0, 25.5, 25.5
SLOT = (26.7, 30.6, 47.0)    # the bead's slot in the bezel: from, to (radii) and half its arc in degrees
BEAD_AT, PIP_AT = 28.7, 27.8
LIGHT = (-0.52, -0.62, 0.59)  # from the cabin lamp: up and to the left, towards the eye
RAMPS = ("grey", "steel", "glow", "ice", "go", "stop", "mark")
FACE_DITHER = 0.0            # the clock's and the thrusters' faces are not stirred: flat colours, clean edges


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, int(step)))


def shade(name, step):
    """A ramp's colour at a step that need not be whole (0 to 1 each of red, green, blue)."""
    first, count = P["ramps"][name]
    step = np.clip(np.asarray(step, dtype=np.float32), 0, count - 1)
    cols = np.array(P["colours"][first:first + count], dtype=np.float32) / 255.0
    low = np.floor(step).astype(np.int32)
    high = np.minimum(low + 1, count - 1)
    part = (step - low)[..., None]
    return cols[low] * (1 - part) + cols[high] * part


class Canvas:
    """A frame being drawn: colour and cover for every sample, with where each sample is from the
    middle (dx, dy), how far (r) and at what angle clockwise from straight up (degrees, -180 to 180)."""

    def __init__(self, frame=FRAME):
        self.frame = frame
        n = frame * FINE
        at = (np.arange(n, dtype=np.float32) + 0.5) / FINE - frame / 2.0
        self.dx, self.dy = np.meshgrid(at, at)
        self.r = np.hypot(self.dx, self.dy)
        self.angle = np.degrees(np.arctan2(self.dx, -self.dy))
        self.rgb = np.zeros((n, n, 3), dtype=np.float32)
        self.cover = np.zeros((n, n), dtype=np.float32)

    def paint(self, mask, colour, strength=1.0):
        colour = np.broadcast_to(np.asarray(colour, dtype=np.float32), self.rgb.shape)
        if strength >= 1.0:
            self.rgb[mask] = colour[mask]
            self.cover[mask] = 1.0
        else:
            self.rgb[mask] = self.rgb[mask] * (1 - strength) + colour[mask] * strength

    def along(self, degrees):
        """How far each sample is along a line from the middle at that angle, and to its right."""
        s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
        return self.dx * s - self.dy * c, self.dx * c + self.dy * s

    def disc(self, radius, degrees, size):
        s, c = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
        return np.hypot(self.dx - radius * s, self.dy + radius * c) <= size

    def entries(self, dither=0.0, outline=False):
        """The frame as palette entries: averaged, put on the palette, clear where less than half
        covered, and (for what lies over the face) with a black line round it."""
        n = self.frame
        rgb = self.rgb.reshape(n, FINE, n, FINE, 3).mean(axis=(1, 3))
        cover = self.cover.reshape(n, FINE, n, FINE).mean(axis=(1, 3))
        solid = cover >= 0.5
        rgb = rgb / np.maximum(cover, 1e-6)[..., None]
        idx = Q.quantise(rgb, Q.entries(P, RAMPS), dither, p=P)
        idx[~solid] = 0
        if outline:
            idx[binary_dilation(solid, np.ones((3, 3), dtype=bool)) & ~solid] = ramp("grey", 0)
        return idx


def stamp(idx, x, y, rows, entry):
    """Sets the pixels a small drawing names ('#') to a palette entry, its corner at (x, y): for marks that
    are to be sharp at the frame's own size."""
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                idx[y + j, x + i] = entry


# The numerals of the faces: five pixels high.
DIGITS = {
    "0": ("###", "# #", "# #", "# #", "###"),
    "1": (" #", "##", " #", " #", " #"),
    "2": ("###", "  #", "###", "#  ", "###"),
    "3": ("###", "  #", " ##", "  #", "###"),
    "4": ("# #", "# #", "###", "  #", "  #"),
}


def numeral(idx, text, x, y, entry):
    """Writes a number with its left top corner at (x, y), a pixel between its digits."""
    for ch in text:
        stamp(idx, x, y, DIGITS[ch], entry)
        x += len(DIGITS[ch][0]) + 1


def clock_frame(day):
    """The needle frame the game shows on a day (as the layout's gauge works it out)."""
    return (day * (NEEDLES - 1) * 2 + CLOCK_DAYS) // (2 * CLOCK_DAYS)


def clock_angle(day):
    """Where the needle points on a day, in degrees clockwise from straight up."""
    return clock_frame(day) * 360.0 / NEEDLES


def clock_face():
    """The Ebb clock without its needle: a brass bezel round a dark glass, a tick for every day of the
    forty where the needle stands on that day (longer every fifth, longest every tenth, with its number),
    a red zone over the last ten days, and the lamp's seat at the top."""
    c = Canvas()
    c.paint(c.r <= OUTER + 0.6, shade("grey", 0))
    safe = bezel(c, OUTER, BEZEL_IN, 9, 15, 30)
    c.paint((c.r > BEZEL_IN) & (c.r <= BEZEL_IN + 0.9), shade("glow", 6))
    # the glass: darkest under the bezel's lit side, where the bezel's shadow falls
    glass = c.r <= FACE
    shadow = np.clip((c.r - 17) / 8.5, 0, 1) * np.clip((c.dx * LIGHT[0] + c.dy * LIGHT[1]) / safe, 0, 1)
    c.paint(glass, shade("steel", 2.6 - 1.2 * c.r / FACE - 1.4 * shadow))
    # the red zone: a band inside the rim from the day it begins to a little past the last, and the glass
    # under it darkened to red as far in as the numbers
    turn = c.angle % 360.0
    red = (turn >= clock_angle(CLOCK_RED) - 1.2) & (turn <= clock_angle(CLOCK_DAYS) + 1.6)
    c.paint(glass & red & (c.r > 10.5) & (c.r <= 20.6), shade("stop", 0), 0.75)
    c.paint(glass & red & (c.r > 20.6) & (c.r <= 24.9), shade("stop", 3))
    c.paint(glass & red & (c.r > 20.6) & (c.r <= 21.4), shade("stop", 5))
    # the scale's line round the other days
    c.paint(glass & ~red & (c.r > 24.0) & (c.r <= 24.9), shade("ice", 7))
    for day in range(CLOCK_DAYS + 1):
        u, v = c.along(clock_angle(day))
        late = day >= CLOCK_RED
        if day % 10 == 0:
            inner, half, colour = 19.4, 0.8, shade("ice", 15)
        elif day % 5 == 0:
            inner, half, colour = 21.4, 0.62, shade("ice", 15) if late else shade("ice", 13)
        else:
            inner, half, colour = 22.9, 0.5, shade("stop", 7) if late else shade("ice", 11)
        if day in (0, CLOCK_DAYS):
            half = 0.6  # (the first and the last day stand side by side at the top)
        c.paint(glass & (u >= inner) & (u <= 24.9) & (np.abs(v) <= half), colour)
    # the lamp's seat, dark
    c.paint(c.disc(PIP_AT, 0, 3.2), shade("grey", 0))
    c.paint(c.disc(PIP_AT, 0, 2.3), shade("go", 1))
    idx = c.entries(dither=FACE_DITHER)
    white, pale = ramp("ice", 15), ramp("stop", 7)
    numeral(idx, "0", 34, 14, white)
    numeral(idx, "10", 42, 30, white)
    numeral(idx, "20", 29, 44, white)
    numeral(idx, "30", 15, 30, pale)
    numeral(idx, "40", 22, 14, pale)
    return idx


def face_dim():
    """The star compass's dial with no destination, without its needle: a brass bezel round a dark glass,
    the ticks engraved on it, the gate at the top, the arc of the half astern, the lamp's seat, the bead's
    slot and the peg the stowed needle lies against, all dark."""
    c = Canvas()
    c.paint(c.r <= OUTER + 0.6, shade("grey", 0))
    # the bezel: a rounded band, lit from the lamp
    band = (c.r > BEZEL_IN) & (c.r <= OUTER)
    across = np.clip((c.r - (OUTER + BEZEL_IN) / 2) / ((OUTER - BEZEL_IN) / 2), -1, 1)
    safe = np.maximum(c.r, 1e-3)
    nx, ny, nz = across * c.dx / safe * 0.9, across * c.dy / safe * 0.9, np.sqrt(1 - 0.81 * across * across)
    light = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    gloss = np.clip(light - 0.86, 0, 1) * 30
    c.paint(band, shade("glow", 4 + 8 * light + gloss * 0.3))
    c.paint((c.r > BEZEL_IN) & (c.r <= BEZEL_IN + 0.9), shade("glow", 3))
    # the glass: darkest under the bezel's lit side, where the bezel's shadow falls
    glass = c.r <= FACE
    shadow = np.clip((c.r - 17) / 8.5, 0, 1) * np.clip((c.dx * LIGHT[0] + c.dy * LIGHT[1]) / safe, 0, 1)
    c.paint(glass, shade("grey", 1.3 - 0.8 * shadow))
    # the half astern: an arc inside the rim
    c.paint((c.r > 23.6) & (c.r <= 25.0) & (np.abs(c.angle) > 101), shade("stop", 0))
    for k in range(1, 16):
        degrees = k * 22.5
        u, v = c.along(degrees)
        if k % 4 == 0:
            inner, half, colour = 18.6, 0.8, shade("grey", 6)
        elif k % 2 == 0:
            inner, half, colour = 20.4, 0.62, shade("grey", 5)
        else:
            inner, half, colour = 22.0, 0.5, shade("grey", 4)
        if 6 <= k <= 10:
            colour = shade("stop", 1)
        c.paint(glass & (u >= inner) & (u <= 24.4 if not 6 <= k <= 10 else u <= 23.4) & (np.abs(v) <= half), colour)
    for degrees in (-10.0, 10.0):
        u, v = c.along(degrees)
        c.paint(glass & (u >= 18.4) & (u <= 24.6) & (np.abs(v) <= 0.85), shade("go", 1))
    # the glass's shine
    c.paint(glass & (c.r > 15.5) & (c.r <= 20.5) & (c.angle > -76) & (c.angle < -24), shade("grey", 6), 0.2)
    # the bead's slot, with a notch either side of its middle
    low, high, arc = SLOT
    c.paint((c.r >= low) & (c.r <= high) & (np.abs(c.angle - 90) <= arc), shade("grey", 0))
    u, v = c.along(90.0)
    c.paint((np.abs(v) <= 0.6) & (((u > BEZEL_IN) & (u < low)) | ((u > high) & (u <= OUTER))), shade("grey", 7))
    # the lamp's seat, dark
    c.paint(c.disc(PIP_AT, 0, 3.2), shade("grey", 0))
    c.paint(c.disc(PIP_AT, 0, 2.3), shade("go", 0))
    c.paint(c.disc(23.2, STOWED_AT, 1.4), shade("grey", 8))  # the peg the stowed needle lies against
    return c.entries(dither=0.02)


def needle(degrees, stowed=False):
    """The needle at an angle clockwise from straight up, with its hub: pale gold at every angle (the red
    of the last days is the face's, not the needle's), or grey when `stowed`. Each flank of the blade is
    lit or not by the lamp."""
    c = Canvas()
    u, v = c.along(degrees)
    blade = (u >= 3) & (u <= 21.6) & (np.abs(v) <= np.maximum(2.5 * (21.6 - u) / 18.6, 0.6))
    tail = (u >= -7.5) & (u < 3) & (np.abs(v) <= 1.5 + (u + 7.5) / 10.5 * 1.0)
    s, co = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
    faces_lamp = (co * LIGHT[0] + s * LIGHT[1]) * np.where(v >= 0, 1.0, -1.0) > 0
    bright, dull, hub = ((shade("grey", 9), shade("grey", 6), 11) if stowed else
                         (shade("glow", 31), shade("glow", 22), 21))
    body = blade | tail
    c.paint(body & faces_lamp, bright)
    c.paint(body & ~faces_lamp, dull)
    c.paint(c.r <= 3.4, shade("glow", hub))
    c.paint(np.hypot(c.dx + 0.8, c.dy + 0.9) <= 1.3, shade("glow", hub + 7))
    c.paint(c.r <= 0.9, shade("glow", 5))
    return c.entries(outline=True)


def pip():
    """The lamp at the top, lit."""
    c = Canvas()
    c.paint(c.disc(PIP_AT, 0, 4.2), shade("go", 3))
    c.paint(c.disc(PIP_AT, 0, 3.1), shade("go", 6))
    s = c.disc(PIP_AT, 0, 3.1) & (np.hypot(c.dx + 0.7, c.dy + PIP_AT + 0.7) <= 1.5)
    c.paint(s, shade("go", 7))
    return c.entries()


def bead(place):
    """The elevation bead in its slot: green when level, yellow off level, red at the slot's ends."""
    c = Canvas()
    step = place - ELEVATIONS // 2
    colour = shade("go", 6) if step == 0 else shade("stop", 6) if abs(step) == ELEVATIONS // 2 else shade("mark", 0)
    c.paint(c.disc(BEAD_AT, 90.0 - step * BEAD_STEP, 2.3), colour)
    return c.entries()


def bezel(c, outer, inner, low, span, gloss=0.0):
    """Paints a rounded brass band between two radii, lit from the lamp: the `glow` ramp from `low` up
    by `span`."""
    band = (c.r > inner) & (c.r <= outer)
    across = np.clip((c.r - (outer + inner) / 2) / ((outer - inner) / 2), -1, 1)
    safe = np.maximum(c.r, 1e-3)
    nx, ny, nz = across * c.dx / safe * 0.9, across * c.dy / safe * 0.9, np.sqrt(1 - 0.81 * across * across)
    light = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    c.paint(band, shade("glow", low + span * light + np.clip(light - 0.86, 0, 1) * gloss))
    return safe


def socket():
    """The compass's seat with no compass in it: the bezel left dark on the dash, and inside it the empty
    housing, its wall lit where the lamp reaches in, the four lugs the instrument was bolted to, the plug
    that fed it and two leads cut short. No glass, no ticks, no needle, no lamp."""
    c = Canvas()
    c.paint(c.r <= OUTER + 0.6, shade("grey", 0))
    safe = bezel(c, OUTER, BEZEL_IN, 3, 7)
    c.paint((c.r > BEZEL_IN) & (c.r <= BEZEL_IN + 0.9), shade("glow", 2))
    # the housing's wall, seen inside the bezel: lit on the side away from the lamp
    inside = c.r <= BEZEL_IN
    faces = np.clip(-(c.dx * LIGHT[0] + c.dy * LIGHT[1]) / safe, 0, 1)
    c.paint(inside & (c.r > 20.5), shade("grey", 1.2 + 4.5 * faces))
    c.paint(inside & (c.r > 20.5) & (c.r <= 21.3), shade("grey", 0))
    # its floor, the lugs and their empty threads, the plug and its pins
    c.paint(c.r <= 20.5, shade("grey", 1.4 - 0.9 * np.clip((c.dx * LIGHT[0] + c.dy * LIGHT[1]) / 20.5, 0, 1)))
    for degrees in (45.0, 135.0, 225.0, 315.0):
        c.paint(c.disc(15.2, degrees, 3.3), shade("grey", 5))
        c.paint(c.disc(15.2, degrees, 2.4), shade("grey", 7))
        c.paint(c.disc(15.2, degrees, 1.3), shade("grey", 0))
    c.paint((np.abs(c.dx) <= 7.5) & (np.abs(c.dy) <= 5.2), shade("grey", 0))
    plug = (np.abs(c.dx) <= 6.5) & (np.abs(c.dy) <= 4.2)
    c.paint(plug, shade("steel", 4))
    c.paint(plug & (c.dy < -3.2), shade("steel", 7))
    for k in range(4):
        c.paint((np.abs(c.dx - (-4.5 + 3 * k)) <= 0.75) & (np.abs(c.dy) <= 1.8), shade("glow", 14))
    for side, col, step in ((-1.0, "stop", 3), (1.0, "ice", 6)):
        u, v = c.along(180.0 + side * 28.0)
        c.paint((u >= 5.5) & (u <= 13.0) & (np.abs(v + side) <= 0.7), shade(col, step))
    return c.entries(dither=0.02)


# The gauges: frames of 36 x 36, a needle of 24 places over 270 degrees (the first lowest on the left), and a
# face for each of the two dials.
GAUGE = 36
GAUGE_NEEDLES, GAUGE_COLUMNS, GAUGE_SWEEP = 24, 8, 270.0
GAUGE_SHEET = (GAUGE_COLUMNS * GAUGE, 4 * GAUGE)
GAUGE_OUTER, GAUGE_GLASS, GAUGE_REACH = 17.3, 13.4, 11.6
GAUGE_FACES = ("thrusters", "integrity")


def gauge_angle(k):
    """Where needle frame k points, in degrees clockwise from straight up."""
    return -GAUGE_SWEEP / 2 + GAUGE_SWEEP * k / (GAUGE_NEEDLES - 1)


# The thrusters' glyph, under the hub: four nozzles round a middle, one for each way the tug is pushed.
THRUSTERS_GLYPH = ("    #    ",
                   "   ###   ",
                   "         ",
                   " #  #  # ",
                   "## ### ##",
                   " #  #  # ",
                   "         ",
                   "   ###   ",
                   "    #    ")
# The bands of the thrusters' face, one for each quarter of its reading (an axis at its whole force is two of
# them): green, brighter green, amber, deep amber.
THRUSTERS_BANDS = (("go", 3), ("go", 5), ("glow", 23), ("glow", 17))


def gauge_face(kind):
    """A gauge's face, lit, in the clock's style: a brass bezel round dark glass, ticks round three
    quarters of it, and its mark under the hub. `thrusters` has a white tick where the needle rests (low on
    the left), a band from green to amber in four parts, a tick between each two, and the four-way glyph;
    `integrity` has a red zone over its first fifth (few parts left working), a green one over its last,
    and a plate with a bolt."""
    c = Canvas(GAUGE)
    c.paint(c.r <= GAUGE_OUTER + 0.5, shade("grey", 0))
    safe = bezel(c, GAUGE_OUTER, GAUGE_GLASS, 9, 15, 30)
    c.paint((c.r > GAUGE_GLASS) & (c.r <= GAUGE_GLASS + 0.7), shade("glow", 6))
    glass = c.r <= GAUGE_GLASS
    shadow = np.clip((c.r - 8) / 5.4, 0, 1) * np.clip((c.dx * LIGHT[0] + c.dy * LIGHT[1]) / safe, 0, 1)
    c.paint(glass, shade("steel", 2.6 - 1.2 * c.r / GAUGE_GLASS - 1.4 * shadow))
    rim = glass & (c.r > 11.0) & (c.r <= 12.7)
    low, high = -GAUGE_SWEEP / 2, GAUGE_SWEEP / 2
    if kind == "thrusters":
        wide = glass & (c.r > 9.6) & (c.r <= 12.0)
        parts = len(THRUSTERS_BANDS)
        for k, (name, step) in enumerate(THRUSTERS_BANDS):
            c.paint(wide & (c.angle >= low + GAUGE_SWEEP * k / parts) &
                    (c.angle <= low + GAUGE_SWEEP * (k + 1) / parts), shade(name, step))
        for k in range(parts + 1):
            u, v = c.along(low + GAUGE_SWEEP * k / parts)
            rest = k == 0
            c.paint(glass & (u >= (8.0 if rest else 8.8)) & (u <= (13.0 if rest else 12.0)) & (np.abs(v) <= (1.1 if rest else 0.6)),
                    shade("ice", 15 if rest else 13))
        idx = c.entries(dither=FACE_DITHER)
        stamp(idx, GAUGE // 2 - 4, GAUGE // 2 + 4, THRUSTERS_GLYPH, ramp("ice", 12))
        return idx
    c.paint(rim & (c.angle >= low) & (c.angle <= low + 0.2 * GAUGE_SWEEP), shade("stop", 4))
    c.paint(rim & (c.angle >= high - 0.2 * GAUGE_SWEEP) & (c.angle <= high), shade("go", 4))
    for k in range(11):
        u, v = c.along(low + GAUGE_SWEEP * k / 10)
        major = k % 5 == 0
        c.paint(glass & (u >= (8.6 if major else 9.8)) & (u <= 12.7) & (np.abs(v) <= (0.75 if major else 0.5)),
                shade("ice", 14 if major else 10))
    c.paint(glass & (np.abs(c.dx) <= 3.2) & (np.abs(c.dy - 8.0) <= 2.4), shade("ice", 11))
    c.paint(glass & (np.abs(c.dx) <= 2.2) & (np.abs(c.dy - 8.0) <= 1.4), shade("steel", 3))
    c.paint(glass & (np.hypot(c.dx, c.dy - 8.0) <= 0.8), shade("ice", 13))
    c.paint(glass & (c.r > 7.6) & (c.r <= 10.2) & (c.angle > -70) & (c.angle < -30), shade("ice", 10), 0.25)
    return c.entries(dither=0.02)


def gauge_needle(degrees):
    """A gauge's needle and hub: pale gold, with the black line round it."""
    c = Canvas(GAUGE)
    u, v = c.along(degrees)
    blade = (u >= 1.5) & (u <= GAUGE_REACH) & (np.abs(v) <= np.maximum(1.75 * (GAUGE_REACH - u) / 10.0, 0.55))
    tail = (u >= -4.0) & (u < 1.5) & (np.abs(v) <= 1.1)
    s, co = math.sin(math.radians(degrees)), math.cos(math.radians(degrees))
    faces_lamp = (co * LIGHT[0] + s * LIGHT[1]) * np.where(v >= 0, 1.0, -1.0) > 0
    c.paint((blade | tail) & faces_lamp, shade("glow", 31))
    c.paint((blade | tail) & ~faces_lamp, shade("glow", 22))
    c.paint(c.r <= 2.2, shade("glow", 21))
    c.paint(np.hypot(c.dx + 0.5, c.dy + 0.5) <= 0.9, shade("glow", 28))
    return c.entries(outline=True)


def build_gauges():
    """The gauges' sheet and the record of its cuts."""
    sheet = np.zeros((GAUGE_SHEET[1], GAUGE_SHEET[0]), dtype=np.uint8)
    cuts = {}
    for k in range(GAUGE_NEEDLES):
        x, y = (k % GAUGE_COLUMNS) * GAUGE, (k // GAUGE_COLUMNS) * GAUGE
        sheet[y:y + GAUGE, x:x + GAUGE] = gauge_needle(gauge_angle(k))
        cuts["needle_%d" % k] = [x, y, GAUGE, GAUGE]
    row = (GAUGE_NEEDLES // GAUGE_COLUMNS) * GAUGE
    for at, kind in enumerate(GAUGE_FACES):
        sheet[row:row + GAUGE, at * GAUGE:(at + 1) * GAUGE] = gauge_face(kind)
        cuts["face_" + kind] = [at * GAUGE, row, GAUGE, GAUGE]
    record = {
        "about": "The gauges' frames in pictures/gauge_sheet.png: cuts are [x, y, width, height] in the sheet's "
                 "pixels, which are units of a 960 x 540 screen. tools/compass.md says how a needle is chosen.",
        "sheet": "gauge_sheet", "size": list(GAUGE_SHEET), "frame": [GAUGE, GAUGE],
        "needles": GAUGE_NEEDLES, "columns": GAUGE_COLUMNS, "sweep": GAUGE_SWEEP,
        "entries": sorted(int(v) for v in np.unique(sheet)), "cuts": cuts,
    }
    return sheet, record


def gauge_dial(gauges, cuts, kind, k):
    """A gauge as the game lays it: its face, then needle k."""
    def cut(name):
        x, y, w, h = cuts[name]
        return gauges[y:y + h, x:x + w]
    out = cut("face_" + kind).copy()
    over(out, cut("needle_%d" % k))
    return out


def strip(lit):
    """The plate for the compass's words: a brass rim round a plain black well."""
    w, h = STRIP
    out = np.zeros((h, w), dtype=np.uint8)
    out[:, :] = ramp("grey", 0)
    base = 17 if lit else 9
    out[1:h - 1, 1:w - 1] = ramp("glow", base)
    out[1, 1:w - 1] = out[1:h - 1, 1] = ramp("glow", base + (7 if lit else 3))
    out[h - 2, 1:w - 1] = out[1:h - 1, w - 2] = ramp("glow", base - 6)
    x, y, ww, hh = WELL
    out[y - 1:y + hh + 1, x - 1:x + ww + 1] = ramp("glow", base - 8)
    out[y:y + hh, x:x + ww] = ramp("grey", 0)
    for cx, cy in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        out[cy, cx] = 0
    return out


def build():
    """The sheet's entries and the record of its cuts."""
    sheet = np.zeros((SHEET[1], SHEET[0]), dtype=np.uint8)
    cuts = {}

    def put(name, column, row, piece, dx=0, dy=0):
        x, y = column * FRAME + dx, row * FRAME + dy
        h, w = piece.shape
        assert not sheet[y:y + h, x:x + w].any(), name
        sheet[y:y + h, x:x + w] = piece
        cuts[name] = [x, y, w, h]

    for k in range(NEEDLES):
        put("needle_%d" % k, k % COLUMNS, k // COLUMNS, needle(k * 360.0 / NEEDLES))
    put("face", 0, 4, clock_face())
    put("face_dim", 1, 4, face_dim())
    put("needle_stowed", 2, 4, needle(STOWED_AT, stowed=True))
    put("pip", 3, 4, pip())
    for e in range(ELEVATIONS):
        put("elevation_%d" % e, 4 + e, 4, bead(e))
    put("strip", 13, 4, strip(True))
    put("strip_dim", 13, 4, strip(False), dy=STRIP[1] + 2)
    put("socket", 15, 4, socket())
    used = sorted(int(v) for v in np.unique(sheet))
    record = {
        "about": "The Ebb clock's frames (and the star compass's) in pictures/compass_sheet.png: cuts are [x, y, width, height] in the "
                 "sheet's pixels, which are units of a 960 x 540 screen. tools/compass.md says how they are chosen.",
        "sheet": "compass_sheet", "size": list(SHEET), "frame": [FRAME, FRAME],
        "needles": NEEDLES, "days": CLOCK_DAYS, "red_from": CLOCK_RED, "elevations": ELEVATIONS, "level": ELEVATIONS // 2,
        "strip": {"size": list(STRIP), "well": list(WELL)},
        "entries": used, "cuts": cuts,
    }
    return sheet, record


def record_text(record):
    return json.dumps(record, indent=1) + "\n"


def over(under, piece, x=0, y=0):
    h, w = piece.shape
    part = under[y:y + h, x:x + w]
    part[piece != 0] = piece[piece != 0]


def dial(sheet, cuts, needle_name, lit=True, lamp=False, elevation=None):
    """The big dial as it is laid: the face (the clock's, or the compass's dark one), the compass's bead,
    the needle, the lamp."""
    def cut(name):
        x, y, w, h = cuts[name]
        return sheet[y:y + h, x:x + w]
    out = cut("face" if lit else "face_dim").copy()
    if elevation is not None:
        over(out, cut("elevation_%d" % elevation))
    over(out, cut(needle_name))
    if lamp:
        over(out, cut("pip"))
    return out


def contact_sheet(game, sheet, record, gauges, gauge_record, path):
    """Every needle frame on the clock's face at three times its size, the states (the empty seat, the
    compass's dark dial, then the clock on every fifth day, its lamp lit in the red zone), the two gauges at
    every place of their needle, the frames at their own size on the dash's paint, and the dials laid on the
    cockpit's picture where places.py puts them: with a clock fitted, and with none."""
    from PIL import Image
    import places
    cuts = record["cuts"]
    pad, big = 4, 3
    cell = FRAME + pad
    rows = NEEDLES // COLUMNS + 1
    width = COLUMNS * cell * big + pad * big
    ground = ramp("paint", 7)
    top = np.full((rows * cell + pad, COLUMNS * cell + pad), ground, dtype=np.uint8)
    for k in range(NEEDLES):
        over(top, dial(sheet, cuts, "needle_%d" % k), pad + (k % COLUMNS) * cell, pad + (k // COLUMNS) * cell)
    y = pad + (NEEDLES // COLUMNS) * cell
    x0, y0, w, h = cuts["socket"]
    states = [sheet[y0:y0 + h, x0:x0 + w], dial(sheet, cuts, "needle_stowed", lit=False, elevation=ELEVATIONS // 2)]
    states += [dial(sheet, cuts, "needle_%d" % clock_frame(day), lamp=day >= CLOCK_RED)
               for day in range(0, CLOCK_DAYS + 1, 5)]
    for i, d in enumerate(states):
        over(top, d, pad + i * cell, y)
    for i, name in enumerate(("strip", "strip_dim")):
        x0, y0, w, h = cuts[name]
        over(top, sheet[y0:y0 + h, x0:x0 + w], pad + len(states) * cell, y + i * (h + 4))
    top = np.repeat(np.repeat(top, big, 0), big, 1)
    small = np.full((2 * cell + pad, width), ground, dtype=np.uint8)
    for k in range(NEEDLES):
        over(small, dial(sheet, cuts, "needle_%d" % k), pad + (k % 32) * cell, pad + (k // 32) * cell)
    for i, d in enumerate(states):
        if pad + (32 + i) * cell + FRAME <= width:
            over(small, d, pad + (32 + i) * cell, pad)
    # the gauges: every needle on each face, at three times their size and at their own
    gcuts = gauge_record["cuts"]
    gcell = GAUGE + pad
    gtop = np.full((len(GAUGE_FACES) * gcell + pad, width // big), ground, dtype=np.uint8)
    for row, kind in enumerate(GAUGE_FACES):
        for k in range(GAUGE_NEEDLES):
            over(gtop, gauge_dial(gauges, gcuts, kind, k), pad + k * gcell, pad + row * gcell)
    gbig = np.repeat(np.repeat(gtop, big, 0), big, 1)
    gsmall = np.pad(gtop, ((0, 0), (0, width - gtop.shape[1])), constant_values=ground)
    parts = [top, gbig, small, gsmall]
    if places.NEXT_IS_LIVE:
        L = places.COCKPIT
        cockpit = Q.read_indexed(os.path.join(game, "pictures", "cockpit.png"))

        def panel(fitted):
            c = cockpit.copy()
            x0, y0, w, h = cuts["socket"]
            over(c, dial(sheet, cuts, "needle_%d" % clock_frame(12)) if fitted else sheet[y0:y0 + h, x0:x0 + w],
                 *L["compass"][:2])
            x0, y0, w, h = cuts["strip" if fitted else "strip_dim"]
            over(c, sheet[y0:y0 + h, x0:x0 + w], *L["compass_plate"][:2])
            over(c, gauge_dial(gauges, gcuts, "thrusters", 11 if fitted else 0), *L["gauge_speed"][:2])
            over(c, gauge_dial(gauges, gcuts, "integrity", 21 if fitted else 6), *L["gauge_integrity"][:2])
            return np.repeat(np.repeat(c[366:540, 0:260], 3, 0), 3, 1)

        mock = np.concatenate([panel(True), panel(False)], axis=1)
        parts.append(np.pad(mock, ((0, 0), (0, max(0, width - mock.shape[1]))), constant_values=ground)[:, :width])
    whole = np.concatenate(parts, axis=0)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(Q.to_rgb(whole, P)).save(path)


def main():
    game = sys.argv[1]
    sheet, record = build()
    gauges, gauge_record = build_gauges()
    made = (("compass_sheet.png", "compass.cuts.json", sheet, record),
            ("gauge_sheet.png", "gauge.cuts.json", gauges, gauge_record))
    if "--sheet" in sys.argv:
        contact_sheet(game, sheet, record, gauges, gauge_record, sys.argv[sys.argv.index("--sheet") + 1])
        return
    if "--check" in sys.argv:
        ok = True
        for picture, cuts, entries, rec in made:
            picture, cuts = os.path.join(game, "pictures", picture), os.path.join(game, "pictures", cuts)
            ok = (ok and os.path.isfile(picture) and os.path.isfile(cuts) and
                  np.array_equal(Q.read_indexed(picture), entries))
            if ok:
                with open(cuts) as f:
                    ok = f.read() == record_text(rec)
        print("the dials' sheets and cuts are %s" % ("as written" if ok else "not what compass.py writes"))
        sys.exit(0 if ok else 1)
    for picture, cuts, entries, rec in made:
        Q.write_indexed(os.path.join(game, "pictures", picture), entries, P)
        with open(os.path.join(game, "pictures", cuts), "w", newline="\n") as f:
            f.write(record_text(rec))


if __name__ == "__main__":
    main()
