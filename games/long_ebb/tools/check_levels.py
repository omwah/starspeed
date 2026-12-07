#!/usr/bin/env python3
"""Measures every recording in audio/ and checks its form and the balance of loudness.

    python3 tools/check_levels.py [--table] [directory]

For each file: length, peak and mean level (RMS) in dB of full scale, the mean level as the
ear weighs it (A-weighted), the loudest 50 ms, frames at full scale, silence at the start
and at the end (below -60 dB), the centre of its spectrum, and its first and last frames.
It fails if a file is not 22,050 Hz mono 16 bit, is clipped, starts or ends off zero (a
click), has silence around it, is not of the length its job allows (the drive's sounds, the
bumps, the blow on the tug, the klaxon and the guns), or sits at the wrong level: effects peak at -6 dB, the tune
at -12 dB, and no effect is quieter in its loudest moment than the tune is in its. (The
drive's four sounds share one gain: the loudest of them peaks at -6 dB and none of the
others more than 3 dB below it.)

The drive's sounds join one another, so an end that is a join is not held to zero: it is
checked against what follows it instead (the loop's end against its own start, the spin-up's
end against the loop's start, the loop's end against the spin-down's start). A join passes
if the step across it, and the change of step, are no larger than the largest inside the
loop. The drive's sounds are also held to their lengths, `drive_run.wav` must be the
spin-up and the loop one after the other, and the cues fragment's `loop_start_ms` must be
where the loop starts in it. The klaxon's cue must play the klaxon, and the klaxon must be one low buzz
that climbs and then holds its pitch, most of it above the drive's hum: not two notes. The
blow on the tug must be dull (next to nothing above 700 Hz, so nothing in it rings), shorter
than the lighter bump, and no thud too low to hear.

`--table` prints the table of the notes file. Needs numpy (a run without it exits 77, which
ctest reads as skipped, and so does a run on Git LFS pointers that have not been fetched).
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True
import wave

try:
    import numpy as np
except ImportError:
    print("numpy is not installed: skipped", file=sys.stderr)
    sys.exit(77)

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_DIR = os.path.join(HERE, "..", "audio")
CUES = os.path.join(HERE, "cues.fragment.json")
POINTER = b"version https://git-lfs"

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

# The drive's sounds. An end that is a join (what is played next, without a gap) is not held to
# zero; LENGTHS are the bounds in seconds; JOINS are (the file that ends, the file that follows).
UP, LOOP, DOWN, RUN = ("drive_spin_up.wav", "drive_loop.wav", "drive_spin_down.wav",
                       "drive_run.wav")
OPEN_START = {LOOP, DOWN}
OPEN_END = {UP, LOOP, RUN}
LENGTHS = {UP: (2.5, 3.5), LOOP: (1.0, 2.0), DOWN: (1.5, 2.0),
           "bump.wav": (0.3, 0.8), "bump_heavy.wav": (0.7, 1.2),
           "hit_taken.wav": (0.2, 0.45),
           "klaxon.wav": (0.4, 0.8),   # (sounded again every second: the rest is the gap)
           "lance.wav": (0.3, 0.7),    # (the tug's gun fires again after 24 frames at the soonest: 1.6 s)
           "blaster.wav": (0.15, 0.4)}  # (a craft's blasters fire again after 12 frames: 0.8 s)
JOINS = ((LOOP, LOOP), (UP, LOOP), (LOOP, DOWN), (RUN, LOOP))
RUN_CUE = "effect.drive.run"
SHARED_GAIN = {UP, LOOP, DOWN, RUN}   # one gain for all: the loudest peaks at -6 dB
SHARED_BELOW_DB = 3.0                 # and none of the others more than this below it

# Two hulls bumping are heavy and dull, not a clink: no more than this share of a bump's energy may
# lie above DULL_HZ, and the heavy bump is the longer of the two.
DULL = {"bump.wav": 0.10, "bump_heavy.wav": 0.10}
DULL_HZ = 500.0

# A gun has weight and a crack: at least the first share of its energy lies below the first frequency
# and at least the second share above the second.
GUNS = {"lance.wav": ((250.0, 0.20), (2000.0, 0.08)), "blaster.wav": ((250.0, 0.20), (2000.0, 0.05))}
# A craft's gun is lighter than the tug's: shorter, and with less of its energy below this.
DEEP_HZ = 150.0

# A blow on the tug is a dull heavy impact with nothing ringing in it: no more than HIT_BRIGHT of
# its energy lies above HIT_BRIGHT_HZ. It must still be heard, on small speakers too: at least
# HIT_BODY of its energy lies above HIT_BODY_HZ, and as the ear weighs it (A-weighted) it is no
# quieter than the lighter bump. It is shorter than that bump, so a shot and a ram read apart.
HIT = "hit_taken.wav"
HIT_BRIGHT_HZ = 700.0
HIT_BRIGHT = 0.04
HIT_BODY_HZ = 150.0
HIT_BODY = 0.25

# The klaxon is one buzz that whoops up and then holds, not a siren of two notes. Its pitch is low
# (a buzz, under KLAXON_MOST_HZ), climbs by between these numbers of semitones from its start to
# its middle, and is the same (within KLAXON_HELD, a share) at its middle and near its end; no 50 ms
# of it between its start and its cut-off is more than KLAXON_EVEN_DB under its loudest (no gap
# inside it); and at least KLAXON_OVER_HUM of its energy lies above DULL_HZ, clear of the drive's hum.
KLAXON = "klaxon.wav"
KLAXON_MOST_HZ = 200.0
KLAXON_CLIMB = (1.5, 12.0)
KLAXON_HELD = 0.02
KLAXON_EVEN_DB = 4.0
KLAXON_OVER_HUM = 0.5
KLAXON_TAIL = 0.08            # seconds before the end that the cut-off and the fade may take

# Cues of the fragment that must play a recording of their own (the name, and the file in audio/).
PLAYS = {"effect.cockpit.klaxon": "klaxon.wav"}


def db(value):
    return 20.0 * math.log10(value) if value > 0.0 else -200.0


def a_weight(frequencies):
    """The A-weighting's gain (as a share of power) at each frequency."""
    f2 = frequencies.astype(float) ** 2
    gain = (12194.0 ** 2 * f2 * f2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2))
                                       * (f2 + 12194.0 ** 2))
    return (gain * 10.0 ** (2.0 / 20.0)) ** 2


def pitch_of(x, rate, at, length=0.06, lowest=60.0, highest=400.0):
    """The pitch (Hz) of `length` seconds of `x` from `at` seconds: the shortest period at which
    the sound is nearly as like itself as at any."""
    part = x[int(at * rate):int((at + length) * rate)]
    part = part - np.mean(part)
    like = np.correlate(part, part, "full")[len(part) - 1:]
    first, last = int(rate / highest), min(int(rate / lowest), len(like) - 1)
    best = float(np.max(like[first:last + 1]))
    for lag in range(first + 1, last):
        if like[lag] >= 0.9 * best and like[lag] >= like[lag - 1] and like[lag] >= like[lag + 1]:
            return rate / lag
    return rate / (first + int(np.argmax(like[first:last + 1])))


def klaxon_faults(name, m):
    """What makes the klaxon a siren of two notes, or a sound lost under the hum."""
    x, length = m["frames"], m["seconds"]
    faults = []
    start = pitch_of(x, RATE, 0.01)
    middle = pitch_of(x, RATE, 0.5 * length - 0.03)
    late = pitch_of(x, RATE, length - KLAXON_TAIL - 0.06)
    climb = 12.0 * math.log2(middle / start)
    if middle > KLAXON_MOST_HZ:
        faults.append(f"{name}: its pitch is {middle:.0f} Hz, above {KLAXON_MOST_HZ:.0f}: not a buzz")
    if not KLAXON_CLIMB[0] <= climb <= KLAXON_CLIMB[1]:
        faults.append(f"{name}: its pitch goes from {start:.0f} to {middle:.0f} Hz, {climb:.1f} "
                      f"semitones, not a climb of {KLAXON_CLIMB[0]} to {KLAXON_CLIMB[1]}")
    if abs(late / middle - 1.0) > KLAXON_HELD:
        faults.append(f"{name}: its pitch is {middle:.0f} Hz at its middle and {late:.0f} near its "
                      f"end: a second note, not one held")
    window = RATE // 20
    levels = [db(math.sqrt(float(np.mean(x[i:i + window] ** 2))))
              for i in range(window, int((length - KLAXON_TAIL) * RATE) - window, window // 2)]
    if max(levels) - min(levels) > KLAXON_EVEN_DB:
        faults.append(f"{name}: its level falls {max(levels) - min(levels):.1f} dB inside it, more "
                      f"than {KLAXON_EVEN_DB:.0f}: a gap, or more than one sounding")
    if m["bright"] < KLAXON_OVER_HUM:
        faults.append(f"{name}: {100.0 * m['bright']:.0f} per cent of it is above {DULL_HZ:.0f} Hz, "
                      f"less than {100.0 * KLAXON_OVER_HUM:.0f}: the hum would cover it")
    return faults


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
    weighed = np.sum(spectrum * a_weight(frequencies)) / np.sum(spectrum) * float(np.mean(x * x))
    return {
        "form": form,
        "frames": x,
        "seconds": len(x) / form[0],
        "peak_db": db(float(np.max(np.abs(x)))),
        "rms_db": db(math.sqrt(float(np.mean(x * x)))),
        "weighed_db": db(math.sqrt(float(weighed))),
        "loudest_db": db(math.sqrt(float(loudest))),
        "clipped": int(np.sum((frames >= 32767) | (frames <= -32768))),
        "lead_ms": 1000.0 * (loud[0] if len(loud) else len(x)) / form[0],
        "trail_ms": 1000.0 * ((len(x) - 1 - loud[-1]) if len(loud) else len(x)) / form[0],
        "centroid_hz": float(np.sum(frequencies * spectrum) / np.sum(spectrum)),
        "bright": float(np.sum(spectrum[frequencies > DULL_HZ]) / np.sum(spectrum)),
        "below": lambda hz: float(np.sum(spectrum[frequencies < hz]) / np.sum(spectrum)),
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
    if name in SHARED_GAIN:
        if not wanted - SHARED_BELOW_DB <= m["peak_db"] <= wanted + PEAK_TOLERANCE_DB:
            faults.append(f"{name}: peaks at {m['peak_db']:.2f} dB, not within "
                          f"{SHARED_BELOW_DB:.0f} dB below {wanted:.0f}")
    elif abs(m["peak_db"] - wanted) > PEAK_TOLERANCE_DB:
        faults.append(f"{name}: peaks at {m['peak_db']:.2f} dB, not {wanted:.0f}")
    if m["clipped"]:
        faults.append(f"{name}: {m['clipped']} frames at full scale")
    if (name not in OPEN_START and abs(m["first"]) > MOST_EDGE) \
            or (name not in OPEN_END and abs(m["last"]) > MOST_EDGE):
        faults.append(f"{name}: starts at {m['first']:.4f} and ends at {m['last']:.4f}")
    if abs(m["mean"]) > 0.002:
        faults.append(f"{name}: its mean is {m['mean']:.4f}, off zero")
    if name in LENGTHS and not LENGTHS[name][0] <= m["seconds"] <= LENGTHS[name][1]:
        faults.append(f"{name}: lasts {m['seconds']:.3f} s, outside {LENGTHS[name][0]} to "
                      f"{LENGTHS[name][1]}")
    if name in DULL and m["bright"] > DULL[name]:
        faults.append(f"{name}: {100.0 * m['bright']:.0f} per cent of it is above {DULL_HZ:.0f} Hz, "
                      f"more than {100.0 * DULL[name]:.0f}")
    if name == KLAXON:
        faults += klaxon_faults(name, m)
    if name == HIT:
        bright, body = 1.0 - m["below"](HIT_BRIGHT_HZ), 1.0 - m["below"](HIT_BODY_HZ)
        if bright > HIT_BRIGHT:
            faults.append(f"{name}: {100.0 * bright:.1f} per cent of it is above {HIT_BRIGHT_HZ:.0f} "
                          f"Hz, more than {100.0 * HIT_BRIGHT:.0f}: it rings")
        if body < HIT_BODY:
            faults.append(f"{name}: {100.0 * body:.0f} per cent of it is above {HIT_BODY_HZ:.0f} Hz, "
                          f"less than {100.0 * HIT_BODY:.0f}: a thud too low to hear")
    if name in GUNS:
        (low_hz, low), (high_hz, high) = GUNS[name]
        if m["below"](low_hz) < low:
            faults.append(f"{name}: {100.0 * m['below'](low_hz):.0f} per cent of it is below "
                          f"{low_hz:.0f} Hz, less than {100.0 * low:.0f}: it has no weight")
        if 1.0 - m["below"](high_hz) < high:
            faults.append(f"{name}: {100.0 * (1.0 - m['below'](high_hz)):.0f} per cent of it is above "
                          f"{high_hz:.0f} Hz, less than {100.0 * high:.0f}: it has no crack")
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


def join_of(before, after, loop):
    """The step across a join and the change of step there, each as a share of the largest
    inside the loop (1 or less: the join cannot be told from the loop's own frames)."""
    most_step = float(np.max(np.abs(np.diff(loop))))
    most_bend = float(np.max(np.abs(np.diff(loop, 2))))
    across = np.concatenate((before[-2:], after[:2]))
    step = abs(across[2] - across[1]) / most_step
    bend = float(np.max(np.abs(np.diff(across, 2)))) / most_bend
    return step, bend


def cue_faults(cues_path):
    """The cues that must play their own recordings."""
    with open(cues_path, encoding="utf-8") as f:
        cues = json.load(f)["cues"]
    faults = []
    for name, wanted in PLAYS.items():
        sources = cues.get(name, {}).get("sources", [])
        if [source.get("recording") for source in sources] != ["audio/" + wanted]:
            faults.append(f"cues: {name} does not play audio/{wanted}")
    return faults


def drive_faults(measured, cues_path):
    """The joins of the drive's sounds, the file that holds two of them, and its cue."""
    faults = []
    have = {name for name in (UP, LOOP, DOWN, RUN) if "frames" in measured.get(name, {})}
    if not have:
        return faults, []
    for name in (UP, LOOP, DOWN, RUN):
        if name not in have:
            faults.append(f"{name}: is missing, and the drive's other sounds are here")
    if faults:
        return faults, []
    frames = {name: measured[name]["frames"] for name in have}
    loudest = max(measured[name]["peak_db"] for name in have)
    if abs(loudest - EFFECT_PEAK_DB) > PEAK_TOLERANCE_DB:
        faults.append(f"the drive's sounds: the loudest peaks at {loudest:.2f} dB, not "
                      f"{EFFECT_PEAK_DB:.0f}")
    joins = []
    for before, after in JOINS:
        step, bend = join_of(frames[before], frames[after], frames[LOOP])
        joins.append((before, after, step, bend))
        if step > 1.0 or bend > 1.0:
            faults.append(f"{before} into {after}: a step of {step:.2f} and a change of step of "
                          f"{bend:.2f} of the largest inside the loop")
    if not np.array_equal(frames[RUN], np.concatenate((frames[UP], frames[LOOP]))):
        faults.append(f"{RUN}: is not {UP} followed by {LOOP}")
    start_ms = len(frames[UP]) * 1000.0 / RATE
    if start_ms != int(start_ms):
        faults.append(f"{UP}: its length, {start_ms} ms, is not a whole number of ms")
    if cues_path:
        with open(cues_path, encoding="utf-8") as f:
            cue = json.load(f)["cues"].get(RUN_CUE)
        source = cue["sources"][0] if cue else {}
        if source.get("recording") != "audio/" + RUN or not source.get("loop") \
                or source.get("loop_start_ms") != start_ms:
            faults.append(f"cues: {RUN_CUE} does not loop audio/{RUN} from {start_ms:.0f} ms")
    return faults, joins


def main(argv):
    arguments = [a for a in argv[1:] if a != "--table"]
    table = "--table" in argv
    directory = arguments[0] if arguments else DEFAULT_DIR
    names = sorted(n for n in os.listdir(directory) if n.endswith(".wav"))
    if not names:
        print("no recordings found", file=sys.stderr)
        return 1
    for name in names:
        with open(os.path.join(directory, name), "rb") as f:
            if f.read(len(POINTER)) == POINTER:
                print(f"{name}: a Git LFS pointer (run `git lfs pull`): skipped", file=sys.stderr)
                return 77
    measured = {name: measure(os.path.join(directory, name)) for name in names}
    faults = []
    for name in names:
        faults += faults_of(name, measured[name])
    effects = [n for n in names if n not in TUNES and "loudest_db" in measured[n]]
    for tune in (n for n in names if n in TUNES and "loudest_db" in measured[n]):
        for name in effects:
            if measured[name]["loudest_db"] < measured[tune]["loudest_db"]:
                faults.append(f"{name}: quieter at its loudest than {tune} at its loudest")
    if "seconds" in measured.get("bump.wav", {}) and "seconds" in measured.get("bump_heavy.wav", {}) \
            and measured["bump_heavy.wav"]["seconds"] <= measured["bump.wav"]["seconds"]:
        faults.append("bump_heavy.wav: is not longer than bump.wav")
    if "seconds" in measured.get(HIT, {}) and "seconds" in measured.get("bump.wav", {}):
        hit, bump = measured[HIT], measured["bump.wav"]
        if hit["seconds"] >= bump["seconds"]:
            faults.append(f"{HIT}: is not shorter than bump.wav")
        if hit["weighed_db"] < bump["weighed_db"]:
            faults.append(f"{HIT}: is quieter as the ear weighs it than bump.wav")
    if "below" in measured.get("lance.wav", {}) and "below" in measured.get("blaster.wav", {}):
        tug, craft = measured["lance.wav"], measured["blaster.wav"]
        if craft["seconds"] >= tug["seconds"] or craft["below"](DEEP_HZ) >= tug["below"](DEEP_HZ):
            faults.append("blaster.wav: is not lighter than lance.wav (shorter, and less of it below "
                          f"{DEEP_HZ:.0f} Hz)")
    more, joins = drive_faults(measured, None if arguments else CUES)
    faults += more
    if not arguments:
        faults += cue_faults(CUES)
    if table:
        print("| File | Length s | Peak dB | RMS dB | A-weighted dB | Loudest 50 ms dB | Clipped | "
              "Silence before ms | Silence after ms | Centre Hz | First | Last |")
        print("|---|---|---|---|---|---|---|---|---|---|---|---|")
    for name in names:
        m = measured[name]
        if "seconds" not in m:
            continue
        cells = (name, f"{m['seconds']:.3f}", f"{m['peak_db']:.2f}", f"{m['rms_db']:.1f}",
                 f"{m['weighed_db']:.1f}", f"{m['loudest_db']:.1f}", str(m["clipped"]),
                 f"{m['lead_ms']:.1f}", f"{m['trail_ms']:.1f}", f"{m['centroid_hz']:.0f}",
                 f"{m['first']:.4f}", f"{m['last']:.4f}")
        if table:
            print("| " + " | ".join(cells) + " |")
        else:
            print("  ".join(cells))
    if table and joins:
        print()
        print("| Join | Step | Change of step |")
        print("|---|---|---|")
    for before, after, step, bend in joins:
        if table:
            print(f"| {before} into {after} | {step:.2f} | {bend:.2f} |")
        else:
            print(f"{before} into {after}: step {step:.2f}, change of step {bend:.2f}")
    for fault in faults:
        print("FAULT: " + fault, file=sys.stderr)
    if not faults and not table:
        print(f"{len(names)} recordings: levels and form are as wanted")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
