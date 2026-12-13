#!/usr/bin/env python3
"""Writes the game's earlier sound effects: 22,050 Hz, mono, 16 bit.

    python3 tools/sfx.py [name ...] --out directory

Retired: the effects the game ships are made from tools/sfx_design/ (see tools/audio.md). This script still
writes the earlier set, the one the redesign replaced, for comparison, but only into a directory given with
`--out`: it no longer writes into audio/, where its files would replace the shipped ones and fail the ledger.

Each is built from sines and from noise of a fixed seed, shaped by envelopes and simple
filters, then set to a peak of -6 dB of full scale with short fades at both ends. The four
sounds of the drive (its spin-up, its steady note, its spin-down, and the first two in one
file) are made together and share one gain, so that they join without a step. Needs numpy.
The same bytes come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
EARLIER_NOT_HERE = os.path.join(HERE, "..", "audio")   # (where the shipped effects are)

RATE = 22050
PEAK_DB = -6.0
FADE_IN = 0.002      # seconds
FADE_OUT = 0.012

# Pitches of D dorian, so the effects sit with the tune.
F2, A2 = 87.307, 110.0
D5, E5, F5, A5, D6, E6 = 587.330, 659.255, 698.456, 880.0, 1174.659, 1318.510


def seconds(length):
    """The times of the frames of a sound of this length."""
    return np.arange(int(round(length * RATE))) / RATE


def noise(count, seed):
    """White noise within -1 to 1: a mixing of each frame's number with the seed, so it does
    not depend on any library's generator."""
    mask = (1 << 64) - 1
    out = np.empty(count)
    for i in range(count):
        x = (i + 1 + seed * 0x9E3779B97F4A7C15) & mask
        x = ((x ^ (x >> 30)) * 0xBF58476D1CE4E5B9) & mask
        x = ((x ^ (x >> 27)) * 0x94D049BB133111EB) & mask
        x ^= x >> 31
        out[i] = (x >> 11) / float(1 << 52) - 1.0
    return out


def sweep(t, start, end, curve=1.0):
    """A sine whose pitch goes from `start` to `end` Hz over the sound (by octaves; `curve`
    above 1 moves most of the change to the start)."""
    span = t[-1] if len(t) > 1 else 1.0
    place = 1.0 - (1.0 - t / span) ** curve
    frequency = start * (end / start) ** place
    return np.sin(2.0 * np.pi * np.cumsum(frequency) / RATE)


def filtered(signal, cutoff, resonance=0.7, kind="low"):
    """A two-pole filter whose cutoff (Hz, one number or one a frame) may move."""
    cutoffs = np.broadcast_to(np.asarray(cutoff, dtype=float), signal.shape)
    out = np.empty_like(signal)
    low = band = 0.0
    damping = 1.0 / resonance
    for i in range(len(signal)):
        f = 2.0 * math.sin(math.pi * min(cutoffs[i], RATE / 6.5) / RATE)
        low += f * band
        high = signal[i] - low - damping * band
        band += f * high
        out[i] = low if kind == "low" else band if kind == "band" else high
    return out


def decay(t, time):
    """A fall to a thousandth (60 dB) in `time` seconds."""
    return np.exp(-6.908 * t / time)


def shaped(signal, drive):
    """The sound pressed against a soft limit, so that its loud start is dense and not a spike
    (`drive` is how far the largest frame is pushed into it)."""
    return np.tanh(signal * (drive / np.max(np.abs(signal))))


def lance():
    """The tug's gun: a low thump with a bright crack on it, a short falling body and a tail."""
    t = seconds(0.50)
    thump = sweep(t, 150.0, 42.0, 2.0) * decay(t, 0.38)
    crack = filtered(noise(len(t), 11), 3000.0, 0.9, "high") * decay(t, 0.05) \
        + 0.8 * filtered(noise(len(t), 13), 1800.0, 1.2, "band") * decay(t, 0.16)
    turn = 2.0 * np.pi * np.cumsum(1200.0 * (140.0 / 1200.0) ** (1.0 - (1.0 - t / t[-1]) ** 2.2)) / RATE
    body = (np.sin(turn) + 0.5 * np.sin(2.0 * turn) + 0.33 * np.sin(3.0 * turn)) * decay(t, 0.42)
    tail = filtered(noise(len(t), 17), 1800.0 * np.exp(-t / 0.2) + 250.0, 0.8, "low") * decay(t, 1.0)
    return shaped(1.0 * thump + 1.3 * crack + 1.0 * body + 1.0 * tail, 2.2) \
        * (1.0 - np.exp(-t / 0.0015))


def blaster():
    """A craft's blasters (a hornet's): a quick falling zap with a low knock under it."""
    t = seconds(0.26)
    turn = 2.0 * np.pi * np.cumsum(1700.0 * (380.0 / 1700.0) ** (1.0 - (1.0 - t / t[-1]) ** 2.0)) / RATE
    zap = (np.sin(turn) + np.sin(3.0 * turn) / 3.0 + np.sin(5.0 * turn) / 5.0) * decay(t, 0.36)
    knock = sweep(t, 190.0, 75.0, 2.0) * decay(t, 0.26)
    tick = filtered(noise(len(t), 71), 3500.0, 0.9, "high") * decay(t, 0.02)
    return shaped(0.8 * zap + 0.8 * knock + 0.5 * tick, 1.3) * (1.0 - np.exp(-t / 0.0015))


def struck(t, start, tones):
    """Dull tones struck together at `start` seconds: each is (Hz, loudness, seconds to die)."""
    local = np.maximum(t - start, 0.0)
    on = t >= start
    return sum(a * np.sin(2.0 * np.pi * f * local) * decay(local, d) for f, a, d in tones) * on


def bump():
    """Two hulls touching: a low knock, a dull ring of plate well below a clink, and a rumble."""
    t = seconds(0.60)
    boom = sweep(t, 74.0, 40.0, 1.8) * decay(t, 0.75)
    knock = sweep(t, 120.0, 62.0, 2.5) * decay(t, 0.22)
    clang = struck(t, 0.0, ((137.0, 0.5, 0.70), (139.5, 0.3, 0.70), (193.0, 0.4, 0.55),
                            (271.0, 0.3, 0.42), (349.0, 0.2, 0.30), (443.0, 0.12, 0.20)))
    rumble = filtered(noise(len(t), 73), 700.0 * np.exp(-t / 0.08) + 180.0, 0.7, "low") \
        * decay(t, 0.50)
    return shaped(1.0 * boom + 0.7 * knock + 0.8 * clang + 1.6 * rumble, 1.5) \
        * (1.0 - np.exp(-t / 0.003))


def bump_heavy():
    """Two massive hulls ramming: a deep boom that falls, a second blow as they settle, a dull
    groan of plate and a crunch that darkens."""
    t = seconds(1.05)
    boom = sweep(t, 66.0, 30.0, 1.6) * decay(t, 1.15)
    knock = sweep(t, 105.0, 48.0, 2.5) * decay(t, 0.28)
    local = np.maximum(t - 0.11, 0.0)
    second = np.sin(2.0 * np.pi * np.cumsum(38.0 + 30.0 * np.exp(-local / 0.05)) / RATE) \
        * decay(local, 0.5) * (1.0 - np.exp(-local / 0.004)) * (t >= 0.11)
    clang = struck(t, 0.0, ((97.0, 0.5, 0.85), (99.2, 0.35, 0.85), (143.0, 0.45, 0.65),
                            (146.5, 0.25, 0.65), (211.0, 0.35, 0.60), (289.0, 0.28, 0.45),
                            (367.0, 0.2, 0.34), (478.0, 0.12, 0.24)))
    crunch = filtered(noise(len(t), 79), 1300.0 * np.exp(-t / 0.14) + 170.0, 0.7, "low") \
        * decay(t, 0.85)
    return shaped(1.0 * boom + 0.8 * knock + 0.5 * second + 0.9 * clang + 2.0 * crunch, 2.0) \
        * (1.0 - np.exp(-t / 0.003))


def hit_taken():
    """A blow on the tug's own hull: a dull heavy thud, a knock and a short crunch of dark noise.
    Nothing in it rings."""
    t = seconds(0.32)
    thud = sweep(t, 104.0, 44.0, 2.2) * decay(t, 0.34)
    knock = sweep(t, 320.0, 140.0, 3.0) * decay(t, 0.10)
    cutoff = 500.0 * np.exp(-t / 0.05) + 240.0
    crunch = filtered(filtered(noise(len(t), 23), cutoff, 0.7, "low"), cutoff, 0.7, "low") \
        * decay(t, 0.14)
    body = filtered(filtered(noise(len(t), 29), 330.0, 1.6, "band"), 520.0, 0.7, "low") \
        * decay(t, 0.11)
    return shaped(0.7 * thud + 1.2 * knock + 4.0 * crunch + 6.0 * body, 1.8) \
        * (1.0 - np.exp(-t / 0.002))


def hit_given():
    """A shot landing on another ship: a short bright crack and a ping."""
    t = seconds(0.22)
    crack = filtered(noise(len(t), 37), 2600.0, 0.9, "high") * decay(t, 0.10)
    ping = (np.sin(2.0 * np.pi * 1480.0 * t) + 0.4 * np.sin(2.0 * np.pi * 2217.0 * t)) \
        * decay(t, 0.28)
    return 0.6 * crack + ping


def explosion():
    """A ship breaking up: noise that darkens as it dies, over a falling boom."""
    t = seconds(1.60)
    cutoff = 3000.0 * np.exp(-t / 0.5) + 160.0
    roar = filtered(noise(len(t), 41), cutoff, 0.9, "low") * decay(t, 2.6)
    crackle = filtered(noise(len(t), 43), 1500.0, 0.7, "high") * decay(t, 0.25) \
        * (noise(len(t), 47) > 0.6)
    boom = sweep(t, 85.0, 30.0, 1.5) * decay(t, 2.0)
    return (roar + 0.15 * crackle + 0.5 * boom) * (1.0 - np.exp(-t / 0.004))


def launch():
    """A craft or a hail buoy leaving the tug: a rush that rises and is gone."""
    t = seconds(0.80)
    place = t / t[-1]
    rush = filtered(noise(len(t), 53), 350.0 * (2800.0 / 350.0) ** place, 2.5, "band")
    tone = sweep(t, 110.0, 440.0)
    swell = 0.05 + 0.95 * np.sin(np.pi * np.minimum(1.0, place / 0.85) * 0.5) ** 2
    cut = np.where(place > 0.85, np.cos((place - 0.85) / 0.15 * np.pi / 2.0) ** 2, 1.0)
    return (rush + 0.35 * tone) * swell * cut


def chirp(t, start, frequency, length):
    """A short note from `start` seconds, with a soft start and a quick fall."""
    local = t - start
    on = (local >= 0.0) & (local < length)
    shape = np.where(on, (1.0 - np.exp(-np.maximum(local, 0.0) / 0.003))
                     * np.exp(-6.908 * np.maximum(local, 0.0) / length), 0.0)
    return np.sin(2.0 * np.pi * frequency * local) * shape


def hail():
    """The hail's chirp: three quick rising notes."""
    t = seconds(0.42)
    return chirp(t, 0.00, A5, 0.14) + chirp(t, 0.09, D6, 0.14) + chirp(t, 0.18, E6, 0.24)


def klaxon():
    """The alarm of a fleet near: one low electric buzz that whoops up a third and holds, cut
    off short, and a gap after it (it is sounded again every second). The buzz is a pulse wave
    built from its harmonics, each weighed by where it lies among three fixed bands, so the
    colour sweeps as the pitch climbs."""
    t = seconds(0.62)
    place = 1.0 - (1.0 - np.minimum(t / 0.20, 1.0)) ** 2
    hz = F2 * (A2 / F2) ** place
    turn = 2.0 * np.pi * np.cumsum(hz) / RATE
    out = np.zeros(len(t))
    for k in range(1, int(5200.0 / A2) + 1):
        f = k * hz
        weight = 0.15 / (1.0 + f / 400.0)
        for centre, width, much in ((880.0, 140.0, 1.0), (1540.0, 220.0, 2.0), (2500.0, 400.0, 1.2)):
            weight = weight + much * np.exp(-0.5 * ((f - centre) / width) ** 2)
        out += np.sin(np.pi * k * 0.30) / k * weight * np.cos(k * turn)
    return out * (1.0 - np.exp(-t / 0.003)) * np.minimum(1.0, np.maximum(0.59 - t, 0.0) / 0.02)


def menu_move():
    """Moving along a menu: one soft tick."""
    t = seconds(0.07)
    return chirp(t, 0.0, E5, 0.07) + 0.3 * chirp(t, 0.0, 2.0 * E5, 0.04)


def menu_confirm():
    """Choosing: two notes, a fifth apart, rising."""
    t = seconds(0.22)
    return chirp(t, 0.00, D5, 0.10) + chirp(t, 0.07, A5, 0.15) \
        + 0.25 * chirp(t, 0.07, 2.0 * A5, 0.10)


def bell(t, start, frequency, length):
    """A struck note with two upper partials that die sooner."""
    return chirp(t, start, frequency, length) + 0.4 * chirp(t, start, 2.0 * frequency, length * 0.6) \
        + 0.2 * chirp(t, start, 3.0 * frequency, length * 0.35)


def deal():
    """A deal struck: the key's chord, bottom to top, left to ring."""
    t = seconds(1.00)
    return bell(t, 0.00, D5, 1.00) + bell(t, 0.10, F5, 0.90) + bell(t, 0.20, A5, 0.80) \
        + bell(t, 0.30, D6, 0.70)


# --- The drive -------------------------------------------------------------------------
# One steady note, and the way up to it and down from it. The note is D3 as near as whole
# frames allow (150 frames a cycle: 147 Hz) with a quieter D2 under it, so every cycle is
# alike and the steady note's loop holds a whole number of everything in it.

DRIVE_CYCLE = 150                       # frames in a cycle of the steady note
DRIVE_HZ = RATE / DRIVE_CYCLE           # 147 Hz
DRIVE_LOOP = 240 * DRIVE_CYCLE          # 36,000 frames: 1.633 s
DRIVE_UP = 3 * RATE                     # 66,150 frames: 3.000 s (a whole count of ms)
DRIVE_DOWN = int(1.8 * RATE)            # 39,690 frames: 1.800 s
DRIVE_PULSES = 8                        # swells of loudness in the loop (4.9 a second)
DRIVE_PARTIALS = (1.0, 0.55, 0.38, 0.20, 0.14, 0.08, 0.05, 0.03)
DRIVE_SUB = 0.5                         # the octave below
DRIVE_SECOND = 0.25                     # a second voice, one cycle a loop sharper (7 cents)
DRIVE_BREATH = 0.05                     # noise about 900 Hz
DRIVE_SEED = 61

_drive = {}


def drive_breath():
    """The loop's noise: filtered twice round, so that its end runs into its start."""
    raw = noise(DRIVE_LOOP, DRIVE_SEED)
    twice = filtered(np.concatenate((raw, raw)), 900.0, 1.5, "band")
    return twice[DRIVE_LOOP:]


def drive_tone(cycles, place, level, bright, pulse_turns, pulse_depth, breath):
    """The drive's sound. `cycles` is how many cycles of the note have gone by at each frame
    and `place` the frame's number counted from the loop's start (below zero before it), which
    carries what must stay in step with the loop: the second voice's lead and the noise.
    `bright` (0 to 1) lets the upper partials in; `pulse_turns` counts the swells gone by."""
    turn = 2.0 * np.pi * cycles
    lead = 2.0 * np.pi * place / DRIVE_LOOP
    out = DRIVE_SUB * np.sin(0.5 * turn)
    for k, amount in enumerate(DRIVE_PARTIALS, start=1):
        share = amount * bright ** (k - 1)
        out = out + share * (np.sin(k * turn)
                             + DRIVE_SECOND * np.sin(k * (turn + lead) + 0.9 * k * k))
    out = out + DRIVE_BREATH * bright * bright * breath[np.mod(place, DRIVE_LOOP)]
    swell = 1.0 - pulse_depth * (0.5 - 0.5 * np.cos(2.0 * np.pi * pulse_turns))
    return out * swell * level


def drive_parts():
    """The three sounds before their gain: the way up, the loop and the way down."""
    if _drive:
        return _drive
    breath = drive_breath()
    pulse_hz = DRIVE_PULSES * RATE / DRIVE_LOOP

    # The steady note: a whole number of cycles of every part of it.
    place = np.arange(DRIVE_LOOP)
    _drive["drive_loop"] = drive_tone(place / DRIVE_CYCLE, place, 1.0, 1.0,
                                      DRIVE_PULSES * place / DRIVE_LOOP, 0.07, breath)

    # The way up: from 49 Hz (an octave and a fifth below) the pitch rises fast and settles at
    # 2.58 s, wavering by up to 1.2 per cent at 5.5 Hz on the way; the loudness and the
    # brightness rise with it, and the swells quicken from 2.2 a second and grow shallow. A
    # soft drum stroke starts it. The last 0.42 s is the steady note. Cycles and swells are
    # counted back from the end, so that what follows the last frame is the loop's first.
    t = np.arange(DRIVE_UP) / RATE
    x = np.minimum(1.0, t / 2.58)
    rise = 1.0 - (1.0 - x) ** 2.2
    waver = 0.012 * np.sin(2.0 * np.pi * 5.5 * t) * np.sin(np.pi * x) ** 0.5 * (x < 1.0)
    hz = DRIVE_HZ * 2.0 ** (-1.585 * (1.0 - rise)) * (1.0 + waver)
    cycles = -(np.cumsum(hz[::-1])[::-1]) / RATE
    swells_hz = 2.2 + (pulse_hz - 2.2) * rise
    pulse_turns = -(np.cumsum(swells_hz[::-1])[::-1]) / RATE
    level = (1.0 - np.exp(-t / 0.05)) * (0.30 + 0.70 * (x * x * (3.0 - 2.0 * x)))
    level = np.where(x < 1.0, level, 1.0)
    up = drive_tone(cycles, np.arange(DRIVE_UP) - DRIVE_UP, level, 0.35 + 0.65 * rise,
                    pulse_turns, 0.07 + 0.33 * (1.0 - rise), breath)
    stroke = np.sin(2.0 * np.pi * np.cumsum(45.0 + 30.0 * np.exp(-t / 0.08)) / RATE) \
        * decay(t, 0.9) * (1.0 - np.exp(-t / 0.004))
    _drive["drive_spin_up"] = up + 0.8 * stroke

    # The way down, from the loop's first frame: the pitch falls to 56 Hz, slowly at first, the
    # upper partials go, the swells slow to 2 a second and deepen, and the loudness falls away.
    t = np.arange(DRIVE_DOWN) / RATE
    x = t / (DRIVE_DOWN / RATE)
    hz = DRIVE_HZ * 2.0 ** (-1.4 * x ** 1.6)
    cycles = (np.cumsum(hz) - hz[0]) / RATE
    swells_hz = pulse_hz + (2.0 - pulse_hz) * x
    pulse_turns = (np.cumsum(swells_hz) - swells_hz[0]) / RATE
    _drive["drive_spin_down"] = drive_tone(cycles, np.arange(DRIVE_DOWN),
                                           np.cos(0.5 * np.pi * x) ** 1.6, 1.0 - 0.7 * x ** 0.7,
                                           pulse_turns, 0.07 + 0.25 * x, breath)
    return _drive


def drive_frames(name):
    """One of the drive's sounds as frames: all share the gain that sets the loudest of them
    to the peak. The way up fades in over 2 ms, the way down ends on zero, and the joins (the
    way up's end, the loop's two ends, the way down's start) are left as they are."""
    parts = drive_parts()
    gain = 10.0 ** (PEAK_DB / 20.0) / max(np.max(np.abs(part)) for part in parts.values())
    fade = int(FADE_IN * RATE)
    up = parts["drive_spin_up"].copy()
    up[:fade] *= np.arange(fade) / fade
    down = parts["drive_spin_down"].copy()
    fade = int(FADE_OUT * RATE)
    down[-fade:] *= np.arange(fade, 0, -1) / fade
    down[-1] = 0.0
    signal = {"drive_spin_up": up, "drive_loop": parts["drive_loop"], "drive_spin_down": down,
              "drive_run": np.concatenate((up, parts["drive_loop"]))}[name]
    return np.round(signal * gain * 32767.0).astype("<i2").tobytes()


DRIVE = ("drive_spin_up", "drive_loop", "drive_spin_down", "drive_run")


EFFECTS = {
    "lance": lance,
    "hit_taken": hit_taken,
    "hit_given": hit_given,
    "explosion": explosion,
    "launch": launch,
    "hail": hail,
    "klaxon": klaxon,
    "blaster": blaster,
    "bump": bump,
    "bump_heavy": bump_heavy,
    "menu_move": menu_move,
    "menu_confirm": menu_confirm,
    "deal": deal,
}


def finished(signal):
    """The sound with its mean taken off, faded at both ends and set to the peak: frames."""
    signal = signal - np.mean(signal)
    fade_in = int(FADE_IN * RATE)
    fade_out = int(FADE_OUT * RATE)
    signal[:fade_in] *= np.arange(fade_in) / fade_in
    signal[-fade_out:] *= np.arange(fade_out, 0, -1) / fade_out
    signal[-1] = 0.0
    signal = signal * (10.0 ** (PEAK_DB / 20.0) / np.max(np.abs(signal)))
    return np.round(signal * 32767.0).astype("<i2").tobytes()


def main(argv):
    arguments = argv[1:]
    if "--out" not in arguments:
        print("tools/sfx.py makes the earlier effects, which the game no longer ships: give --out a directory "
              "of its own (tools/sfx_design/ makes the shipped ones)", file=sys.stderr)
        return 2
    at = arguments.index("--out")
    out = arguments[at + 1]
    del arguments[at:at + 2]
    if os.path.realpath(out) == os.path.realpath(EARLIER_NOT_HERE):
        print("not into audio/: the shipped effects are there", file=sys.stderr)
        return 2
    names = arguments or list(EFFECTS) + list(DRIVE)
    os.makedirs(out, exist_ok=True)
    for name in names:
        data = drive_frames(name) if name in DRIVE else finished(EFFECTS[name]())
        path = os.path.join(out, name + ".wav")
        with wave.open(path, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RATE)
            f.writeframes(data)
        print(f"{os.path.relpath(path)}: {len(data) // 2 / RATE:.3f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
