"""Writes the pack's sounds into audio/*.wav with the Python standard library alone (math, struct and wave).

    python3 tools/sounds.py [<out folder: the pack's directory>]

11,025 Hz, mono, 16 bit. Each sound is a few partials under an envelope, or clicks; none draws a random number, so
the same bytes come out on every run.

    chime.wav     the tide clock's bell: partials of a bell (1, 2.76 and 5.4 times the note), ringing a second
    wind.wav      the winding key: eight ratchet clicks, each a little higher
    shutter.wav   the signal lantern's shutter dropping: a low knock and a rattle
    door.wav      a door: a wooden knock and the latch
    deal.wav      two coins on the counter
    move.wav      the menu's choice moving: a short tick
    confirm.wav   a choice taken: two rising notes
"""
import math
import os
import struct
import sys
import wave

sys.dont_write_bytecode = True

RATE = 11025


def partials(frequency, seconds, parts, decay, attack=0.004):
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        envelope = min(1.0, t / attack) * min(1.0, (seconds - t) / 0.02)
        out.append(envelope * sum(w * math.exp(-decay * k * t) * math.sin(2 * math.pi * frequency * k * t)
                                  for k, w in parts))
    return out


def click(frequency, seconds=0.025):
    """A knock: a sine that dies within a few hundredths of a second, its pitch falling."""
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        out.append(math.exp(-t * 160) * math.sin(2 * math.pi * frequency * (1 - t * 6) * t))
    return out


def mix(parts, length):
    out = [0.0] * int(length * RATE)
    for start, samples in parts:
        at = int(start * RATE)
        for i, v in enumerate(samples):
            if at + i < len(out):
                out[at + i] += v
    return out


def write(path, samples, peak=0.6):
    top = max(abs(v) for v in samples) or 1.0
    frames = b"".join(struct.pack("<h", int(round(v / top * peak * 32767))) for v in samples)
    with wave.open(path, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(frames)


def main(argv):
    root = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(root, "audio")
    os.makedirs(out, exist_ok=True)
    bell = ((1, 1.0), (2.76, 0.5), (5.4, 0.22), (0.5, 0.3))
    write(os.path.join(out, "chime.wav"), partials(784.0, 1.2, bell, 2.4), 0.55)
    write(os.path.join(out, "wind.wav"), mix([(i * 0.07, click(900 + i * 60)) for i in range(8)], 0.62), 0.5)
    write(os.path.join(out, "shutter.wav"),
          mix([(0.0, click(180, 0.06)), (0.05, click(1400)), (0.09, click(1250)), (0.12, click(1500))], 0.2), 0.6)
    write(os.path.join(out, "door.wav"), mix([(0.0, click(140, 0.08)), (0.12, click(2200)), (0.15, click(1800))],
                                             0.25), 0.6)
    coin = ((1, 1.0), (2.4, 0.4), (4.1, 0.2))
    write(os.path.join(out, "deal.wav"), mix([(0.0, partials(2093.0, 0.3, coin, 9)),
                                              (0.11, partials(2637.0, 0.4, coin, 8))], 0.55), 0.5)
    write(os.path.join(out, "move.wav"), partials(1760.0, 0.04, ((1, 1.0),), 40), 0.4)
    write(os.path.join(out, "confirm.wav"), mix([(0.0, partials(587.3, 0.12, ((1, 1.0), (2, 0.2)), 12)),
                                                 (0.09, partials(880.0, 0.2, ((1, 1.0), (2, 0.2)), 9))], 0.3), 0.5)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
