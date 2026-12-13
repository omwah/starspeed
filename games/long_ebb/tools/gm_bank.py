#!/usr/bin/env python3
"""Writes the game's SoundFont, music/ebb.sf2: a General MIDI bank cut down from MuseScore's
"MS Basic" bank, with a few drums on bank 128 and the three Ebb instruments of bank.py on bank 1.

    python3 tools/gm_bank.py --source "$MS_BASIC" [out.sf2]
    python3 tools/gm_bank.py --source "$MS_BASIC" --plan        what would be kept, and its size
    python3 tools/gm_bank.py --check [bank.sf2]                    the bank against the reader's rules

The source is MuseScore's "MS Basic.sf3" (MIT; its notice is LICENSE-MS-BASIC.md), at the
MuseScore repository's commit named in SOURCE_URL; its SHA-256 is checked. Keep it outside the
repository ($MS_BASIC is its path; Git ignores *.sf3). What is kept and how
it is changed is described in tools/audio.md, "The bank": in short, bank 0 programs 0-127 and
a sparse kit on bank 128 preset 0; one velocity layer (the one a key struck at VELOCITY sounds);
stereo pairs mixed to one mono sample; neighbouring zones within WIDEST_SPAN keys played by one
sample; samples above RATE_CAP made slower by a small ratio; looped samples cut after their
loop (a loop ending after LATEST_LOOP_END replaced by a shorter one, faded at its join),
unlooped ones cut at MOST_SECONDS with a fade.

Needs numpy, scipy and SoX with Ogg Vorbis (to decode the source's samples). The same source
and the same tools give the same bytes; another machine's decoder or mathematics library
could differ in a last bit.
"""
import argparse
import hashlib
import math
import os
import struct
import subprocess
import sys

sys.dont_write_bytecode = True

import bank

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(HERE, "..", "music", "ebb.sf2")

SOURCE_URL = ("https://raw.githubusercontent.com/musescore/MuseScore/"
              "32f0a26e5b70d784a891a3637f32124431abed6f/share/sound/MS%20Basic.sf3")
SOURCE_SHA256 = "5ea2375e8bd7d8e71def1036978c1621e85b66934169b6a2744b27b9b3c2d99c"

VELOCITY = 80            # the velocity layer kept: the one a key struck this hard sounds
RATE_CAP = 22050         # samples faster than this are made slower by one of RATIOS
LOW_RATE_CAP = 16000     # ...or than this, for a sample whose root key is below LOW_ROOT
LOW_ROOT = 48            # (C3: such a low sound has little above the cap's half)
DRUM_RATE_CAP = 32000    # ...or than this, for the kit's (its hi-hats and cymbals are high)
RATIOS = ((1, 1), (3, 4), (2, 3), (1, 2), (1, 3), (1, 4))
SHORTEST_LOOP = 2000     # a looped sample whose loop is shorter (in frames) keeps its rate
MOST_SECONDS = 1.5       # an unlooped sample is cut here...
FADE_SECONDS = 0.4       # ...fading out over its last part
DRUM_MOST_SECONDS = 1.5  # (the kit's cymbals ring longest)
LATEST_LOOP_END = 0.8    # seconds: a loop ending later is replaced by one ending here...
NEW_LOOP = 0.4           # ...this long...
CROSSFADE = 0.06         # ...whose end is faded into what comes before its start
ALIGN_SECONDS = 0.01     # how far the new loop's start may move to where the join is most alike
# The source's loops with fewer than 8 frames before them or fewer than 32 in them, kept as
# they are (single cycles of its chip waves, and two loops of its own): check() allows them.
SHORT_LOOPS_OF_THE_SOURCE = {b"Xylophone C8", b"Windchimes", b"pulse 4-9", b"square-9", b"sawb-8",
                             b"sawb-9", b"saw-9", b"Celesta C7"}
MOST_SWING_DB = 1.5     # a new loop whose loudness strays further from its mean is not made
WIDEST_SPAN = 8         # keys: neighbouring zones within this are played by one sample
AFTER_LOOP = 8           # frames of the loop again after its end, for the reader's interpolation
GAP = 46                 # frames of silence after each sample, as the format asks
EBB_BANK = 1             # the bank of the three Ebb instruments

# The kit (bank 128, preset 0): kick, snare, hi-hats, toms, ride and crash, by General MIDI key.
DRUM_KEYS = {
    35: "acoustic bass drum", 36: "bass drum", 38: "acoustic snare", 40: "electric snare",
    41: "low floor tom", 42: "closed hi-hat", 43: "high floor tom", 44: "pedal hi-hat",
    45: "low tom", 46: "open hi-hat", 47: "low-mid tom", 48: "hi-mid tom", 49: "crash cymbal 1",
    50: "high tom", 51: "ride cymbal 1", 57: "crash cymbal 2", 59: "ride cymbal 2",
}

# Generators by number.
START, END, LOOP_START, LOOP_END, START_COARSE = 0, 1, 2, 3, 4
END_COARSE, PAN, INSTRUMENT, KEY_RANGE, VEL_RANGE = 12, 17, 41, 43, 44
LOOP_START_COARSE, LOOP_END_COARSE, SAMPLE_ID, SAMPLE_MODES, ROOT_KEY = 45, 50, 53, 54, 58
ADDRESS = {START, END, LOOP_START, LOOP_END, START_COARSE, END_COARSE, LOOP_START_COARSE,
           LOOP_END_COARSE}
MONO, RIGHT, LEFT, COMPRESSED = 1, 2, 4, 0x10


def signed(amount):
    return amount - 65536 if amount >= 32768 else amount


# ---- reading a SoundFont (2 or 3) ----

class Source:
    """The parts of a bank: presets and instruments as lists of zones, a zone being
    (generators as a list of (operator, raw amount), modulators as raw 10-byte records)."""

    def __init__(self, data):
        self.data = data
        lists = {}
        at = 12
        while at + 12 <= len(data):
            size = struct.unpack_from("<I", data, at + 4)[0]
            lists[data[at + 8:at + 12]] = (at + 12, at + 8 + size)
            at += 8 + size + (size & 1)
        self.parts = {}
        for name in (b"sdta", b"pdta"):
            at, end = lists[name]
            while at + 8 <= end:
                size = struct.unpack_from("<I", data, at + 4)[0]
                self.parts[data[at:at + 4]] = (at + 8, size)
                at += 8 + size + (size & 1)
        self.version = None
        at, end = lists[b"INFO"]
        while at + 8 <= end:
            size = struct.unpack_from("<I", data, at + 4)[0]
            if data[at:at + 4] == b"ifil":
                self.version = struct.unpack_from("<H", data, at + 8)[0]
            at += 8 + size + (size & 1)

        def records(name, fmt):
            at, size = self.parts[name]
            step = struct.calcsize(fmt)
            return [struct.unpack_from(fmt, data, at + i) for i in range(0, size, step)]

        phdr = records(b"phdr", "<20sHHHIII")
        pbag, ibag = records(b"pbag", "<HH"), records(b"ibag", "<HH")
        pgen, igen = records(b"pgen", "<HH"), records(b"igen", "<HH")
        pmod_at, _ = self.parts[b"pmod"]
        imod_at, _ = self.parts[b"imod"]
        inst = records(b"inst", "<20sH")
        self.samples = [{"name": r[0].split(b"\0")[0], "start": r[1], "end": r[2],
                         "loop_start": r[3], "loop_end": r[4], "rate": r[5], "root": r[6],
                         "correction": r[7], "link": r[8], "type": r[9]}
                        for r in records(b"shdr", "<20sIIIIIBbHH")[:-1]]

        def zones(first, last, bags, gens, mod_at):
            out = []
            for b in range(first, last):
                g = [tuple(x) for x in gens[bags[b][0]:bags[b + 1][0]]]
                m = [data[mod_at + 10 * i:mod_at + 10 * i + 10]
                     for i in range(bags[b][1], bags[b + 1][1])]
                out.append((g, m))
            return out

        self.presets = [{"name": p[0].split(b"\0")[0], "preset": p[1], "bank": p[2],
                         "zones": zones(p[3], phdr[i + 1][3], pbag, pgen, pmod_at)}
                        for i, p in enumerate(phdr[:-1])]
        self.instruments = [{"name": n[0].split(b"\0")[0],
                             "zones": zones(n[1], inst[i + 1][1], ibag, igen, imod_at)}
                            for i, n in enumerate(inst[:-1])]

    def frames(self, index):
        """A sample's frames as floats in -1..1 (decoded with SoX if compressed: its decoder,
        libvorbisfile, gives the frames the stream's last granule position counts, as the
        format means; ffmpeg's gives some samples 128 frames more or fewer)."""
        import numpy as np
        s = self.samples[index]
        at, _ = self.parts[b"smpl"]
        if s["type"] & COMPRESSED:
            ogg = self.data[at + s["start"]:at + s["end"]]
            name = s["name"].decode("latin-1")
            try:
                done = subprocess.run(
                    ["sox", "-D", "-t", "ogg", "-", "-t", "f32", "-c", "1", "-"],
                    input=ogg, capture_output=True)
            except FileNotFoundError:
                raise SystemExit("gm_bank.py needs SoX (`sox`, with Ogg Vorbis) to decode the "
                                 "source's samples, and it is not on the PATH")
            if done.returncode != 0 or not done.stdout:
                said = done.stderr.decode("utf-8", "replace").strip()
                raise SystemExit(f"SoX could not decode the sample {name!r} "
                                 f"(exit {done.returncode}): {said or 'it said nothing'}")
            return np.frombuffer(done.stdout, dtype="<f4").astype(np.float64)
        raw = self.data[at + 2 * s["start"]:at + 2 * s["end"]]
        return np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0

    def loop_of(self, index):
        """A sample's loop, in frames from its start."""
        s = self.samples[index]
        if s["type"] & COMPRESSED:            # (an SF3 bank keeps loops from the sample's start)
            return s["loop_start"], s["loop_end"]
        return s["loop_start"] - s["start"], s["loop_end"] - s["start"]


def generators(gens):
    return {op: amount for op, amount in gens}


def key_range(gens):
    amount = generators(gens).get(KEY_RANGE)
    return (0, 127) if amount is None else (amount & 0xFF, amount >> 8)


def vel_range(gens):
    amount = generators(gens).get(VEL_RANGE)
    return (0, 127) if amount is None else (amount & 0xFF, amount >> 8)


def split_global(zones, last_op):
    """A list of zones' global zone (or None) and the others."""
    if zones and last_op not in generators(zones[0][0]):
        return zones[0], zones[1:]
    return None, [z for z in zones if last_op in generators(z[0])]


def without(gens, ops):
    return [(op, amount) for op, amount in gens if op not in ops]


def ordered(gens):
    """Generators in the order the format asks: key range, velocity range, ..., then the
    instrument or sample."""
    first = [g for g in gens if g[0] == KEY_RANGE] + [g for g in gens if g[0] == VEL_RANGE]
    last = [g for g in gens if g[0] in (INSTRUMENT, SAMPLE_ID)]
    rest = [g for g in gens if g[0] not in (KEY_RANGE, VEL_RANGE, INSTRUMENT, SAMPLE_ID)]
    return first + rest + last


# ---- choosing what is kept ----

def thin(zones, root_of):
    """Fewer zones: an instrument's zones are put in layers that do not overlap, and in each
    layer neighbouring zones whose keys together span at most WIDEST_SPAN are played by the
    one whose root key is nearest their middle, over all their keys."""
    order = sorted(range(len(zones)), key=lambda i: key_range(zones[i][0]))
    layers = []
    for i in order:
        low, _ = key_range(zones[i][0])
        for layer in layers:
            if key_range(zones[layer[-1]][0])[1] < low:
                layer.append(i)
                break
        else:
            layers.append([i])
    kept = {}
    for layer in layers:
        groups = []
        for i in layer:
            low, high = key_range(zones[i][0])
            if groups:
                g_low = key_range(zones[groups[-1][0]][0])[0]
                g_high = key_range(zones[groups[-1][-1]][0])[1]
                if low == g_high + 1 and high - g_low + 1 <= WIDEST_SPAN:
                    groups[-1].append(i)
                    continue
            groups.append([i])
        for group in groups:
            low = key_range(zones[group[0]][0])[0]
            high = key_range(zones[group[-1]][0])[1]
            middle = (low + high) / 2
            best = min(group, key=lambda i: (abs(root_of(zones[i]) - middle), i))
            gens, mods, key = zones[best]
            kept[best] = (without(gens, {KEY_RANGE}) + [(KEY_RANGE, low | (high << 8))], mods, key)
    return [kept[i] for i in sorted(kept)]


def plan(source):
    """The presets kept, their instruments and the samples to make. A sample to make is a key
    (source sample, its stereo partner or -1, start, end, loop start and loop end offsets, looped)."""
    kept_presets = [p for p in source.presets
                    if p["bank"] == 0 or (p["bank"] == 128 and p["preset"] == 0)]
    kept_presets.sort(key=lambda p: (p["bank"], p["preset"]))
    keys_of = {}            # instrument -> the keys it must still play
    melodic = set()         # instruments a melodic preset plays
    presets = []

    def drums_only(index):
        return index not in melodic

    for p in kept_presets:
        drums = p["bank"] == 128
        glob, zones = split_global(p["zones"], INSTRUMENT)
        out = [] if glob is None else [(without(glob[0], {VEL_RANGE}), glob[1])]
        for gens, mods in zones:
            low, high = vel_range(gens)
            if not low <= VELOCITY <= high:
                continue
            k0, k1 = key_range(gens)
            keys = {k for k in range(k0, k1 + 1) if not drums or k in DRUM_KEYS}
            if not keys:
                continue
            if any(op in ADDRESS and signed(a) != 0 for op, a in gens):
                raise SystemExit(f"{p['name']}: a preset zone moves a sample's addresses")
            instrument = generators(gens)[INSTRUMENT]
            keys_of.setdefault(instrument, set()).update(keys)
            if not drums:
                melodic.add(instrument)
            out.append((without(gens, {VEL_RANGE}), mods))
        presets.append({"name": p["name"], "preset": p["preset"], "bank": p["bank"], "zones": out})

    instruments = {}
    for index in sorted(keys_of):
        source_inst = source.instruments[index]
        glob, zones = split_global(source_inst["zones"], SAMPLE_ID)
        g = generators(glob[0]) if glob else {}
        kept = []
        for gens, mods in zones:
            low, high = vel_range(gens)
            k0, k1 = key_range(gens)
            if low <= VELOCITY <= high and any(k0 <= k <= k1 for k in keys_of[index]):
                kept.append([gens, mods])
        # Stereo pairs: the right zone goes, and the left one plays both, mixed, in the middle.
        partner = {}
        dropped = set()
        for i, (gens, _) in enumerate(kept):
            s = generators(gens)[SAMPLE_ID]
            sample = source.samples[s]
            if not sample["type"] & RIGHT:
                continue
            # (The source's links are all 0, so the left zone is the one over the same keys
            # with a left sample of the same length of loop.)
            for j, (other, _) in enumerate(kept):
                o = generators(other)[SAMPLE_ID]
                if (j != i and j not in dropped and j not in partner
                        and source.samples[o]["type"] & LEFT
                        and (sample["link"] in (0, o))
                        and source.loop_of(o) == source.loop_of(s)
                        and key_range(other) == key_range(gens)):
                    dropped.add(i)
                    pan = lambda z: signed(generators(z).get(PAN, g.get(PAN, 0)))
                    partner[j] = (s, (pan(gens) + pan(other)) // 2)
                    break
        out_zones = []
        for j, (gens, mods) in enumerate(kept):
            if j in dropped:
                continue
            z = generators(gens)

            def effective(op):
                return signed(z.get(op, g.get(op, 0)))

            mode = (z.get(SAMPLE_MODES, g.get(SAMPLE_MODES, 0))) & 3
            key = (z[SAMPLE_ID], partner[j][0] if j in partner else -1,
                   effective(START) + 32768 * effective(START_COARSE),
                   effective(END) + 32768 * effective(END_COARSE),
                   effective(LOOP_START) + 32768 * effective(LOOP_START_COARSE),
                   effective(LOOP_END) + 32768 * effective(LOOP_END_COARSE),
                   mode in (1, 3))
            new = without(gens, ADDRESS | {VEL_RANGE})
            if j in partner:
                new = without(new, {PAN}) + [(PAN, partner[j][1] & 0xFFFF)]
            if mode == 3:            # (the sample is cut after its loop, so it loops on in release)
                new = without(new, {SAMPLE_MODES}) + [(SAMPLE_MODES, 1)]
            out_zones.append((new, mods, key))
        if not drums_only(index):
            out_zones = thin(out_zones, lambda z: generators(z[0]).get(
                ROOT_KEY, source.samples[z[2][0]]["root"]))
        glob_out = None if glob is None else (without(glob[0], ADDRESS | {VEL_RANGE}), glob[1])
        if glob is not None and generators(glob[0]).get(SAMPLE_MODES, 0) & 3 == 3:
            glob_out = (without(glob_out[0], {SAMPLE_MODES}) + [(SAMPLE_MODES, 1)], glob_out[1])
        instruments[index] = {"name": source_inst["name"], "global": glob_out, "zones": out_zones}
    # (An instrument left with no sample, such as the kit's for keys it no longer has, goes, and
    # so do the preset zones that name it.)
    empty = {index for index, inst in instruments.items() if not inst["zones"]}
    for p in presets:
        p["zones"] = [(gens, mods) for gens, mods in p["zones"]
                      if generators(gens).get(INSTRUMENT) not in empty]
        if not any(INSTRUMENT in generators(gens) for gens, _ in p["zones"]):
            raise SystemExit(f"{p['name']}: nothing is left of it")
    for index in empty:
        del instruments[index]
    return presets, instruments


def loop_plan(rate, start, loop_start, loop_end):
    """Where a looped sample's loop will be (in the source's frames) and whether it is a new
    one that needs its join faded."""
    latest = start + int(LATEST_LOOP_END * rate)
    if loop_end <= latest:
        return loop_start, loop_end, False
    return latest - int(NEW_LOOP * rate), latest, True


def ratio_for(rate, looped, loop_frames, root, drum):
    if looped and loop_frames < SHORTEST_LOOP:
        return 1, 1
    cap = DRUM_RATE_CAP if drum else LOW_RATE_CAP if root < LOW_ROOT else RATE_CAP
    for up, down in RATIOS:
        if rate * up / down <= cap:
            return up, down
    return RATIOS[-1]


def estimate(source, key, drum):
    """The frames a sample to make will have (before it is made), from the source's lengths."""
    s = source.samples[key[0]]
    if s["type"] & COMPRESSED:
        at, _ = source.parts[b"smpl"]
        page = source.data.rfind(b"OggS", at + s["start"], at + s["end"])
        length = struct.unpack_from("<q", source.data, page + 6)[0]
    else:
        length = s["end"] - s["start"]
    loop_start, loop_end = source.loop_of(key[0])
    start, end = key[2], length + key[3]
    if key[6]:
        ls, le, _ = loop_plan(s["rate"], start, loop_start + key[4], loop_end + key[5])
        frames = le - min(start, ls) + AFTER_LOOP
        loop = le - ls
    else:
        most = (DRUM_MOST_SECONDS if drum else MOST_SECONDS) * s["rate"]
        frames = min(end - start, int(most))
        loop = 0
    up, down = ratio_for(s["rate"], key[6], loop, s["root"], drum)
    return int(frames * up / down) + GAP


def make_sample(source, key, drum):
    """A sample to make: its 16-bit frames, loop (from its start), rate, root key and
    correction."""
    import numpy as np
    from scipy.signal import resample_poly
    index, other, start_off, end_off, ls_off, le_off, looped = key
    s = source.samples[index]
    x = source.frames(index)
    if other >= 0:
        y = source.frames(other)
        n = max(len(x), len(y))
        # (Over the square root of two: what both sides heard at full width, the middle now
        # plays at the level of either.)
        x = (np.pad(x, (0, n - len(x))) + np.pad(y, (0, n - len(y)))) / math.sqrt(2.0)
    loop_start, loop_end = source.loop_of(index)
    loop_start += ls_off
    loop_end += le_off
    stop = len(x) + end_off
    rate = s["rate"]
    whole = x
    new_loop = False
    if looped:
        loop_start, loop_end, new_loop = loop_plan(rate, start_off, loop_start, loop_end)
        first = min(start_off, loop_start)
        if not first <= loop_start < loop_end <= len(x) or loop_end - loop_start < 2:
            raise SystemExit(f"sample {s['name']}: its loop lies outside it")
        if start_off > first:
            raise SystemExit(f"sample {s['name']}: it starts inside its loop")
        if new_loop:
            loop_start = aligned_start(x, loop_start, loop_end, rate, s["root"])
            first = min(start_off, loop_start)
            x = level_loop(x, loop_start, loop_end, rate, s["root"])
        x = x[first:loop_end].copy()
        loop_start -= first
        loop_end -= first
        if new_loop:
            # (The loop's last frames fade into those before its start, so its end runs on
            # into its start as the sound before the start did; both are at one level now, and
            # the start was moved to where the two are most alike. The fade keeps the power of
            # the sum, as far as the two are alike.)
            fade = int(CROSSFADE * rate)
            a = x[loop_end - fade:loop_end].copy()
            b = x[loop_start - fade:loop_start]
            alike = likeness(a, b)
            t = np.linspace(0.0, 1.0, fade)
            norm = np.sqrt((1.0 - t) ** 2 + t ** 2 + 2.0 * (1.0 - t) * t * alike)
            x[loop_end - fade:loop_end] = (a * (1.0 - t) + b * t) / norm
        up, down = ratio_for(rate, True, loop_end - loop_start, s["root"], drum)
        # (The loop is played on past its end before the rate is changed, so the join stays
        # smooth.)
        cycle = x[loop_start:loop_end]
        extra = np.tile(cycle, 1 + 512 // len(cycle))
        y = resample_poly(np.concatenate((x, extra)), up, down) if (up, down) != (1, 1) else \
            np.concatenate((x, extra))
        new_start = int(round(loop_start * up / down))
        new_end = int(round(loop_end * up / down))
        y = y[:new_end + AFTER_LOOP]
        swing = None
        if new_loop:
            swing = loop_swing(y, new_start, new_end, rate * up / down, s["root"])
            if swing > MOST_SWING_DB:
                # (A loop that would still throb is not made: the sample runs to its cut.)
                looped = False
    if not looped:
        x = whole[start_off:stop]
        most = int((DRUM_MOST_SECONDS if drum else MOST_SECONDS) * rate)
        if len(x) > most:
            x = x[:most].copy()
            fade = int(FADE_SECONDS * rate)
            x[-fade:] *= 0.5 + 0.5 * np.cos(np.linspace(0.0, math.pi, fade))
        up, down = ratio_for(rate, False, 0, s["root"], drum)
        y = resample_poly(x, up, down) if (up, down) != (1, 1) else x
        new_start = new_end = 0
    new_rate = int(round(rate * up / down))
    peak = float(np.max(np.abs(y))) if len(y) else 0.0
    if peak * 32768.0 > 32767.0:          # (a mix of two sides that would clip is turned down)
        y = y * (32767.0 / 32768.0 / peak)
    pcm = np.round(y * 32768.0).astype("<i2")
    if not looped:
        # (No loop is played; a harmless one is named near the end for readers that ask for one.)
        new_start, new_end = (len(pcm) - 40, len(pcm) - 8) if len(pcm) >= 48 else (0, 0)
    return {"name": s["name"], "pcm": pcm.tobytes(), "frames": len(pcm), "loop": (new_start, new_end),
            "rate": new_rate, "root": s["root"], "correction": s["correction"],
            "looped": looped, "new_loop": new_loop, "swing": swing if looped else None}


def likeness(a, b):
    """The correlation of two stretches of sound, -1 to 1 (0 if either is silent)."""
    import numpy as np
    energy = math.sqrt(float(np.dot(a, a)) * float(np.dot(b, b)))
    return float(np.dot(a, b)) / energy if energy > 0.0 else 0.0


def aligned_start(x, loop_start, loop_end, rate, root):
    """The start of a new loop moved by up to a cycle of its root (at least ALIGN_SECONDS) to
    where the sound before it is most like the sound before the loop's end, so the faded join
    neither cancels nor doubles. The first such start, on a tie."""
    fade = int(CROSSFADE * rate)
    reach = max(int(ALIGN_SECONDS * rate), int(rate / bank.key_frequency(root)) + 1)
    a = x[loop_end - fade:loop_end]
    best, best_start = -2.0, loop_start
    for start in range(max(fade, loop_start - reach), loop_start + reach + 1):
        alike = likeness(a, x[start - fade:start])
        if alike > best:
            best, best_start = alike, start
    return best_start


def window_for(rate, root):
    """The frames over which a loudness is measured: 20 ms, or two cycles of a low root."""
    return max(int(0.02 * rate), int(2.0 * rate / bank.key_frequency(root)))


def moving_rms(x, width):
    """The RMS of `x` over a window of `width` frames centred on each frame."""
    import numpy as np
    power = np.concatenate(([0.0], np.cumsum(x * x)))
    half = width // 2
    index = np.arange(len(x))
    low = np.clip(index - half, 0, len(x))
    high = np.clip(index + half + 1, 0, len(x))
    return np.sqrt((power[high] - power[low]) / np.maximum(high - low, 1))


def level_loop(x, loop_start, loop_end, rate, root):
    """`x` with its new loop, and the fade before it, held at the level the sound has where the
    fade begins: a sound dying away through the loop would otherwise rise at every join."""
    import numpy as np
    fade = int(CROSSFADE * rate)
    begin = loop_start - fade
    level = moving_rms(x, window_for(rate, root))
    floor = 1e-4
    target = max(level[begin], floor)
    gain = target / np.maximum(level[begin:loop_end], floor)
    out = x.copy()
    out[begin:loop_end] *= np.clip(gain, 0.25, 4.0)
    return out


def loop_swing(y, loop_start, loop_end, rate, root):
    """How far, in dB, the loudness of a loop played twice over strays from its mean: the RMS
    of windows (window_for) a half window apart, against their mean power."""
    import numpy as np
    width = window_for(rate, root)
    played = np.tile(y[loop_start:loop_end], 2)
    powers = np.array([np.mean(played[i:i + width] ** 2)
                       for i in range(0, len(played) - width + 1, max(1, width // 2))])
    mean = float(np.mean(powers))
    if mean <= 0.0:
        return 0.0
    return float(np.max(np.abs(10.0 * np.log10(np.maximum(powers, 1e-20) / mean))))


# ---- writing ----

def ebb_parts():
    """The three Ebb instruments of bank.py: their samples and zones, on bank EBB_BANK."""
    import numpy as np
    samples, instruments, presets = [], [], []
    for instrument in bank.INSTRUMENTS:
        wave_, loop_start, loop_end = bank.sample_of(instrument)
        pcm = np.array([int(round(v * 32767.0)) for v in wave_], dtype="<i2")
        samples.append({"name": instrument["name"].encode("ascii"), "pcm": pcm.tobytes(),
                        "frames": len(pcm), "loop": (loop_start, loop_end),
                        "rate": bank.SAMPLE_RATE, "root": instrument["root"], "correction": 0})
        instruments.append({"name": instrument["name"].encode("ascii"),
                            "zones": [(list(bank.zone_generators(instrument, None)), [])]})
        presets.append({"name": instrument["name"].encode("ascii"), "preset": instrument["preset"],
                        "bank": EBB_BANK, "instrument": len(instruments) - 1})
    return samples, instruments, presets


def padded(text, size=20):
    raw = text[: size - 1]
    return raw + b"\0" * (size - len(raw))


def write(presets, instruments, samples, info):
    """The bank's bytes. `instruments` are {"name", "zones": [(gens, mods)]} whose sample IDs
    index `samples`; `presets` are {"name", "preset", "bank", "zones": [(gens, mods)]} whose
    instrument generators index `instruments`."""
    smpl, shdr = [], b""
    at = 0
    for s in samples:
        smpl.append(s["pcm"])
        smpl.append(b"\0\0" * GAP)
        ls, le = s["loop"]
        shdr += padded(s["name"]) + struct.pack(
            "<IIIIIBbHH", at, at + s["frames"], at + ls, at + le, s["rate"], s["root"],
            s["correction"], 0, MONO)
        at += s["frames"] + GAP
    shdr += padded(b"EOS") + b"\0" * 26

    def section(headers, header_bytes):
        heads, bags, gens, mods = b"", b"", b"", b""
        gen_count = mod_count = bag_count = 0
        for h in headers:
            heads += header_bytes(h, bag_count)
            for zone_gens, zone_mods in h["zones"]:
                bags += struct.pack("<HH", gen_count, mod_count)
                bag_count += 1
                for op, amount in ordered(zone_gens):
                    gens += struct.pack("<HH", op, amount & 0xFFFF)
                    gen_count += 1
                for m in zone_mods:
                    mods += m
                    mod_count += 1
        bags += struct.pack("<HH", gen_count, mod_count)
        return heads, bags, gens + b"\0" * 4, mods + b"\0" * 10, bag_count

    phdr, pbag, pgen, pmod, pcount = section(
        presets, lambda p, n: padded(p["name"]) + struct.pack("<HHHIII", p["preset"], p["bank"],
                                                              n, 0, 0, 0))
    phdr += padded(b"EOP") + struct.pack("<HHHIII", 0, 0, pcount, 0, 0, 0)
    inst, ibag, igen, imod, icount = section(
        instruments, lambda i, n: padded(i["name"]) + struct.pack("<H", n))
    inst += padded(b"EOI") + struct.pack("<H", icount)

    info_bytes = b"INFO" + b"".join(
        [bank.chunk(b"ifil", struct.pack("<HH", 2, 1))] +
        [bank.text_chunk(name, text) for name, text in info])
    sdta = b"sdta" + bank.chunk(b"smpl", b"".join(smpl))
    pdta = b"pdta" + b"".join((
        bank.chunk(b"phdr", phdr), bank.chunk(b"pbag", pbag), bank.chunk(b"pmod", pmod),
        bank.chunk(b"pgen", pgen), bank.chunk(b"inst", inst), bank.chunk(b"ibag", ibag),
        bank.chunk(b"imod", imod), bank.chunk(b"igen", igen), bank.chunk(b"shdr", shdr),
    ))
    body = (b"sfbk" + bank.chunk(b"LIST", info_bytes) + bank.chunk(b"LIST", sdta) +
            bank.chunk(b"LIST", pdta))
    return b"RIFF" + struct.pack("<I", len(body)) + body


def read_source(path):
    with open(path, "rb") as f:
        data = f.read()
    digest = hashlib.sha256(data).hexdigest()
    if digest != SOURCE_SHA256:
        raise SystemExit(f"{path}: SHA-256 {digest}, not the {SOURCE_SHA256} of {SOURCE_URL}")
    return Source(data)


def build(source, report=None):
    presets, instruments = plan(source)
    drum_instruments = {generators(g)[INSTRUMENT] for p in presets if p["bank"] == 128
                        for g, _ in p["zones"] if INSTRUMENT in generators(g)}
    # Samples to make, in the order first named.
    keys, drum_of = [], {}
    for index in sorted(instruments):
        for _, _, key in instruments[index]["zones"]:
            if key not in drum_of:
                keys.append(key)
            drum_of[key] = drum_of.get(key, True) and index in drum_instruments
    if report is not None:
        sizes = {}
        for key in keys:
            sizes[key] = estimate(source, key, drum_of[key])
        for p in presets:
            used = {k for g, _ in p["zones"] if INSTRUMENT in generators(g)
                    for _, _, k in instruments[generators(g)[INSTRUMENT]]["zones"]}
            report.append((p["bank"], p["preset"], p["name"].decode("latin-1"),
                           len(used), 2 * sum(sizes[k] for k in used)))
        report.append(("all", len(keys), 2 * sum(sizes.values())))
        return None
    sample_index = {key: i for i, key in enumerate(keys)}
    samples = [make_sample(source, key, drum_of[key]) for key in keys]
    swings = sorted(s["swing"] for s in samples if s["swing"] is not None)
    if any(swing > MOST_SWING_DB for swing in swings):
        raise SystemExit("a new loop strays more than MOST_SWING_DB from its level")
    unlooped = sum(1 for s in samples if s["new_loop"] and not s["looped"])
    if swings:
        print(f"new loops: {len(swings)} made, the largest straying {swings[-1]:.2f} dB, the "
              f"median {swings[len(swings) // 2]:.2f} dB; {unlooped} run to their cut instead",
              file=sys.stderr)
    instrument_index = {index: i for i, index in enumerate(sorted(instruments))}
    out_instruments = []
    for index in sorted(instruments):
        inst = instruments[index]
        zones = [] if inst["global"] is None else [inst["global"]]
        for gens, mods, key in inst["zones"]:
            gens = without(gens, {SAMPLE_ID}) + [(SAMPLE_ID, sample_index[key])]
            if key[6] and not samples[sample_index[key]]["looped"]:
                gens = without(gens, {SAMPLE_MODES}) + [(SAMPLE_MODES, 0)]
            zones.append((gens, mods))
        out_instruments.append({"name": inst["name"], "zones": zones})
    out_presets = []
    for p in presets:
        zones = []
        for gens, mods in p["zones"]:
            g = generators(gens)
            if INSTRUMENT in g:
                gens = without(gens, {INSTRUMENT}) + [(INSTRUMENT, instrument_index[g[INSTRUMENT]])]
            zones.append((gens, mods))
        out_presets.append(dict(p, zones=zones))
    ebb_samples, ebb_instruments, ebb_presets = ebb_parts()
    for i, inst in enumerate(ebb_instruments):
        gens, mods = inst["zones"][0]
        gens = [(op, len(samples) + i if op == SAMPLE_ID else amount) for op, amount in gens]
        out_instruments.append({"name": inst["name"], "zones": [(gens, mods)]})
    for p in ebb_presets:
        out_presets.append({"name": p["name"], "preset": p["preset"], "bank": p["bank"],
                            "zones": [([(INSTRUMENT, len(out_instruments) - 3 + p["instrument"])], [])]})
    samples += ebb_samples
    out_presets.sort(key=lambda p: (p["bank"], p["preset"]))
    info = (
        (b"isng", "EMU8000"),
        (b"INAM", "The Long Ebb General MIDI"),
        (b"ICOP", "Frank Wen 2000-02, Michael Cowgill 2014-17, S. Christian Collins 2018-19; "
                  "Ebb instruments CC0 1.0"),
        (b"ICMT", "Cut down from MuseScore's MS Basic (MIT, see LICENSE-MS-BASIC.md) by "
                  "gm_bank.py: one velocity layer, mono, slower rates, shorter samples, "
                  "a sparse kit; bank 1 holds the Ebb instruments of bank.py"),
        (b"ISFT", "gm_bank.py"),
    )
    return write(out_presets, out_instruments, samples, info)


def check(data):
    """The faults a careful reader would refuse the bank for: bank.py's rules, but the source's
    own loops named in SHORT_LOOPS_OF_THE_SOURCE, which have fewer than 8 frames before them or
    fewer than 32 in them (the game's player and FluidSynth play them)."""
    names = {}
    source = Source(data)
    for index, sample in enumerate(source.samples):
        names[index] = sample["name"]
    faults = []
    for fault in bank.check(data):
        if fault.endswith("has too little around or within its loop"):
            index = int(fault.split()[1])
            if names.get(index) in SHORT_LOOPS_OF_THE_SOURCE:
                continue
        faults.append(fault)
    return faults


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--source", help='the source bank, MuseScore\'s "MS Basic.sf3"')
    parser.add_argument("--plan", action="store_true", help="print what would be kept")
    parser.add_argument("--check", action="store_true", help="check a bank")
    parser.add_argument("out", nargs="?", default=DEFAULT_OUT)
    args = parser.parse_args(argv[1:])
    if args.check:
        with open(args.out, "rb") as f:
            faults = check(f.read())
        for fault in faults:
            print("FAULT: " + fault, file=sys.stderr)
        if not faults:
            print(f"{os.path.relpath(args.out)}: a bank of the form the game reads")
        return 1 if faults else 0
    if not args.source:
        parser.error("--source is needed to make the bank")
    source = read_source(args.source)
    if args.plan:
        report = []
        build(source, report)
        for row in report:
            print(*row, sep="\t")
        return 0
    data = build(source)
    with open(args.out, "wb") as f:
        f.write(data)
    print(f"{os.path.relpath(args.out)}: {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
