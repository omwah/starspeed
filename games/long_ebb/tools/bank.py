#!/usr/bin/env python3
"""The three Ebb instruments, each one looped sample built from a single cycle of a few
harmonics, and a SoundFont of them alone.

    python3 tools/bank.py out.sf2
    python3 tools/bank.py --check bank.sf2    checks a bank against a careful reader's rules

The game's SoundFont, music/ebb.sf2, is written by gm_bank.py: a General MIDI bank with these
three instruments on bank 1. The same samples and envelopes are used by tune.py to record the
tune, so the bank and the recording sound alike. Standard library only; the output is the same
bytes on every run.
"""
import math
import os
import struct
import sys

sys.dont_write_bytecode = True

# The samples' rate: a cycle of 128 frames is then the D above middle C (key 62) and a cycle
# of 512 frames the D two octaves below it (key 38), within a two-hundredth of a cent.
SAMPLE_RATE = 37589

# One instrument a voice of the tune. `harmonics` are the steady amplitudes of harmonics
# 1, 2, 3, ...; `bright` is how much stronger the upper harmonics start (they settle over
# the lead-in cycles before the loop); `level` is the sample's peak, of full scale, which
# sets the balance of the three and the loudness of the whole. The envelope is the
# SoundFont's: `attack` in seconds, `decay` and `release` the seconds a fall of 100 dB
# would take, `sustain_cb` the level held, in tenths of a decibel below the peak.
INSTRUMENTS = (
    {
        "name": "Ebb Reed",
        "preset": 0,
        "root": 62,
        "period": 128,
        "lead_in": 12,
        "loop": 4,
        "harmonics": (1.0, 0.16, 0.42, 0.07, 0.19, 0.04, 0.09, 0.02, 0.04, 0.0, 0.02),
        "bright": 0.6,
        "level": 0.225,
        "attack": 0.060,
        "decay": 9.0,
        "sustain_cb": 50,
        "release": 0.45,
    },
    {
        "name": "Ebb Glass",
        "preset": 1,
        "root": 62,
        "period": 128,
        "lead_in": 12,
        "loop": 4,
        "harmonics": (1.0, 0.34, 0.10, 0.17, 0.0, 0.05),
        "bright": 1.5,
        "level": 0.17,
        "attack": 0.006,
        "decay": 4.5,
        "sustain_cb": 200,
        "release": 0.45,
    },
    {
        "name": "Ebb Pipe",
        "preset": 2,
        "root": 38,
        "period": 512,
        "lead_in": 4,
        "loop": 2,
        "harmonics": (1.0, 0.48, 0.20, 0.09, 0.05, 0.02),
        "bright": 0.4,
        "level": 0.26,
        "attack": 0.045,
        "decay": 14.0,
        "sustain_cb": 60,
        "release": 0.45,
    },
)

AFTER_LOOP = 8   # frames of the cycle kept after the loop's end, for the reader's interpolation
GAP = 46         # frames of silence after each sample, as the format asks


def key_frequency(key):
    """The frequency of a MIDI key, with the A above middle C at 440 Hz."""
    return 440.0 * 2.0 ** ((key - 69) / 12.0)


def sample_of(instrument):
    """An instrument's sample as floats within its level, and where its loop starts and ends."""
    period = instrument["period"]
    loop_start = instrument["lead_in"] * period
    loop_end = loop_start + instrument["loop"] * period
    length = loop_end + AFTER_LOOP
    harmonics = instrument["harmonics"]
    out = []
    for n in range(length):
        # (The upper harmonics start stronger and settle, on a raised cosine, by the loop.)
        settle = 0.0
        if n < loop_start:
            settle = 0.5 + 0.5 * math.cos(math.pi * n / loop_start)
        value = 0.0
        for index, amplitude in enumerate(harmonics):
            h = index + 1
            if amplitude == 0.0:
                continue
            weight = amplitude * (1.0 + instrument["bright"] * settle * (h - 1) / len(harmonics))
            value += weight * math.sin(2.0 * math.pi * h * (n % period) / period)
        out.append(value)
    peak = max(abs(v) for v in out)
    scale = instrument["level"] / peak
    return [v * scale for v in out], loop_start, loop_end


def timecents(seconds):
    """A time as the format writes it."""
    return int(round(1200.0 * math.log2(seconds)))


def padded(text, size=20):
    raw = text.encode("ascii")[: size - 1]
    return raw + b"\0" * (size - len(raw))


def chunk(name, body):
    assert len(name) == 4
    if len(body) % 2:
        body += b"\0"
    return name + struct.pack("<I", len(body)) + body


def text_chunk(name, text):
    raw = text.encode("ascii") + b"\0"
    if len(raw) % 2:
        raw += b"\0"
    return chunk(name, raw)


def zone_generators(instrument, sample):
    """An instrument's one zone: (generator, amount) pairs, the sample last."""
    return (
        (43, 0 | (127 << 8)),                      # the keys it plays: all
        (34, timecents(instrument["attack"])),     # attack of the loudness
        (36, timecents(instrument["decay"])),      # decay
        (37, instrument["sustain_cb"]),            # the level held
        (38, timecents(instrument["release"])),    # release
        (54, 1),                                   # the sample loops while the key is held
        (53, sample),                              # the sample (last, as the format asks)
    )


def build():
    """The bank's bytes."""
    smpl = b""
    shdr = b""
    inst = b""
    ibag = b""
    igen = b""
    phdr = b""
    pbag = b""
    pgen = b""
    generators = 0
    for index, instrument in enumerate(INSTRUMENTS):
        wave, loop_start, loop_end = sample_of(instrument)
        start = len(smpl) // 2
        smpl += b"".join(struct.pack("<h", int(round(v * 32767.0))) for v in wave)
        smpl += b"\0\0" * GAP
        shdr += padded(instrument["name"]) + struct.pack(
            "<IIIIIBbHH", start, start + len(wave), start + loop_start, start + loop_end,
            SAMPLE_RATE, instrument["root"], 0, 0, 1)
        inst += padded(instrument["name"]) + struct.pack("<H", index)
        ibag += struct.pack("<HH", generators, 0)
        zone = zone_generators(instrument, index)
        for oper, amount in zone:
            igen += struct.pack("<Hh", oper, amount)
        generators += len(zone)
        phdr += padded(instrument["name"]) + struct.pack(
            "<HHHIII", instrument["preset"], 0, index, 0, 0, 0)
        pbag += struct.pack("<HH", index, 0)
        pgen += struct.pack("<Hh", 41, index)          # the preset's one zone: its instrument
    count = len(INSTRUMENTS)
    shdr += padded("EOS") + struct.pack("<IIIIIBbHH", 0, 0, 0, 0, 0, 0, 0, 0, 0)
    inst += padded("EOI") + struct.pack("<H", count)
    ibag += struct.pack("<HH", generators, 0)
    igen += struct.pack("<Hh", 0, 0)
    phdr += padded("EOP") + struct.pack("<HHHIII", 0, 0, count, 0, 0, 0)
    pbag += struct.pack("<HH", count, 0)
    pgen += struct.pack("<Hh", 0, 0)
    no_modulators = b"\0" * 10

    info = b"INFO" + b"".join((
        chunk(b"ifil", struct.pack("<HH", 2, 1)),
        text_chunk(b"isng", "EMU8000"),
        text_chunk(b"INAM", "The Long Ebb"),
        text_chunk(b"ICOP", "CC0 1.0"),
        text_chunk(b"ICMT", "Three looped single-cycle instruments, written by bank.py"),
        text_chunk(b"ISFT", "bank.py"),
    ))
    sdta = b"sdta" + chunk(b"smpl", smpl)
    pdta = b"pdta" + b"".join((
        chunk(b"phdr", phdr), chunk(b"pbag", pbag), chunk(b"pmod", no_modulators),
        chunk(b"pgen", pgen), chunk(b"inst", inst), chunk(b"ibag", ibag),
        chunk(b"imod", no_modulators), chunk(b"igen", igen), chunk(b"shdr", shdr),
    ))
    body = b"sfbk" + chunk(b"LIST", info) + chunk(b"LIST", sdta) + chunk(b"LIST", pdta)
    return b"RIFF" + struct.pack("<I", len(body)) + body


def check(data):
    """The faults a careful reader would refuse the bank for: its lists, the order of its
    zones, what the zones name, and samples and loops that must end at least two frames
    before the end of the sample data."""
    faults = []

    def chunks(body):
        out = {}
        at = 0
        while at + 8 <= len(body):
            size = struct.unpack_from("<I", body, at + 4)[0]
            if size % 2 or at + 8 + size > len(body) or body[at:at + 4] in out:
                return None
            out[body[at:at + 4]] = body[at + 8:at + 8 + size]
            at += 8 + size
        return out if at == len(body) else None

    if data[:4] != b"RIFF" or data[8:12] != b"sfbk":
        return ["it is no SoundFont 2 bank"]
    if struct.unpack_from("<I", data, 4)[0] != len(data) - 8:
        return ["its length is not the one it states"]
    lists = {}
    at = 12
    while at + 12 <= len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        if data[at:at + 4] != b"LIST" or size < 4 or size % 2 or at + 8 + size > len(data):
            return ["it has a part that is not a list of parts"]
        lists[data[at + 8:at + 12]] = data[at + 12:at + 8 + size]
        at += 8 + size
    if at != len(data):
        return ["it is cut short"]
    sdta = chunks(lists.get(b"sdta", b"")) or {}
    pdta = chunks(lists.get(b"pdta", b"")) or {}
    if b"smpl" not in sdta:
        return faults + ["it has no samples"]
    frames = len(sdta[b"smpl"]) // 2
    sizes = {b"phdr": 38, b"pbag": 4, b"pmod": 10, b"pgen": 4, b"inst": 22, b"ibag": 4,
             b"imod": 10, b"igen": 4, b"shdr": 46}
    for name, size in sizes.items():
        if name not in pdta or len(pdta[name]) % size or len(pdta[name]) < size:
            return faults + [f"it lacks {name.decode()}, or it is of the wrong size"]
    count = {name: len(pdta[name]) // size for name, size in sizes.items()}
    for headers, bag_at, bags, gens, mods in ((b"phdr", 24, b"pbag", b"pgen", b"pmod"),
                                              (b"inst", 20, b"ibag", b"igen", b"imod")):
        zone = [struct.unpack_from("<H", pdta[headers], i * sizes[headers] + bag_at)[0]
                for i in range(count[headers])]
        if zone != sorted(zone) or zone[-1] >= count[bags]:
            faults.append(f"the zones of {headers.decode()} are out of order or missing")
        bag = [struct.unpack_from("<HH", pdta[bags], i * 4) for i in range(count[bags])]
        if bag != sorted(bag) or bag[-1][0] >= count[gens] or bag[-1][1] >= count[mods]:
            faults.append(f"the generators of {bags.decode()} are out of order or missing")
    if min(count[b"phdr"], count[b"inst"], count[b"shdr"]) < 2:
        faults.append("it has no preset, instrument or sample")
    for gens, oper, named in ((b"pgen", 41, b"inst"), (b"igen", 53, b"shdr")):
        for i in range(count[gens]):
            which, amount = struct.unpack_from("<HH", pdta[gens], i * 4)
            if which == oper and amount + 1 >= count[named]:
                faults.append(f"{gens.decode()} names a part of {named.decode()} it lacks")
            if which in (1, 3, 12, 50):
                faults.append("a generator moves a sample's or a loop's end")
    for i in range(count[b"shdr"] - 1):
        start, stop, loop_start, loop_end, rate = struct.unpack_from(
            "<IIIII", pdta[b"shdr"], i * 46 + 20)
        if not start <= loop_start < loop_end <= stop <= frames - 2 or stop < 1:
            faults.append(f"sample {i} or its loop does not lie within the sample data")
        if not 400 <= rate <= 50000:
            faults.append(f"sample {i} has the rate {rate}")
        if loop_start - start < 8 or stop - loop_end < 8 or loop_end - loop_start < 32:
            faults.append(f"sample {i} has too little around or within its loop")
    return faults


def main(argv):
    if len(argv) < 2 or (argv[1] == "--check" and len(argv) < 3):
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    if argv[1] == "--check":
        path = argv[2]
        with open(path, "rb") as f:
            data = f.read()
        faults = check(data)
        if data != build():
            faults.append("it is not what this script writes")
        for fault in faults:
            print("FAULT: " + fault, file=sys.stderr)
        if not faults:
            print(f"{os.path.relpath(path)}: a bank of the form the game reads")
        return 1 if faults else 0
    out = argv[1]
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    data = build()
    with open(out, "wb") as f:
        f.write(data)
    print(f"{os.path.relpath(out)}: {len(data)} bytes, {len(INSTRUMENTS)} instruments")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
