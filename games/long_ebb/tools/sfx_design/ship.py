#!/usr/bin/env python3
"""Writes the game's sound effects into audio/*.wav from a render of the design in this folder.

    python3 tools/sfx_design/ship.py RENDER [--out directory]

RENDER is a render folder of `project.json` made with the sound-effects skill (see README.md here): its masters are
48,000 Hz, mono, 24 bit. Each shipped file is the first variant of its sound (or the variant VARIANTS names), written at
48,000 Hz, mono, 16 bit with a triangular dither of one step drawn from a fixed seed, so the same render gives the same
bytes. The game's mixer reads every recording into 16 bits, so 24 bits would add size and nothing heard. A one-shot
loses what lies below -60 dB of full scale before it and after it (`trimmed`).

The drive's four files are joined here, since the skill renders each sound by itself. They take the loop's gain (the
render's own gains differ by a fraction of a dB, from the level step), then:

- `drive_run.wav` is the spin-up's first 3.000 s with its last 60 ms cross-faded (`crossfade`) into the last 60 ms of
  the loop, followed by the loop whole. The loop's end runs into its start, so the spin-up's last frame runs into the
  loop's first; the cue loops the file from 3,000 ms.
- `drive_spin_up.wav` is the first 3.000 s of `drive_run.wav`, `drive_loop.wav` the loop.
- `drive_spin_down.wav` starts as the loop's first 60 ms, cross-faded into the spin-down, so the loop's end runs into it.

The two sides of a join are the same note at a phase the renders leave to chance, so neither a linear cross-fade (which
dips where they are out of phase) nor an equal-power one (which swells where they are in phase) keeps the level:
`crossfade` weighs the two by the correlation it measures between them, so that the power of the sum stays that of
the two sides. `check_levels.py` holds the level across each join.

The background sounds of places (`AMBIENCE`) are stereo loops, written as 48,000 Hz, stereo, 16 bit FLAC (with the same
dither, each channel's own), which keeps every frame where it is, so the loop's end runs into its start as in the render.
They are not trimmed. Writing them needs ffmpeg.

Needs numpy, and ffmpeg for the background sounds. Writes nothing for a sound the render lacks, and says so.
"""
import json
import os
import subprocess
import sys

sys.dont_write_bytecode = True
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.normpath(os.path.join(HERE, "..", "..", "audio"))
RATE = 48000

# The sounds shipped, by their ids in project.json (the file is audio/<id>.wav).
SHIPPED = ["lance", "blaster", "hit_taken", "system_damaged", "bump", "bump_heavy", "hit_given", "explosion",
           "launch", "hail", "klaxon", "menu_move", "menu_confirm", "ui_refused", "deal", "menu_departure",
           "gun_ready", "ship_engines_start", "ship_hum", "craft_engines_start", "craft_hum", "drive_slowing",
           "pass_by", "pod_rush", "engine_room_open", "chart_mine", "bay_arrival", "bay_doors", "bay_doors_open",
           "bay_turn", "call_ringing", "call_waiting", "call_urgent", "call_live", "call_hung_up", "call_ended"]
# The background sounds of places, stereo loops (the file is audio/<id>.flac).
AMBIENCE = ["amb_cockpit", "amb_engine_room", "amb_bay"]
# A variant other than the first, where the listener chose one (id: variant number).
VARIANTS = {}

UP_FRAMES = 3 * RATE          # the spin-up: 3.000 s, so the run's loop starts at 3,000 ms
JOIN = int(0.060 * RATE)      # the cross-fades of the drive's joins


def read(path, wanted=1):
    """A WAV file's frames as floats in -1 to 1: mono, or (with `wanted` 2) a row of two for each stereo frame."""
    with wave.open(path, "rb") as f:
        rate, channels, width = f.getframerate(), f.getnchannels(), f.getsampwidth()
        raw = f.readframes(f.getnframes())
    if rate != RATE or channels != wanted or width not in (2, 3):
        raise SystemExit(f"{path}: is {rate} Hz, {channels} channels, {8 * width} bit; "
                         f"wanted {RATE} Hz with {wanted} channel(s)")
    if width == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768.0
    else:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int64)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float64) / float(1 << 23)
    return x.reshape(-1, 2) if wanted == 2 else x


def uniform(count, seed):
    """Floats in 0 to 1 from a SplitMix64 of each frame's number and the seed (no library's generator)."""
    mask = np.uint64((1 << 64) - 1)
    with np.errstate(over="ignore"):
        x = (np.arange(1, count + 1, dtype=np.uint64) + np.uint64(seed) * np.uint64(0x9E3779B97F4A7C15)) & mask
        x = (x ^ (x >> np.uint64(30))) * np.uint64(0xBF58476D1CE4E5B9)
        x = (x ^ (x >> np.uint64(27))) * np.uint64(0x94D049BB133111EB)
        x = x ^ (x >> np.uint64(31))
    return (x >> np.uint64(11)).astype(np.float64) / float(1 << 53)


def to_16(x, seed):
    """16-bit frames with a triangular dither of one step."""
    dither = uniform(len(x), seed) - uniform(len(x), seed + 7919)
    return np.clip(np.round(x * 32767.0 + dither), -32768, 32767).astype("<i2")


def crossfade(a, b):
    """From `a` into `b` (as long as each other), keeping the power of the sum: weights (1 - t) and t scaled by
    1 / sqrt((1 - t)^2 + t^2 + 2 r t (1 - t)), r the correlation of the two (Pearson's, at least -0.8, the scale
    then staying under 2.3)."""
    t = np.linspace(0.0, 1.0, len(a))
    r = max(-0.8, float(np.sum(a * b) / np.sqrt(np.sum(a * a) * np.sum(b * b))))
    k = 1.0 / np.sqrt((1.0 - t) ** 2 + t ** 2 + 2.0 * r * t * (1.0 - t))
    return a * (1.0 - t) * k + b * t * k


def trimmed(x, head=True):
    """A one-shot without the stretches below -60 dB of full scale before it and after it (the render keeps a tail
    down to 70 dB under each sound's own peak, much of it below what the mixer's 16 bits at the cue's volume can
    carry): it starts 1 ms before its first frame above -60 dB, rising over that millisecond, and ends 20 ms after its
    last, the last 20 ms faded. `head=False` keeps the start as it is (a start that is a join)."""
    loud = np.nonzero(np.abs(x) > 10.0 ** (-60.0 / 20.0))[0]
    if not len(loud):
        return x
    start = max(0, loud[0] - RATE // 1000) if head else 0
    end = min(len(x), loud[-1] + 1 + RATE // 50)
    y = x[start:end].copy()
    tail = min(RATE // 50, len(y))
    y[-tail:] *= 0.5 + 0.5 * np.cos(np.linspace(0.0, np.pi, tail))
    if head:
        rise = min(RATE // 1000, len(y))
        y[:rise] *= 0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, rise))
    return y


def write(path, frames):
    with wave.open(path, "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(frames.tobytes())


def write_bed(path, x, seed):
    """A stereo loop (a row of two for each frame) as a 16-bit FLAC file."""
    frames = np.column_stack((to_16(x[:, 0], seed), to_16(x[:, 1], seed + 15101)))
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                    "-c:a", "flac", "-compression_level", "8", "-map_metadata", "-1", "-fflags", "+bitexact",
                    "-flags:a", "+bitexact", path], input=frames.tobytes(), check=True)


def seed_of(name):
    return sum((i + 1) * ord(c) for i, c in enumerate(name)) + 1207


def main(argv):
    args = argv[1:]
    out = DEFAULT_OUT
    if "--out" in args:
        at = args.index("--out")
        out = args[at + 1]
        del args[at:at + 2]
    if len(args) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    render = args[0]
    with open(os.path.join(render, "resolved.json"), encoding="utf-8") as f:
        sounds = {s["id"]: s for s in json.load(f)["sounds"]}

    def master(sid, channels=1):
        n = VARIANTS.get(sid, 1)
        variant = next(v for v in sounds[sid]["variants"] if v["n"] == n)
        return read(os.path.join(render, variant["file"]), channels), variant["gain_db"]

    os.makedirs(out, exist_ok=True)
    written = []
    for sid in SHIPPED:
        if sid not in sounds:
            print(f"{sid}: not in {render}: not written", file=sys.stderr)
            continue
        x, _ = master(sid)
        write(os.path.join(out, sid + ".wav"), to_16(trimmed(x), seed_of(sid)))
        written.append(sid)

    for sid in AMBIENCE:
        if sid not in sounds:
            print(f"{sid}: not in {render}: not written", file=sys.stderr)
            continue
        write_bed(os.path.join(out, sid + ".flac"), master(sid, 2)[0], seed_of(sid))
        written.append(sid)

    if all(s in sounds for s in ("drive_spin_up", "drive_loop", "drive_spin_down")):
        loop, loop_gain = master("drive_loop")
        up, up_gain = master("drive_spin_up")
        down, down_gain = master("drive_spin_down")
        up = up[:UP_FRAMES] * 10.0 ** ((loop_gain - up_gain) / 20.0)
        down = down * 10.0 ** ((loop_gain - down_gain) / 20.0)
        up = np.concatenate((up[:-JOIN], crossfade(up[-JOIN:], loop[-JOIN:])))
        down = trimmed(np.concatenate((crossfade(loop[:JOIN], down[:JOIN]), down[JOIN:])), head=False)
        up16, loop16, down16 = to_16(up, seed_of("drive_spin_up")), to_16(loop, seed_of("drive_loop")), \
            to_16(down, seed_of("drive_spin_down"))
        write(os.path.join(out, "drive_spin_up.wav"), up16)
        write(os.path.join(out, "drive_loop.wav"), loop16)
        write(os.path.join(out, "drive_spin_down.wav"), down16)
        write(os.path.join(out, "drive_run.wav"), np.concatenate((up16, loop16)))
        written += ["drive_spin_up", "drive_loop", "drive_spin_down", "drive_run"]
    else:
        print("the drive's sounds are not all in the render: not written", file=sys.stderr)
    print(f"wrote {len(written)} files into {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
