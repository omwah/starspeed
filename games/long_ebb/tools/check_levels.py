#!/usr/bin/env python3
"""Measures every recording in audio/ and checks its form and the balance of loudness.

    python3 tools/check_levels.py [--table] [directory]

For each file: length, peak and mean level (RMS) in dB of full scale, the mean level as the
ear weighs it (A-weighted), the loudest 50 ms, frames at full scale, silence at the start
and at the end (below -60 dB), the centre of its spectrum, and its first and last frames.
It fails if an effect is not 48,000 Hz mono 16 bit (the tune: 22,050 Hz mono 16 bit), is
clipped, starts or ends off zero (a click), has silence around it, is not of the length its
job allows (the drive's sounds, the bumps, the blow on the tug, the klaxon, the guns, the menu
step and the gun's ready tick), or sits at the wrong level: no effect peaks above -1 dB (the
ceiling the effects were levelled under) and the tune peaks at -12 dB; the effects are one set
in loudness, each one's loudness (ITU-R BS.1770's K-weighting; a one-shot's loudest 200 ms, the
drive's loop as a whole) within 1 dB of the set's after its own trim (`trim_db` of
sfx_design/project.json) is taken off; and no effect is quieter in its loudest moment than
the tune is in its. (The drive's four sounds share one gain: none of them peaks more than 3 dB
below the loudest of them.) The effects the game sounds together (SIMULTANEOUS: a blow and a
part lost, a ram that costs, a kill by the lance, the escape pod beside a blast, ...) must
not pass -1 dB summed from a common start at their cue volumes (cues.json; the music is not
counted): the game's mixer adds its voices with no headroom. A file with no frames is a fault.

The drive's sounds join one another, so an end that is a join is not held to zero: it is
checked against what follows it instead (the loop's end against its own start, the spin-up's
end against the loop's start, the loop's end against the spin-down's start). A join passes
if the step across it, and the change of step, are no larger than the largest inside the
loop. The drive's sounds are also held to their lengths, `drive_run.wav` must be the
spin-up and the loop one after the other, and the cues fragment's `loop_start_ms` must be
where the loop starts in it. Across the spin-up's join into the loop and the loop's into the
spin-down the level must stay that of the loop: the RMS over 27.2 ms (two periods of the drive's
octave below, so that its waves do not ripple it), read every 10 ms over the 100 ms before and
after the seam, within 1 dB of the range the loop itself spans read the same way. The klaxon's cue must play the klaxon. The blow on the tug must be
shorter than the lighter bump and no quieter than it as the ear weighs it. (How a sound is
voiced, its pitch and its timbre, is the sound's to choose: nothing here holds it.)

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
GAME_CUES = os.path.join(HERE, "..", "cues.json")
DESIGN = os.path.join(HERE, "sfx_design", "project.json")
POINTER = b"version https://git-lfs"

RATE = 48000                 # the effects
TUNE_RATE = 22050            # the tune
TUNES = {"ebb.wav"}
EFFECT_CEILING_DB = -1.0     # no effect's peak above this
TUNE_PEAK_DB = -12.0
PEAK_TOLERANCE_DB = 0.3
SET_TOLERANCE_DB = 1.0       # each effect's loudness, less its trim, from the set's median
SILENT_DB = -60.0
MOST_LEAD_MS = 10.0          # silence before an effect
MOST_TRAIL_MS = 60.0         # and after it
MOST_EDGE = 0.01             # the first and last frames, of full scale
EFFECT_LOUDEST_DB = (-22.0, -8.0)   # where an effect's loudest 50 ms may lie
LOUDEST_S = 0.05            # the loudest 50 ms (RMS)
BRIEF_S = 0.2               # a one-shot's loudness: its loudest 200 ms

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
           "blaster.wav": (0.15, 0.4),  # (a craft's blasters fire again after 12 frames: 0.8 s)
           "menu_move.wav": (0.03, 0.15),  # (a menu step, heard many times in a row)
           "gun_ready.wav": (0.08, 0.4)}   # (the lance's ready tick, in a fight)
JOINS = ((LOOP, LOOP), (UP, LOOP), (LOOP, DOWN), (RUN, LOOP))
RUN_CUE = "effect.drive.run"
SHARED_GAIN = {UP, LOOP, DOWN, RUN}   # one gain for all: none peaks more than SHARED_BELOW_DB
SHARED_BELOW_DB = 3.0                 # below the loudest of them
JOIN_WINDOW = 1306                    # 27.2 ms: two periods of the drive's 73.5 Hz
JOIN_HOP = RATE // 100                # read every 10 ms
JOIN_SPAN = RATE // 10                # over 100 ms each side of a seam
JOIN_TOLERANCE_DB = 1.0
LEVEL_JOINS = ((UP, LOOP), (LOOP, DOWN))

# Effects the game sounds in the same tick, and where. Summed from a common start at their cue volumes they must stay
# at or under SUM_CEILING_DB: the mixer adds its voices into 16 bits with no headroom.
SUM_CEILING_DB = -1.0
SIMULTANEOUS = [
    (("hit_taken", "system_damaged"), "a blow in the drive that breaks a part (the cockpit's drive hits)"),
    (("hit_taken", "explosion"), "the tug's end (the blow and the blast)"),
    (("bump_heavy", "hit_taken"), "a hard ram that costs (the bump's number and the blow on the tug)"),
    (("bump", "hit_taken"), "a ram that costs"),
    (("bump_heavy", "hit_taken", "explosion"), "a ram that costs and breaks the other ship"),
    (("bump", "hit_taken", "explosion"), "the same, lighter"),
    (("lance", "explosion"), "a kill by the lance in the frame it fires"),
    (("blaster", "explosion"), "a kill by the blasters or the turret"),
    (("lance", "blaster"), "the lance and the turret in one frame"),
    (("lance", "blaster", "explosion"), "both, and a kill"),
    (("pod_rush", "explosion"), "the escape pod leaving as a ship breaks up"),
    (("gun_ready", "explosion"), "the lance ready again as a ship breaks up"),
    (("bay_doors_open", "launch"), "the doors opening at the arrival, with the surge out"),
    (("drive_slowing", "drive_spin_down"), "the end of the drive"),
    (("klaxon", "drive_loop"), "the alarm over the drive's hum"),
    (("launch", "craft_engines_start"), "a craft leaving, its engines lit"),
]

# The blow on the tug is shorter than the lighter bump, so a shot and a ram read apart, and as the ear
# weighs it (A-weighted) it is no quieter than that bump.
HIT = "hit_taken.wav"

# Cues of the fragment that must play a recording of their own (the name, and the file in audio/).
PLAYS = {"effect.cockpit.klaxon": "klaxon.wav", "effect.cockpit.system_damaged": "system_damaged.wav"}

# The drive's sounds whose loudness follows the loop's (they share its gain): the set's loudness rule reads the loop.
FOLLOW_THE_LOOP = {UP, DOWN, RUN}


def db(value):
    return 20.0 * math.log10(value) if value > 0.0 else -200.0


def a_weight(frequencies):
    """The A-weighting's gain (as a share of power) at each frequency."""
    f2 = frequencies.astype(float) ** 2
    gain = (12194.0 ** 2 * f2 * f2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2))
                                       * (f2 + 12194.0 ** 2))
    return (gain * 10.0 ** (2.0 / 20.0)) ** 2


def biquad_power(b, a, frequencies, rate):
    """The power gain of a biquad at each frequency."""
    z = np.exp(-2j * np.pi * frequencies / rate)
    return np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)) ** 2


def k_weighted_squares(x, rate):
    """The frames' squares after ITU-R BS.1770's K-weighting (its two filters at 48 kHz, applied by their power
    response over the whole sound, with half a second of silence after it for the filters' ring)."""
    padded = np.concatenate((x, np.zeros(rate // 2)))
    spectrum = np.fft.rfft(padded)
    frequencies = np.fft.rfftfreq(len(padded), 1.0 / rate)
    gain = biquad_power((1.53512485958697, -2.69169618940638, 1.19839281085285),
                        (1.0, -1.69065929318241, 0.73248077421585), frequencies, rate) \
        * biquad_power((1.0, -2.0, 1.0), (1.0, -1.99004745483398, 0.99007225036621), frequencies, rate)
    y = np.fft.irfft(spectrum * np.sqrt(gain), len(padded))
    return y * y


def loudest_mean(squares, frames):
    """The highest mean of `frames` frames in a row (all of them, if fewer)."""
    sums = np.concatenate(([0.0], np.cumsum(squares)))
    frames = min(frames, len(squares))
    return float(np.max(sums[frames:] - sums[:-frames])) / frames


def lufs(mean_square):
    return -0.691 + 10.0 * math.log10(mean_square) if mean_square > 0.0 else -200.0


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
    if not len(x):
        return {"form": form, "empty": True}
    loud = np.nonzero(np.abs(x) > 10.0 ** (SILENT_DB / 20.0))[0]
    loudest = loudest_mean(x * x, int(LOUDEST_S * form[0]))
    weighted = k_weighted_squares(x, form[0])[:len(x)] if form[0] == RATE else x * x
    window = int(BRIEF_S * form[0])  # (a sound shorter than the window is read with silence after it)
    brief = lufs(loudest_mean(np.concatenate((weighted, np.zeros(max(0, window - len(weighted))))), window))
    whole = lufs(float(np.mean(weighted)))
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
        "brief_lufs": brief,
        "whole_lufs": whole,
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
    tune = name in TUNES
    rate = TUNE_RATE if tune else RATE
    if m["form"] != (rate, 1, 2):
        return [f"{name}: is {m['form']}, not {rate} Hz mono 16 bit"]
    if m.get("empty"):
        return [f"{name}: has no frames"]
    if tune:
        if abs(m["peak_db"] - TUNE_PEAK_DB) > PEAK_TOLERANCE_DB:
            faults.append(f"{name}: peaks at {m['peak_db']:.2f} dB, not {TUNE_PEAK_DB:.0f}")
    elif m["peak_db"] > EFFECT_CEILING_DB + PEAK_TOLERANCE_DB:
        faults.append(f"{name}: peaks at {m['peak_db']:.2f} dB, over {EFFECT_CEILING_DB:.0f}")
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


def envelope_db(x):
    """The RMS over JOIN_WINDOW frames, read every JOIN_HOP frames, in dB."""
    squares = np.concatenate(([0.0], np.cumsum(x * x)))
    starts = np.arange(0, len(x) - JOIN_WINDOW + 1, JOIN_HOP)
    means = (squares[starts + JOIN_WINDOW] - squares[starts]) / JOIN_WINDOW
    return 10.0 * np.log10(np.maximum(means, 1e-20))


def join_level_faults(frames):
    """The level across the spin-up's join into the loop and the loop's into the spin-down, against the range the loop
    spans (read round its own join)."""
    loop = frames[LOOP]
    inside = envelope_db(np.concatenate((loop, loop[:JOIN_WINDOW])))
    low, high = float(np.min(inside)), float(np.max(inside))
    faults = []
    for before, after in LEVEL_JOINS:
        across = envelope_db(np.concatenate((frames[before][-JOIN_SPAN:], frames[after][:JOIN_SPAN])))
        if float(np.min(across)) < low - JOIN_TOLERANCE_DB or float(np.max(across)) > high + JOIN_TOLERANCE_DB:
            faults.append(f"{before} into {after}: its level runs {np.min(across):.1f} to {np.max(across):.1f} dB "
                          f"across the join, outside the loop's {low:.1f} to {high:.1f} dB by more than "
                          f"{JOIN_TOLERANCE_DB:.0f} dB")
    return faults


def cue_volumes(cues_path):
    """Each recording's volume: the loudest of the cues that play it."""
    with open(cues_path, encoding="utf-8") as f:
        cues = json.load(f)["cues"]
    volumes = {}
    for cue in cues.values():
        for source in cue["sources"]:
            path = source.get("recording", "")
            if path.startswith("audio/"):
                name = path[len("audio/"):]
                volumes[name] = max(volumes.get(name, 0.0), float(cue.get("volume", 1.0)))
    return volumes


def sum_faults(measured, cues_path):
    """The effects of SIMULTANEOUS summed from a common start at their cue volumes; returns the faults and the rows."""
    volumes = cue_volumes(cues_path)
    faults, rows = [], []
    for names, where in SIMULTANEOUS:
        files = [n + ".wav" for n in names]
        missing = [f for f in files if "frames" not in measured.get(f, {}) or f not in volumes]
        if missing:
            faults.append(f"{' + '.join(names)}: {', '.join(missing)} is not a played recording")
            continue
        total = np.zeros(max(len(measured[f]["frames"]) for f in files))
        for f in files:
            x = measured[f]["frames"] * volumes[f]
            total[:len(x)] += x
        peak = db(float(np.max(np.abs(total))))
        rows.append((names, peak))
        if peak > SUM_CEILING_DB:
            faults.append(f"{' + '.join(names)} ({where}): summed they peak at {peak:.2f} dB, over "
                          f"{SUM_CEILING_DB:.0f}")
    return faults, rows


def set_faults(measured, design_path):
    """Each effect's loudness, less its trim in the design, against the set's median (the drive's loop by its
    whole length, the other sounds of the drive following it)."""
    with open(design_path, encoding="utf-8") as f:
        trims = {s["id"] + ".wav": float(s.get("trim_db", 0.0)) for s in json.load(f)["sounds"]}
    levels = {}
    faults = []
    for name, m in measured.items():
        if name in TUNES or name in FOLLOW_THE_LOOP or "brief_lufs" not in m or m.get("empty"):
            continue
        if name not in trims:
            faults.append(f"{name}: is not a sound of {os.path.relpath(design_path, HERE)}")
            continue
        levels[name] = (m["whole_lufs"] if name == LOOP else m["brief_lufs"]) - trims[name]
    if levels:
        middle = float(np.median(list(levels.values())))
        for name, level in sorted(levels.items()):
            if abs(level - middle) > SET_TOLERANCE_DB:
                faults.append(f"{name}: {level - middle:+.1f} dB from the set's loudness after its trim")
    return faults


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
    for name in sorted(have):
        if measured[name]["peak_db"] < loudest - SHARED_BELOW_DB:
            faults.append(f"{name}: peaks at {measured[name]['peak_db']:.2f} dB, more than "
                          f"{SHARED_BELOW_DB:.0f} dB below the loudest of the drive's sounds")
    joins = []
    for before, after in JOINS:
        step, bend = join_of(frames[before], frames[after], frames[LOOP])
        joins.append((before, after, step, bend))
        if step > 1.0 or bend > 1.0:
            faults.append(f"{before} into {after}: a step of {step:.2f} and a change of step of "
                          f"{bend:.2f} of the largest inside the loop")
    faults += join_level_faults(frames)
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
    if "seconds" in measured.get("lance.wav", {}) and "seconds" in measured.get("blaster.wav", {}):
        if measured["blaster.wav"]["seconds"] >= measured["lance.wav"]["seconds"]:
            faults.append("blaster.wav: is not shorter than lance.wav")
    more, joins = drive_faults(measured, None if arguments else CUES)
    faults += more
    if not arguments:
        faults += cue_faults(CUES)
        faults += set_faults(measured, DESIGN)
        more, sums = sum_faults(measured, GAME_CUES)
        faults += more
    else:
        sums = []
    if table:
        print("| File | Length s | Peak dB | RMS dB | A-weighted dB | Loudest 50 ms dB | Loudness LUFS | Clipped | "
              "Silence before ms | Silence after ms | Centre Hz | First | Last |")
        print("|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for name in names:
        m = measured[name]
        if "seconds" not in m:
            continue
        cells = (name, f"{m['seconds']:.3f}", f"{m['peak_db']:.2f}", f"{m['rms_db']:.1f}",
                 f"{m['weighed_db']:.1f}", f"{m['loudest_db']:.1f}",
                 "-" if name in TUNES else
                 f"{m['whole_lufs'] if name in (LOOP, RUN) else m['brief_lufs']:.1f}", str(m["clipped"]),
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
    if table and sums:
        print()
        print("| Played together | Peak of the sum dB |")
        print("|---|---|")
    for together, peak in sums:
        if table:
            print(f"| {' + '.join(together)} | {peak:.2f} |")
        else:
            print(f"{' + '.join(together)}: summed peak {peak:.2f} dB")
    for fault in faults:
        print("FAULT: " + fault, file=sys.stderr)
    if not faults and not table:
        print(f"{len(names)} recordings: levels and form are as wanted")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
