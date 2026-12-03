#!/usr/bin/env python3
"""Writes the game's nine sound effects into audio/*.wav: 22,050 Hz, mono, 16 bit.

    python3 tools/sfx.py [name ...] [--out directory]

Each is built from sines and from noise of a fixed seed, shaped by envelopes and simple
filters, then set to a peak of -6 dB of full scale with short fades at both ends. Needs
numpy. The same bytes come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(HERE, "..", "audio")

RATE = 22050
PEAK_DB = -6.0
FADE_IN = 0.002      # seconds
FADE_OUT = 0.012

# Pitches of D dorian, so the effects sit with the tune.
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


def lance():
    """The tug's gun: a falling beam with a hiss at its start."""
    t = seconds(0.34)
    beam = sweep(t, 2100.0, 260.0, 1.6) + 0.45 * sweep(t, 4200.0, 520.0, 1.6)
    hiss = filtered(noise(len(t), 11), 3200.0, 1.2, "band") * decay(t, 0.09)
    return (beam * decay(t, 0.44) + 0.5 * hiss) * (1.0 - np.exp(-t / 0.002))


def hit_taken():
    """A blow on the tug's own hull: a thud, a rattle of plate, and noise."""
    t = seconds(0.46)
    thud = sweep(t, 110.0, 42.0, 2.0) * decay(t, 0.35)
    plate = sum(a * np.sin(2.0 * np.pi * f * t) * decay(t, d)
                for f, a, d in ((317.0, 0.5, 0.30), (523.0, 0.35, 0.22), (811.0, 0.25, 0.16),
                                (1289.0, 0.15, 0.10)))
    crunch = filtered(noise(len(t), 23), 1500.0, 0.8, "low") * decay(t, 0.14)
    return 0.8 * thud + 1.0 * plate + 0.9 * crunch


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


EFFECTS = {
    "lance": lance,
    "hit_taken": hit_taken,
    "hit_given": hit_given,
    "explosion": explosion,
    "launch": launch,
    "hail": hail,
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
    out = DEFAULT_OUT
    if "--out" in arguments:
        at = arguments.index("--out")
        out = arguments[at + 1]
        del arguments[at:at + 2]
    names = arguments or list(EFFECTS)
    os.makedirs(out, exist_ok=True)
    for name in names:
        data = finished(EFFECTS[name]())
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
