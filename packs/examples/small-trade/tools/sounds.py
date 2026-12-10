"""Writes the pack's sounds into audio/*.wav with the Python standard library alone (math and wave).

    python3 tools/sounds.py [<out folder>]

11,025 Hz, mono, 16 bit. Each sound is a few sines with an envelope; none uses a random number, so the
same bytes come out on every run.

    lamp_song.wav     the title's tune: a slow arpeggio of D minor pentatonic, built to loop without a click
    menu_move.wav     a short tick when the choice moves
    menu_confirm.wav  two rising notes when a choice is taken
    deal.wav          three coins' notes when a deal is struck
"""
import math
import os
import struct
import sys
import wave

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 11025

D3, F3, G3, A3, C4, D4, F4, G4, A4, C5, D5, E5, A5 = (146.83, 174.61, 196.00, 220.00, 261.63, 293.66, 349.23,
                                                       392.00, 440.00, 523.25, 587.33, 659.25, 880.00)


def tone(frequency, seconds, level, attack=0.01, decay=3.0, harmonics=((1, 1.0), (2, 0.25), (3, 0.08))):
    """A plucked note: its harmonics, a short attack and an exponential decay."""
    count = int(seconds * RATE)
    out = []
    for i in range(count):
        t = i / RATE
        envelope = min(1.0, t / attack) * math.exp(-decay * t) * min(1.0, (seconds - t) / 0.02)
        value = sum(weight * math.sin(2 * math.pi * frequency * k * t) for k, weight in harmonics)
        out.append(level * envelope * value)
    return out


def mix(parts, length):
    """Adds sounds, each starting at its time in seconds, into one of `length` seconds."""
    out = [0.0] * int(length * RATE)
    for start, samples in parts:
        at = int(start * RATE)
        for i, v in enumerate(samples):
            if at + i < len(out):
                out[at + i] += v
    return out


def write(path, samples, peak=0.7):
    top = max(abs(v) for v in samples) or 1.0
    frames = b"".join(struct.pack("<h", int(round(v / top * peak * 32767))) for v in samples)
    with wave.open(path, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(frames)


def lamp_song():
    # Sixteen eighth notes of 0.34 s. The notes ring for 0.9 s, so the last ones run past the end: what
    # runs past is folded back onto the start, which makes the loop without a gap or a click.
    step = 0.34
    notes = [D3, A3, D4, F4, A3, D4, F4, A4, G3, D4, G4, A4, F3, C4, F4, G4]
    length = step * len(notes)
    parts = [(i * step, tone(f, 0.9, 0.6 if i % 4 == 0 else 0.42, decay=2.6)) for i, f in enumerate(notes)]
    long = mix(parts, length + 0.9)
    count = int(length * RATE)
    song = long[:count]
    for i, v in enumerate(long[count:]):
        song[i % count] += v
    return song


def main(argv):
    out = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.abspath(os.path.join(HERE, "../audio"))
    os.makedirs(out, exist_ok=True)
    write(os.path.join(out, "lamp_song.wav"), lamp_song(), 0.6)
    write(os.path.join(out, "menu_move.wav"), tone(A5, 0.05, 1.0, attack=0.002, decay=40,
                                                   harmonics=((1, 1.0),)), 0.5)
    write(os.path.join(out, "menu_confirm.wav"),
          mix([(0.0, tone(D5, 0.11, 1.0, decay=14)), (0.09, tone(A5, 0.2, 1.0, decay=10))], 0.3), 0.55)
    write(os.path.join(out, "deal.wav"),
          mix([(0.0, tone(C5, 0.16, 1.0, decay=12)), (0.08, tone(E5, 0.16, 1.0, decay=12)),
               (0.16, tone(A5, 0.34, 1.0, decay=7))], 0.55), 0.6)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
