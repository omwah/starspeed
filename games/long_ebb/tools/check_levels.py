#!/usr/bin/env python3
"""Measures every recording in audio/ and checks its form and the balance of loudness.

    python3 tools/check_levels.py [--table] [directory]

For each file: length, peak and mean level (RMS) in dB of full scale, the loudest 50 ms,
frames at full scale, silence at the start and at the end (below -60 dB), the centre of
its spectrum, and its first and last frames. It fails if a file is not 22,050 Hz mono
16 bit, is clipped, starts or ends off zero (a click), has silence around it, or sits at
the wrong level: effects peak at -6 dB, the tune at -12 dB, and no effect is quieter in
its loudest moment than the tune is in its. `--table` prints the table of the notes
file. Needs numpy.
"""
import math
import os
import sys

sys.dont_write_bytecode = True
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_DIR = os.path.join(HERE, "..", "audio")

RATE = 22050
TUNES = {"ebb.wav"}
EFFECT_PEAK_DB = -6.0
TUNE_PEAK_DB = -12.0
PEAK_TOLERANCE_DB = 0.3
SILENT_DB = -60.0
MOST_LEAD_MS = 10.0          # silence before an effect
MOST_TRAIL_MS = 60.0         # and after it
MOST_EDGE = 0.01             # the first and last frames, of full scale
EFFECT_LOUDEST_DB = (-22.0, -8.0)   # where an effect's loudest 50 ms may lie
WINDOW = RATE // 20


def db(value):
    return 20.0 * math.log10(value) if value > 0.0 else -200.0


def measure(path):
    with wave.open(path, "rb") as f:
        form = (f.getframerate(), f.getnchannels(), f.getsampwidth())
        raw = f.readframes(f.getnframes())
    if form[2] != 2:
        return {"form": form}
    frames = np.frombuffer(raw, dtype="<i2").astype(float)
    if form[1] > 1:
        frames = frames.reshape(-1, form[1]).mean(axis=1)
    x = frames / 32768.0
    loud = np.nonzero(np.abs(x) > 10.0 ** (SILENT_DB / 20.0))[0]
    squares = np.concatenate(([0.0], np.cumsum(x * x)))
    window = min(WINDOW, len(x))
    loudest = np.max(squares[window:] - squares[:-window]) / window
    spectrum = np.abs(np.fft.rfft(x)) ** 2
    frequencies = np.fft.rfftfreq(len(x), 1.0 / form[0])
    return {
        "form": form,
        "seconds": len(x) / form[0],
        "peak_db": db(float(np.max(np.abs(x)))),
        "rms_db": db(math.sqrt(float(np.mean(x * x)))),
        "loudest_db": db(math.sqrt(float(loudest))),
        "clipped": int(np.sum((frames >= 32767) | (frames <= -32768))),
        "lead_ms": 1000.0 * (loud[0] if len(loud) else len(x)) / form[0],
        "trail_ms": 1000.0 * ((len(x) - 1 - loud[-1]) if len(loud) else len(x)) / form[0],
        "centroid_hz": float(np.sum(frequencies * spectrum) / np.sum(spectrum)),
        "first": float(x[0]),
        "last": float(x[-1]),
        "mean": float(np.mean(x)),
    }


def faults_of(name, m):
    faults = []
    if m["form"] != (RATE, 1, 2):
        return [f"{name}: is {m['form']}, not {RATE} Hz mono 16 bit"]
    tune = name in TUNES
    wanted = TUNE_PEAK_DB if tune else EFFECT_PEAK_DB
    if abs(m["peak_db"] - wanted) > PEAK_TOLERANCE_DB:
        faults.append(f"{name}: peaks at {m['peak_db']:.2f} dB, not {wanted:.0f}")
    if m["clipped"]:
        faults.append(f"{name}: {m['clipped']} frames at full scale")
    if abs(m["first"]) > MOST_EDGE or abs(m["last"]) > MOST_EDGE:
        faults.append(f"{name}: starts at {m['first']:.4f} and ends at {m['last']:.4f}")
    if abs(m["mean"]) > 0.002:
        faults.append(f"{name}: its mean is {m['mean']:.4f}, off zero")
    if not tune:
        if m["lead_ms"] > MOST_LEAD_MS:
            faults.append(f"{name}: {m['lead_ms']:.1f} ms of silence before it")
        if m["trail_ms"] > MOST_TRAIL_MS:
            faults.append(f"{name}: {m['trail_ms']:.1f} ms of silence after it")
        low, high = EFFECT_LOUDEST_DB
        if not low <= m["loudest_db"] <= high:
            faults.append(f"{name}: its loudest 50 ms is {m['loudest_db']:.1f} dB, outside "
                          f"{low:.0f} to {high:.0f}")
    return faults


def main(argv):
    arguments = [a for a in argv[1:] if a != "--table"]
    table = "--table" in argv
    directory = arguments[0] if arguments else DEFAULT_DIR
    names = sorted(n for n in os.listdir(directory) if n.endswith(".wav"))
    if not names:
        print("no recordings found", file=sys.stderr)
        return 1
    measured = {name: measure(os.path.join(directory, name)) for name in names}
    faults = []
    for name in names:
        faults += faults_of(name, measured[name])
    effects = [n for n in names if n not in TUNES and "loudest_db" in measured[n]]
    for tune in (n for n in names if n in TUNES and "loudest_db" in measured[n]):
        for name in effects:
            if measured[name]["loudest_db"] < measured[tune]["loudest_db"]:
                faults.append(f"{name}: quieter at its loudest than {tune} at its loudest")
    if table:
        print("| File | Length s | Peak dB | RMS dB | Loudest 50 ms dB | Clipped | "
              "Silence before ms | Silence after ms | Centre Hz | First | Last |")
        print("|---|---|---|---|---|---|---|---|---|---|---|")
    for name in names:
        m = measured[name]
        if "seconds" not in m:
            continue
        cells = (name, f"{m['seconds']:.3f}", f"{m['peak_db']:.2f}", f"{m['rms_db']:.1f}",
                 f"{m['loudest_db']:.1f}", str(m["clipped"]), f"{m['lead_ms']:.1f}",
                 f"{m['trail_ms']:.1f}", f"{m['centroid_hz']:.0f}", f"{m['first']:.4f}",
                 f"{m['last']:.4f}")
        if table:
            print("| " + " | ".join(cells) + " |")
        else:
            print("  ".join(cells))
    for fault in faults:
        print("FAULT: " + fault, file=sys.stderr)
    if not faults and not table:
        print(f"{len(names)} recordings: levels and form are as wanted")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
