# Sounds and music: how they are made

Everything here is written by the scripts beside this file, from numbers in those scripts. Nothing is recorded,
sampled or taken from elsewhere. All of it is CC0 1.0. The files and their hashes are in `ledger/audio.toml`.

## Rebuilding

From this game's directory:

    python3 tools/sfx.py                  # audio/<effect>.wav, the nine effects (or name the ones wanted)
    python3 tools/bank.py                 # music/ebb.sf2
    python3 tools/tune.py                 # music/ebb.mid
    python3 tools/tune.py --render        # audio/ebb.wav
    python3 tools/tune.py --check         # the tune's rules and note counts
    python3 tools/bank.py --check         # the bank against a careful reader's rules
    python3 tools/check_levels.py         # measures audio/*.wav and checks form and loudness
    python3 tools/check_ledger_audio.py   # hashes, unlisted files, the cues fragment's paths

`bank.py` and the MIDI file of `tune.py` need only Python's standard library; `sfx.py`, `tune.py --render` and
`check_levels.py` need numpy. Each script writes the same bytes on every run (the noise is a mixing of the frame's
number with a fixed seed, not a library's generator). Another machine's mathematics library could differ in a last
bit of a sine; if a rebuilt file's hash differs there, compare by ear and by `check_levels.py` before trusting it.
After changing an output, run `python3 tools/check_ledger_audio.py --update`.

## The effects (`audio/*.wav`, 22,050 Hz, mono, 16 bit, peak -6 dB)

| File | What it is | How it is built |
|---|---|---|
| `lance.wav` | the tug's gun | two sines falling from 2100 and 4200 Hz, a short hiss (seed 11) |
| `hit_taken.wav` | a blow on the tug | a thud falling from 110 Hz, four plate tones, low noise (seed 23) |
| `hit_given.wav` | a shot landing on another ship | bright noise (seed 37) and a ping at 1480 Hz |
| `explosion.wav` | a ship breaking up | noise that darkens (seeds 41, 43, 47) over a boom falling from 85 Hz |
| `launch.wav` | a craft or a hail buoy leaving | a band of noise rising from 350 to 2800 Hz (seed 53), a rising tone |
| `hail.wav` | the hail's chirp | three quick notes, A5 D6 E6 |
| `menu_move.wav` | moving along a menu | one tick on E5 |
| `menu_confirm.wav` | choosing | D5 then A5 |
| `deal.wav` | a deal struck | D5 F5 A5 D6, struck in turn and left to ring |

The pitched effects use notes of D dorian, the tune's key. Each effect has a 2 ms fade in and a 12 ms fade out, its
mean taken off, and starts and ends on zero.

## The tune (`music/ebb.mid`, `audio/ebb.wav`)

- D dorian (D E F G A B C), no note outside the scale, so no passing tones needed marking. Three beats to the bar,
  48 bars, a quarter note of 486 ms: 69.984 s. One chord a bar; the plan is in `CHORDS` in `tune.py`: a figure of
  eight bars closing on A minor, its answer closing on D minor, a higher middle of sixteen bars, the figure again,
  and a close of eight bars ending A minor to D minor with the bass falling A to D and the upper voice E to D.
- Three voices on channels 1 to 3 with presets 0 to 2: the upper (D4 to G5) on the reed, the middle (F3 to G4) on
  the glass, the lower (F2 to A3) on the pipe. The upper and lower voices are written out by hand in `MELODY` and
  `BASS`; the middle voice is worked out by rule (a rest, then two notes of the bar's chord lying between the other
  two and moving least).
- `tune.py --check` proves: every note in the scale and within a singer's range (C4-A5, F3-C5, D2-D4), the voices
  never cross, no fifths or octaves in parallel between the outer voices on any pair of beats (the join of the loop
  included), every bass and middle note and every first beat of the upper voice in the bar's chord, other upper
  notes reached and left by step (or the next note come early), and the close as described.
- Note counts (by pitch): upper 89 (C 12, D 13, E 14, F 8, G 10, A 19, B 13), middle 96 (C 24, D 16, E 5, F 12,
  G 7, A 21, B 11), lower 48 (C 6, D 13, E 2, F 7, G 9, A 9, B 2). The MIDI file has 232 notes, not 233: the middle
  voice's last note falls in the silent last beat and is left out.
- **The loop.** The last bar's notes stop after two beats, so the last beat (486 ms) is the notes dying away and then
  silence, and both the MIDI file's tracks and the recording end exactly at the end of bar 48. Either can be looped
  from its start with no `loop_start_ms`.
- The MIDI file is format 1: a tempo track and one track a voice, 480 ticks to the quarter note, each track ending
  at tick 69,120. It sets each channel's preset and its place from left to right (64, 76, 56) and nothing else.
- All three voices strike their keys about equally hard (80 to 92 of 127). The balance of the voices and the
  loudness of the whole are in the bank's samples (`level` in `bank.py`), because players differ in how they turn
  key strength and a bank's attenuation into loudness.

## The bank (`music/ebb.sf2`, 15,516 bytes)

Three presets in bank 0: 0 "Ebb Reed", 1 "Ebb Glass", 2 "Ebb Pipe". Each is one instrument with one zone over all
keys and one mono sample at 37,589 Hz: a few lead-in cycles in which the upper harmonics start stronger and settle,
then a loop of whole cycles (128 frames a cycle at key 62 for the reed and the glass, 512 at key 38 for the pipe),
8 frames after the loop and 46 of silence. The zone gives the loudness envelope (attack, decay, level held,
release) and the loop mode; there are no modulators, no filter and no effects sends. There is no drum preset
(bank 128): a song must not use channel 10.

## Measurements

`python3 tools/check_levels.py --table`, on the committed files (dB of full scale; "silence" is below -60 dB):

| File | Length s | Peak dB | RMS dB | Loudest 50 ms dB | Clipped | Silence before ms | Silence after ms | Centre Hz | First | Last |
|---|---|---|---|---|---|---|---|---|---|---|
| deal.wav | 1.000 | -6.00 | -19.5 | -13.8 | 0 | 0.2 | 11.9 | 888 | 0.0000 | 0.0000 |
| ebb.wav | 69.984 | -12.00 | -22.5 | -18.2 | 0 | 0.3 | 306.3 | 414 | 0.0000 | 0.0000 |
| explosion.wav | 1.600 | -6.00 | -23.9 | -13.9 | 0 | 0.4 | 7.1 | 1677 | 0.0000 | 0.0000 |
| hail.wav | 0.420 | -6.00 | -18.2 | -12.3 | 0 | 0.1 | 13.4 | 1174 | 0.0000 | 0.0000 |
| hit_given.wav | 0.220 | -6.00 | -24.2 | -18.1 | 0 | 0.0 | 8.0 | 2541 | 0.0000 | 0.0000 |
| hit_taken.wav | 0.460 | -6.00 | -24.7 | -15.6 | 0 | 0.0 | 10.4 | 256 | 0.0000 | 0.0000 |
| lance.wav | 0.340 | -6.00 | -21.4 | -14.1 | 0 | 0.2 | 5.2 | 1936 | 0.0000 | 0.0000 |
| launch.wav | 0.800 | -6.00 | -20.3 | -15.4 | 0 | 0.9 | 5.7 | 2026 | 0.0000 | 0.0000 |
| menu_confirm.wav | 0.220 | -6.00 | -18.7 | -14.2 | 0 | 0.1 | 10.4 | 797 | 0.0000 | 0.0000 |
| menu_move.wav | 0.070 | -6.00 | -18.1 | -16.7 | 0 | 0.1 | 6.6 | 680 | 0.0000 | 0.0000 |

The MIDI file played on the bank, measured when these files were made:

| Player | Length s | Peak dB | RMS dB | Notes |
|---|---|---|---|---|
| the game's own MIDI player and bank check, built into a small test program | 69.984 | -12.00 | -22.2 | the bank passes the check; the last 200 samples are silent |
| `fluidsynth -ni -g 1 -F out.wav -r 44100 music/ebb.sf2 music/ebb.mid` (2.4.8) | 71.986 | -17.93 | -28.8 | loads; warns only that channel 10 has no drums; quieter by its own gain and with its reverb |
| Polyphone, export of the bank to SFZ from the command line | | | | loads and writes three instruments and three samples |

The game's player and `audio/ebb.wav` agree: in five bands (to 150 Hz, 400, 1000, 3000, above) their energy is
within 0.5 dB, and their loudness over time correlates at 0.985.

## The cues (`tools/cues.fragment.json`)

A fragment for the game's `cues.json`, of the form in `docs/modding/experimental/sound.md`:

- `music.title` and `music.talk.<species>` (vellid, orrow, sesh, warden) play `music/ebb.mid` on the bank first and
  `audio/ebb.wav` second, looping. The talk tune is turned down (0.7) so it sits under reading.
- `music.ending.won` is a closing tune of 2,800 ticks (40 s at 70 ticks a second, bar 27 or so of the tune), each
  source with its `length_ticks`.
- The effects, with the names chosen for them: `effect.fight.lance`, `effect.cockpit.system_damaged` (the blow on
  the tug), `effect.fight.hit_given`, `effect.fight.explosion`, `effect.cockpit.launch`, `effect.fight.hail`,
  `effect.ui.move`, `effect.ui.confirm`, `effect.trade.deal`. The menu sounds are turned down (0.4 and 0.6) since
  they come often; the explosion and the blow on the tug have the highest priority.
- `numbers` 1 to 5 are the lance, hit given, explosion, hail and deal, for fight code that has a number. They are
  this game's own choice; fight code may as well ask by name.

## Choices made here

- Effect file names: `lance`, `hit_taken`, `hit_given`, `explosion`, `launch`, `hail`, `menu_move`, `menu_confirm`,
  `deal`.
- `audio/ebb.wav` is 22,050 Hz mono like the effects (3.1 MB), not stereo at 44,100 Hz (12 MB).
- Three time, not four: 48 bars in about 70 s is 1.46 s a bar, which is slow with one chord a bar and three beats.
- The ledger check is `tools/check_ledger_audio.py`, named for its area so that it does not collide with another
  area's.

## What only listening can tell

None of this has been heard. A listener should check: that the three instruments are pleasant and not thin or
buzzing, and that the glass does not click at each note's start; that the tune holds interest over 70 seconds and
its join is not felt as a stumble; that the middle voice's off-beat figure does not turn it into a waltz; that the
lance is not shrill when fired many times a second; that the blow on the tug can be heard on small speakers (most
of its energy is below 300 Hz); that the explosion's start is not harsh; and that the menu tick is not tiring.
