#!/usr/bin/env python3
"""Copies the game's composed music into this directory from the folders it is written in.

    python3 tools/music_import.py [--from DIR] [PIECE ...]   copies every piece, or those named
    python3 tools/music_import.py --list [--from DIR]        says what each piece is and would make

Each piece is written for the Roland MT-32 first, and a General MIDI version is derived from the
same notes, in a folder of its own outside this repository (DIR/<folder>; DIR is $LONG_EBB_MUSIC, or
~/Devel/long_ebb_music, or --from). Its deliverables are in the folder's out/: <name>_mt32.mid,
<name>_gm.mid and <name>_gm.wav, the General MIDI file played on MuseScore's MS Basic bank. For each
piece this script

- copies <name>_mt32.mid to music/ (the cue's `mt32` source) and <name>_gm.mid to music/ (its `midi`
  source, played on the game's own bank, music/ebb.sf2), byte for byte;
- makes audio/<name>_gm.ogg (the cue's `recording` source) from <name>_gm.wav: cut to exactly one pass
  of the piece (the length of the MT-32 file, read from its tempo and its tracks' ends), with what
  rings on past the end (the render runs on until every note has died away) laid over the start, as a
  second pass would hear it, so that the recording loops with no step (a piece of PLAYED_ONCE, an
  ending, has nothing laid over its start: it is over before its last bar ends); turned to LOUDNESS[piece] (the
  loudness of the piece played on the MT-32, so that the two sound at one level and the cue's volume
  means the same on both); and encoded as Ogg Vorbis (quality QUALITY, 44,100 Hz, stereo), which the
  game loops exactly.

It reads nothing else of the folders and writes nothing in them: the folders stay as they are, to be
worked on and built again. It never reads a recording made on the MT-32: those are made with Roland's
ROMs and are never shipped, and no ROM is needed here. After a run, the cues of cues.json (by
hand, or `sound.set` of the studio) give each piece's `length_ticks` (the --list column), and the
ledgers are written again: `python3 tools/check_ledger_audio.py --update`, then
`python3 tools/assets_ledger.py`.

Needs Python 3.11, numpy and ffmpeg built with libvorbis (and its ebur128 filter, for the loudness).
The same inputs and the same ffmpeg give the same bytes (ffmpeg is run with its bit-exact flags).
"""

import argparse
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_FROM = os.environ.get("LONG_EBB_MUSIC", os.path.expanduser("~/Devel/long_ebb_music"))
TICKS_A_SECOND = 70  # the game's simulation ticks (the settings' tick_rate, 70 unless changed)
QUALITY = 5          # libvorbis quality (about 160 kbit/s for stereo at 44,100 Hz)

# The pieces: the cue that plays it, its folder, and the files' name in out/ and here.
PIECES = {
    "title": ("music.title", "title", "title"),
    "vellid": ("music.talk.vellid", "talk_vellid", "talk_vellid"),
    "orrow": ("music.talk.orrow", "talk_orrow", "talk_orrow"),
    "sesh": ("music.talk.sesh", "talk_sesh", "talk_sesh"),
    "warden": ("music.talk.warden", "talk_warden", "talk_warden"),
    "wintering": ("music.ending.outcome_1", "ending_wintering", "ending_wintering"),
    "cast_off": ("music.ending.outcome_2", "ending_cast_off", "ending_cast_off"),
    "fair_wind": ("music.ending.outcome_3", "ending_fair_wind", "ending_fair_wind"),
    "flight_early": ("music.flight.early", "flight_early", "flight_early"),
    "flight_middle": ("music.flight.middle", "flight_middle", "flight_middle"),
    "flight_late": ("music.flight.late", "flight_late", "flight_late"),
    "fight_early": ("music.fight.early", "fight_early", "fight_early"),
    "fight_middle": ("music.fight.middle", "fight_middle", "fight_middle"),
    "fight_late": ("music.fight.late", "fight_late", "fight_late"),
}

# The pieces that play once and do not loop: nothing of their end is laid over their start.
PLAYED_ONCE = {"wintering", "cast_off", "fair_wind"}

# The integrated loudness (ITU-R BS.1770, LUFS) each recording is turned to: that of the piece's
# render on the MT-32 (1.07 control ROM, one pass), as measured with ffmpeg's ebur128 from the
# folders' renders when the pieces were brought in (the title and the talks 2026-12-14; the others
# 2026-12-28, from each folder's NOTES.md, "Measurements"). The General MIDI renders on MS Basic are
# 6 to 11.5 dB quieter (FluidSynth's default gain).
LOUDNESS = {"title": -23.0, "vellid": -25.9, "orrow": -26.8, "sesh": -26.2, "warden": -26.2,
            "wintering": -26.2, "cast_off": -24.2, "fair_wind": -24.7,
            "flight_early": -27.2, "flight_middle": -27.6, "flight_late": -27.7,
            "fight_early": -23.9, "fight_middle": -23.2, "fight_late": -24.5}
CEILING_DB = -1.0  # no recording peaks above this


def read_midi_seconds(path):
    """How long a Standard MIDI File plays once: to the end of its longest track (its tempo map applied)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"MThd":
        raise SystemExit(f"{path}: not a Standard MIDI File")
    _, tracks, division = struct.unpack(">HHH", data[8:14])
    if division & 0x8000:
        raise SystemExit(f"{path}: SMPTE time is not read here")
    at = 8 + struct.unpack(">I", data[4:8])[0]
    tempos = []   # (tick, microseconds a quarter)
    end = 0
    for _ in range(tracks):
        if data[at:at + 4] != b"MTrk":
            raise SystemExit(f"{path}: a track is missing")
        size = struct.unpack(">I", data[at + 4:at + 8])[0]
        i, stop, tick, status = at + 8, at + 8 + size, 0, 0

        def number():
            nonlocal i
            value = 0
            while True:
                byte = data[i]
                i += 1
                value = (value << 7) | (byte & 0x7F)
                if not byte & 0x80:
                    return value

        while i < stop:
            tick += number()
            byte = data[i]
            if byte == 0xFF:
                kind = data[i + 1]
                i += 2
                length = number()
                if kind == 0x51:
                    tempos.append((tick, int.from_bytes(data[i:i + 3], "big")))
                i += length
                if kind == 0x2F:
                    break
            elif byte in (0xF0, 0xF7):
                i += 1
                length = number()  # (read first: number() moves i)
                i += length
            else:
                if byte & 0x80:
                    status = byte
                    i += 1
                i += 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
        end = max(end, tick)
        at = stop
    tempos.sort()
    seconds, last_tick, tempo = 0.0, 0, 500000
    for tick, value in tempos:
        if tick >= end:
            break
        seconds += (tick - last_tick) * tempo / division / 1e6
        last_tick, tempo = tick, value
    return seconds + (end - last_tick) * tempo / division / 1e6


def loudness(path):
    """The integrated loudness of a recording, in LUFS, by ffmpeg's ebur128 filter."""
    run = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", path, "-af", "ebur128",
                          "-f", "null", "-"], capture_output=True, text=True, check=True)
    found = re.findall(r"I:\s+(-?[0-9.]+) LUFS", run.stderr)
    if not found:
        raise SystemExit(f"{path}: ffmpeg gave no loudness")
    return float(found[-1])


def make_recording(wav_path, seconds, target, out_path, loops):
    """The recording: one pass, at `target` LUFS, as Ogg Vorbis; of a piece that loops, its ringing laid
    over its start."""
    import numpy as np

    with wave.open(wav_path, "rb") as f:
        rate, channels, width = f.getframerate(), f.getnchannels(), f.getsampwidth()
        frames = np.frombuffer(f.readframes(f.getnframes()), dtype="<i2")
    if width != 2 or channels != 2 or rate != 44100:
        raise SystemExit(f"{wav_path}: not 44,100 Hz stereo 16 bit")
    audio = frames.reshape(-1, channels).astype(np.float64)
    length = round(seconds * rate)
    if len(audio) < length:
        raise SystemExit(f"{wav_path}: shorter than one pass ({len(audio)} < {length} frames)")
    loop = audio[:length].copy()
    tail = audio[length:] if loops else audio[:0]
    while len(tail):  # (a ring longer than a pass wraps more than once)
        part = tail[:length]
        loop[:len(part)] += part
        tail = tail[length:]
    with tempfile.TemporaryDirectory() as scratch:
        plain = os.path.join(scratch, "loop.wav")
        write_wav(plain, loop, rate)
        gain_db = target - loudness(plain)
        scaled = loop * 10 ** (gain_db / 20)
        peak_db = 20 * math.log10(max(np.max(np.abs(scaled)), 1.0) / 32768)
        if peak_db > CEILING_DB:
            raise SystemExit(f"{wav_path}: at {target} LUFS it would peak at {peak_db:.1f} dB")
        levelled = os.path.join(scratch, "levelled.wav")
        write_wav(levelled, scaled, rate)
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", levelled,
                        "-fflags", "+bitexact", "-flags:a", "+bitexact", "-map_metadata", "-1",
                        "-c:a", "libvorbis", "-q:a", str(QUALITY), out_path], check=True)
    return length, gain_db, peak_db


def write_wav(path, audio, rate):
    import numpy as np

    samples = np.clip(np.rint(audio), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as f:
        f.setnchannels(audio.shape[1])
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(samples.tobytes())


def sources(source_dir, piece):
    _, folder, name = PIECES[piece]
    out = os.path.join(source_dir, folder, "out")
    return {kind: os.path.join(out, f"{name}_{kind}") for kind in ("mt32.mid", "gm.mid", "gm.wav")}


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("pieces", nargs="*", metavar="PIECE",
                        help=f"of {', '.join(PIECES)} (all if none)")
    parser.add_argument("--from", dest="source", default=DEFAULT_FROM, help="the folders' folder")
    parser.add_argument("--list", action="store_true", help="say what each piece is; copy nothing")
    args = parser.parse_args(argv[1:])
    unknown = [p for p in args.pieces if p not in PIECES]
    if unknown:
        parser.error(f"no piece {', '.join(unknown)} (the pieces: {', '.join(PIECES)})")
    pieces = args.pieces or list(PIECES)
    for piece in pieces:
        files = sources(args.source, piece)
        missing = [p for p in files.values() if not os.path.isfile(p)]
        if missing:
            raise SystemExit("missing: " + ", ".join(missing))
        cue, _, name = PIECES[piece]
        seconds = read_midi_seconds(files["mt32.mid"])
        gm_seconds = read_midi_seconds(files["gm.mid"])
        if abs(seconds - gm_seconds) > 0.001:
            raise SystemExit(f"{piece}: the MT-32 file lasts {seconds:.3f} s, the General MIDI file "
                             f"{gm_seconds:.3f} s")
        ticks = math.ceil(seconds * TICKS_A_SECOND)
        if args.list:
            print(f"{piece}: {cue}, {seconds:.3f} s, length_ticks {ticks}; music/{name}_mt32.mid, "
                  f"music/{name}_gm.mid, audio/{name}_gm.ogg")
            continue
        shutil.copyfile(files["mt32.mid"], os.path.join(ROOT, "music", f"{name}_mt32.mid"))
        shutil.copyfile(files["gm.mid"], os.path.join(ROOT, "music", f"{name}_gm.mid"))
        frames, gain_db, peak_db = make_recording(files["gm.wav"], seconds, LOUDNESS[piece],
                                                  os.path.join(ROOT, "audio", f"{name}_gm.ogg"),
                                                  piece not in PLAYED_ONCE)
        print(f"{piece}: {cue}, {seconds:.3f} s ({frames} frames), length_ticks {ticks}; recording "
              f"{gain_db:+.1f} dB to {LOUDNESS[piece]} LUFS, peak {peak_db:.1f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
