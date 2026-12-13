#!/usr/bin/env python3
"""The game's tune: 48 bars in three time in D dorian, for three voices, made to loop.

    python3 tools/tune.py [out.mid]            writes music/ebb.mid, a Standard MIDI File
    python3 tools/tune.py --render [out.wav]   records the same notes on bank.py's samples
                                               into audio/ebb.wav (22,050 Hz, mono, 16 bit)
    python3 tools/tune.py --check              checks the notes and prints their counts

The MIDI file needs only the standard library; --render needs numpy. Both give the same
bytes on every run.
"""
import math
import os
import struct
import sys

sys.dont_write_bytecode = True
import wave

import bank

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MIDI = os.path.join(HERE, "..", "music", "ebb.mid")
DEFAULT_WAV = os.path.join(HERE, "..", "audio", "ebb.wav")

KEY = "D dorian"
SCALE = {2, 4, 5, 7, 9, 11, 0}       # D E F G A B C, as pitch classes
BEATS = 3                            # quarter notes to the bar
BARS = 48
DIVISION = 480                       # ticks to the quarter note
TEMPO = 486000                       # microseconds to the quarter note: 48 bars last 69.984 s
RENDER_RATE = 22050
TUNE_PEAK_DB = -12.0                 # the recording's peak, in dB of full scale

CHORD_TONES = {
    "Dm": (2, 5, 9), "G": (7, 11, 2), "C": (0, 4, 7),
    "F": (5, 9, 0), "Am": (9, 0, 4), "Em": (4, 7, 11),
}

# One chord a bar.
CHORDS = (
    "Dm G Dm C F G Am Am "       # 1-8: the figure, closing on the fifth
    "Dm G Dm C F G Am Dm "       # 9-16: its answer, closing on the key note
    "F C G Dm F C Em Am "        # 17-24: the middle, higher
    "G Dm C Am F G Am Am "       # 25-32: and its way back
    "Dm G Dm C F G Am Dm "       # 33-40: the figure again
    "G Dm G Dm F C Am Dm"        # 41-48: the close
).split()

# The upper voice: each bar's notes with their lengths in beats.
MELODY = (
    "A4:3 | B4:2 G4:1 | A4:2 F4:1 | E4:3 | F4:1 G4:1 A4:1 | B4:2 D5:1 | C5:2 B4:1 | A4:3 | "
    "F5:2 E5:1 | D5:2 B4:1 | A4:2 D5:1 | C5:2 G4:1 | A4:2 C5:1 | B4:1 C5:1 D5:1 | "
    "C5:1 A4:1 E4:1 | D4:3 | "
    "C5:3 | E5:2 D5:1 | D5:2 B4:1 | A4:3 | A4:1 C5:1 F5:1 | E5:2 G5:1 | G5:1 E5:1 B4:1 | C5:3 | "
    "D5:2 B4:1 | A4:2 F4:1 | G4:2 E4:1 | E4:3 | A4:2 C5:1 | B4:2 D5:1 | C5:2 E5:1 | E5:2 A4:1 | "
    "A4:3 | B4:2 G4:1 | A4:2 F4:1 | E4:3 | F4:1 G4:1 A4:1 | B4:2 D5:1 | C5:2 E5:1 | D5:3 | "
    "D5:2 B4:1 | A4:3 | G4:2 B4:1 | A4:3 | A4:2 F4:1 | G4:2 E4:1 | C5:1 A4:1 E4:1 | D4:3"
)

# The lowest voice: one note a bar.
BASS = (
    "D3 G2 D3 C3 F2 G2 A2 A2 "
    "D3 G2 D3 E3 F3 G3 A3 D3 "
    "F3 C3 B2 D3 F3 C3 E3 A2 "
    "G2 D3 C3 A2 F2 G2 A2 A2 "
    "D3 G2 D3 C3 F2 G2 A2 D3 "
    "G2 D3 B2 D3 F3 C3 A2 D3"
).split()

# Where each voice may go (MIDI keys), the ranges of singers.
RANGES = {"upper": (60, 81), "middle": (53, 72), "lower": (38, 62)}   # C4-A5, F3-C5, D2-D4

# The voices' channels, their presets in the bank, how hard their keys are struck and where
# they sit from left (0) to right (127). One strength for all three: the balance is in the
# bank's samples, so it does not depend on how a player turns strength into loudness.
VOICES = (
    {"name": "upper", "channel": 0, "program": 0, "velocity": 84, "pan": 64},
    {"name": "middle", "channel": 1, "program": 1, "velocity": 80, "pan": 76},
    {"name": "lower", "channel": 2, "program": 2, "velocity": 84, "pan": 56},
)
EBB_BANK = 1             # the bank (controller 0) of the Ebb instruments in music/ebb.sf2
ARTICULATION = 24        # ticks of a note left silent before the next
LAST_BAR_SOUNDS = 2      # beats the last bar's notes are held: the rest lets them die away

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def key_of(name):
    """The MIDI key of a note such as `D4` (middle C is C4, key 60)."""
    return 12 * (int(name[1:]) + 1) + NAMES[name[0]]


def upper_voice():
    """(start in beats, length in beats, key) of each note of the upper voice."""
    notes = []
    bars = [bar.split() for bar in MELODY.split("|")]
    assert len(bars) == BARS, len(bars)
    for index, bar in enumerate(bars):
        at = 0
        for note in bar:
            name, length = note.split(":")
            notes.append((index * BEATS + at, int(length), key_of(name)))
            at += int(length)
        assert at == BEATS, f"bar {index + 1} has {at} beats"
    return notes


def lower_voice():
    assert len(BASS) == BARS
    return [(index * BEATS, BEATS, key_of(name)) for index, name in enumerate(BASS)]


def middle_voice(upper, lower):
    """The figure between the two: a rest on the first beat, then two notes of the bar's
    chord, the pair that lies between the outer voices and moves least from the last."""
    notes = []
    last = 57
    low, high = RANGES["middle"]
    for bar in range(BARS):
        tones = CHORD_TONES[CHORDS[bar]]
        floor = lower[bar][2]
        ceiling = min(key for start, _, key in upper if bar * BEATS <= start < (bar + 1) * BEATS)
        within = [k for k in range(max(low, floor + 3), min(high, ceiling - 1) + 1)
                  if k % 12 in tones]
        assert within, f"bar {bar + 1} has no room for the middle voice"
        third = tones[1]
        best = None
        for first in within:
            for second in within:
                if first == second and len(within) > 1:
                    continue
                cost = abs(first - last) + abs(second - first)
                if third not in (first % 12, second % 12):
                    cost += 3
                if second < first:
                    cost += 1
                choice = (cost, first, second)
                if best is None or choice < best:
                    best = choice
        _, first, second = best
        notes.append((bar * BEATS + 1, 1, first))
        notes.append((bar * BEATS + 2, 1, second))
        last = second
    return notes


def voices():
    upper = upper_voice()
    lower = lower_voice()
    return {"upper": upper, "middle": middle_voice(upper, lower), "lower": lower}


def timed(notes):
    """(start tick, end tick, key) of each note, as it is played."""
    out = []
    last_bar = (BARS - 1) * BEATS
    for start, length, key in notes:
        end = (start + length) * DIVISION - ARTICULATION
        if start + length > last_bar + LAST_BAR_SOUNDS:
            end = (last_bar + LAST_BAR_SOUNDS) * DIVISION
        on = start * DIVISION
        if end > on:
            out.append((on, end, key))
    return out


def strength(voice, start_tick):
    """How hard a note is struck: the first beat of a bar a little more, the middle
    section (bars 17 to 32) a little more again."""
    velocity = voice["velocity"]
    if start_tick % (BEATS * DIVISION) == 0:
        velocity += 4
    if 16 * BEATS * DIVISION <= start_tick < 32 * BEATS * DIVISION:
        velocity += 4
    return velocity


# ---- the MIDI file ----

def quantity(value):
    """A variable-length quantity."""
    out = [value & 0x7F]
    value >>= 7
    while value:
        out.append((value & 0x7F) | 0x80)
        value >>= 7
    return bytes(reversed(out))


def track(events, end):
    """A track chunk of (tick, order, bytes) events, ending at `end`."""
    body = b""
    now = 0
    for tick, _, data in sorted(events):
        body += quantity(tick - now) + data
        now = tick
    body += quantity(end - now) + b"\xff\x2f\x00"
    return b"MTrk" + struct.pack(">I", len(body)) + body


def meta(kind, data):
    return bytes((0xFF, kind)) + quantity(len(data)) + data


def midi_bytes():
    end = BARS * BEATS * DIVISION
    all_voices = voices()
    tracks = [track([
        (0, 0, meta(0x03, b"The Long Ebb")),
        (0, 1, meta(0x01, KEY.encode("ascii"))),
        (0, 2, meta(0x58, bytes((BEATS, 2, 24, 8)))),
        (0, 3, meta(0x59, bytes((0, 0)))),
        (0, 4, meta(0x51, struct.pack(">I", TEMPO)[1:])),
    ], end)]
    for voice in VOICES:
        channel = voice["channel"]
        events = [
            (0, 0, meta(0x03, voice["name"].encode("ascii"))),
            # (The Ebb instruments are on bank 1 of the game's bank; bank 0 is General MIDI.)
            (0, 1, bytes((0xB0 | channel, 0, EBB_BANK))),
            (0, 1.5, bytes((0xC0 | channel, voice["program"]))),
            (0, 2, bytes((0xB0 | channel, 10, voice["pan"]))),
        ]
        for on, off, key in timed(all_voices[voice["name"]]):
            events.append((on, 4, bytes((0x90 | channel, key, strength(voice, on)))))
            events.append((off, 3, bytes((0x80 | channel, key, 64))))
        tracks.append(track(events, end))
    header = b"MThd" + struct.pack(">IHHH", 6, 1, len(tracks), DIVISION)
    return header + b"".join(tracks)


# ---- the checks ----

def check():
    """Checks the notes as far as rules can: the scale, the ranges, the voices' order, fifths
    and octaves in parallel between the outer voices, the chords and the close. Returns the
    faults found."""
    faults = []
    all_voices = voices()
    for name, notes in all_voices.items():
        low, high = RANGES[name]
        for start, _, key in notes:
            bar = start // BEATS + 1
            if key % 12 not in SCALE:
                faults.append(f"{name}, bar {bar}: key {key} is outside {KEY}")
            if not low <= key <= high:
                faults.append(f"{name}, bar {bar}: key {key} is outside {low} to {high}")
    upper, middle, lower = all_voices["upper"], all_voices["middle"], all_voices["lower"]

    def sounding(notes, beat):
        for start, length, key in notes:
            if start <= beat < start + length:
                return key
        return None

    # The order of the voices, on every beat.
    for beat in range(BARS * BEATS):
        top, mid, low = sounding(upper, beat), sounding(middle, beat), sounding(lower, beat)
        if mid is not None and not low < mid < top:
            faults.append(f"bar {beat // BEATS + 1}: the middle voice crosses another")
        if not low < top:
            faults.append(f"bar {beat // BEATS + 1}: the outer voices cross")

    # Fifths and octaves in parallel between the outer voices, the loop's join included.
    pairs = [(sounding(upper, beat), sounding(lower, beat)) for beat in range(BARS * BEATS)]
    pairs.append(pairs[0])
    for beat in range(1, len(pairs)):
        (top_a, low_a), (top_b, low_b) = pairs[beat - 1], pairs[beat]
        if top_a == top_b or low_a == low_b:
            continue
        for interval, what in ((7, "fifths"), (0, "octaves")):
            if (top_a - low_a) % 12 == interval and (top_b - low_b) % 12 == interval:
                faults.append(f"bar {(beat % (BARS * BEATS)) // BEATS + 1}: {what} in parallel "
                              "between the outer voices")

    # The chords: the bass and the first note of each bar belong to the bar's chord, and a
    # note of the upper voice outside it is reached by step and left by step, or is the next
    # note come early.
    for index, (start, length, key) in enumerate(upper):
        bar = start // BEATS
        tones = CHORD_TONES[CHORDS[bar]]
        if key % 12 in tones:
            continue
        before = upper[index - 1][2]
        after = upper[(index + 1) % len(upper)][2]
        stepwise = abs(key - before) <= 2 and abs(after - key) <= 2
        early = after == key
        if start % BEATS == 0 or not (stepwise or early):
            faults.append(f"upper, bar {bar + 1}: key {key} does not fit {CHORDS[bar]}")
    for bar in range(BARS):
        if lower[bar][2] % 12 not in CHORD_TONES[CHORDS[bar]]:
            faults.append(f"lower, bar {bar + 1}: the bass does not fit {CHORDS[bar]}")
        for start, _, key in middle:
            if start // BEATS == bar and key % 12 not in CHORD_TONES[CHORDS[bar]]:
                faults.append(f"middle, bar {bar + 1}: key {key} does not fit {CHORDS[bar]}")

    # The close: the fifth's chord, then the key's, with the bass falling from A to D and
    # the upper voice from E to D, both ending on the key note.
    if CHORDS[-2:] != ["Am", "Dm"]:
        faults.append("the last two bars are not the close A minor to D minor")
    if lower[-2][2] % 12 != 9 or lower[-1][2] % 12 != 2:
        faults.append("the bass does not close from A to D")
    if upper[-2][2] % 12 != 4 or upper[-1][2] % 12 != 2:
        faults.append("the upper voice does not close from E to D")
    return faults


def report():
    all_voices = voices()
    names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    print(f"key: {KEY}; {BARS} bars of {BEATS}; "
          f"{BARS * BEATS * TEMPO / 1e6:.3f} s at {60e6 / TEMPO:.2f} quarter notes a minute")
    total = [0] * 12
    for name, notes in all_voices.items():
        counts = [0] * 12
        for _, _, key in notes:
            counts[key % 12] += 1
            total[key % 12] += 1
        keys = [key for _, _, key in notes]
        shown = " ".join(f"{names[c]}:{counts[c]}" for c in range(12) if counts[c])
        print(f"{name}: {len(notes)} notes, keys {min(keys)} to {max(keys)}; {shown}")
    print("all: " + " ".join(f"{names[c]}:{total[c]}" for c in range(12) if total[c]))
    outside = sum(total[c] for c in range(12) if c not in SCALE)
    print(f"notes outside the scale: {outside}")


# ---- the recording ----

def render():
    """The tune recorded on the bank's samples with the bank's envelopes: 16-bit frames."""
    import numpy as np

    frames = int(round(BARS * BEATS * TEMPO / 1e6 * RENDER_RATE))
    mix = np.zeros(frames + RENDER_RATE)
    seconds_a_tick = TEMPO / 1e6 / DIVISION
    all_voices = voices()
    for voice in VOICES:
        instrument = bank.INSTRUMENTS[voice["program"]]
        wave_, loop_start, loop_end = bank.sample_of(instrument)
        table = np.array(wave_ + [wave_[-1]])
        loop = loop_end - loop_start
        attack = instrument["attack"]
        sustain_db = -instrument["sustain_cb"] / 10.0
        decay_rate = 100.0 / instrument["decay"]        # dB a second
        release_rate = 100.0 / instrument["release"]
        for on, off, key in timed(all_voices[voice["name"]]):
            held = (off - on) * seconds_a_tick
            start = int(round(on * seconds_a_tick * RENDER_RATE))
            # (the level when the key is let go, then the fall to 100 dB below it)
            level_at_off = max(sustain_db, -decay_rate * max(0.0, held - attack))
            tail = (100.0 + level_at_off) / release_rate
            count = int((held + tail) * RENDER_RATE) + 1
            t = np.arange(count) / RENDER_RATE
            step = (bank.key_frequency(key) / bank.key_frequency(instrument["root"])
                    * bank.SAMPLE_RATE / RENDER_RATE)
            position = np.arange(count) * step
            past = position >= loop_end
            position[past] = loop_start + np.mod(position[past] - loop_start, loop)
            whole = position.astype(np.int64)
            part = position - whole
            sound = table[whole] * (1.0 - part) + table[whole + 1] * part
            level = np.maximum(sustain_db, -decay_rate * np.maximum(0.0, t - attack))
            level = np.where(t > held, level_at_off - release_rate * (t - held), level)
            gain = 10.0 ** (level / 20.0)
            gain = np.where(t < attack, t / attack, gain)
            if held < attack:
                gain = np.where(t > held, (held / attack) * 10.0 ** (-release_rate * (t - held) / 20.0), gain)
            gain = np.where(level <= -100.0, 0.0, gain)
            struck = (strength(voice, on) / 127.0) ** 2
            mix[start:start + count] += sound * gain * struck
    assert not np.any(mix[frames:]), "the tune still sounds at its end"
    mix = mix[:frames]
    mix *= 10.0 ** (TUNE_PEAK_DB / 20.0) / np.max(np.abs(mix))
    return np.round(mix * 32767.0).astype("<i2").tobytes()


def main(argv):
    arguments = argv[1:]
    if arguments and arguments[0] == "--check":
        report()
        faults = check()
        for fault in faults:
            print("FAULT: " + fault)
        return 1 if faults else 0
    faults = check()
    if faults:
        print("\n".join(faults), file=sys.stderr)
        return 1
    if arguments and arguments[0] == "--render":
        out = arguments[1] if len(arguments) > 1 else DEFAULT_WAV
        os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
        data = render()
        with wave.open(out, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RENDER_RATE)
            f.writeframes(data)
        print(f"{os.path.relpath(out)}: {len(data) // 2 / RENDER_RATE:.3f} s")
        return 0
    out = arguments[0] if arguments else DEFAULT_MIDI
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    data = midi_bytes()
    with open(out, "wb") as f:
        f.write(data)
    print(f"{os.path.relpath(out)}: {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
