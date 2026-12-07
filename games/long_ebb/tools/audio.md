# Sounds and music: how they are made

Everything here is written by the scripts beside this file, from numbers in those scripts. Nothing is recorded,
sampled or taken from elsewhere. All of it is CC0 1.0. The files and their hashes are in `ledger/audio.toml`.

## Rebuilding

From this game's directory:

    python3 tools/sfx.py                  # audio/<effect>.wav, the effects and the drive's four sounds
                                          # (or name the ones wanted)
    python3 tools/bank.py                 # music/ebb.sf2
    python3 tools/tune.py                 # music/ebb.mid
    python3 tools/tune.py --render        # audio/ebb.wav
    python3 tools/tune.py --check         # the tune's rules and note counts
    python3 tools/bank.py --check         # the bank against a careful reader's rules
    python3 tools/check_levels.py         # measures audio/*.wav and checks form, loudness and the drive's joins
    python3 tools/check_ledger_audio.py   # hashes, unlisted files, the cues fragment's paths

`bank.py` and the MIDI file of `tune.py` need only Python's standard library; `sfx.py`, `tune.py --render` and
`check_levels.py` need numpy. Each script writes the same bytes on every run (the noise is a mixing of the frame's
number with a fixed seed, not a library's generator). Another machine's mathematics library could differ in a last
bit of a sine; if a rebuilt file's hash differs there, compare by ear and by `check_levels.py` before trusting it.
After changing an output, run `python3 tools/check_ledger_audio.py --update`. The test `long_ebb.sound_levels`
runs `check_levels.py`.

## The effects (`audio/*.wav`, 22,050 Hz, mono, 16 bit, peak -6 dB)

| File | What it is | How it is built |
|---|---|---|
| `lance.wav` | the tug's gun | a thump falling from 150 to 42 Hz, a crack of bright noise (above 3000 Hz, seed 11, gone in 0.05 s) with a band of noise about 1800 Hz (seed 13), a body of three partials falling from 1200 to 140 Hz, a tail of noise that darkens from 2050 to 250 Hz (seed 17), all pressed hard against a soft limit |
| `blaster.wav` | a craft's blasters (the hornet's) | a zap of three odd partials falling from 1700 to 380 Hz, a knock falling from 190 to 75 Hz, a tick of bright noise (above 3500 Hz, seed 71), pressed lightly against the soft limit |
| `hit_taken.wav` | a blow on the tug | a dull heavy impact of 0.32 s with nothing ringing in it: a thud falling from 104 to 44 Hz, a knock falling from 320 to 140 Hz and gone in 0.1 s, a crunch of noise (seed 23) through a low-pass that closes from 740 to 240 Hz, a body of noise about 330 Hz (seed 29), all pressed against a soft limit |
| `bump.wav` | two hulls touching | a boom falling from 74 to 40 Hz, a knock falling from 120 Hz, six dull plate tones from 137 to 443 Hz (two of them 2.5 Hz apart, so they beat), a rumble of noise that darkens from 880 to 180 Hz (seed 73), all pressed against a soft limit |
| `bump_heavy.wav` | two massive hulls ramming | a boom falling from 66 to 30 Hz that takes a second to die, a knock falling from 105 Hz, a second blow 0.11 s after the first, eight dull plate tones from 97 to 478 Hz (two pairs beating), a crunch of noise that darkens from 1470 to 170 Hz (seed 79), pressed harder against the limit |
| `hit_given.wav` | a shot landing on another ship | bright noise (seed 37) and a ping at 1480 Hz |
| `explosion.wav` | a ship breaking up | noise that darkens (seeds 41, 43, 47) over a boom falling from 85 Hz |
| `launch.wav` | a craft or a hail buoy leaving | a band of noise rising from 350 to 2800 Hz (seed 53), a rising tone |
| `hail.wav` | the hail's chirp | three quick notes, A5 D6 E6 |
| `klaxon.wav` | the alarm of a fleet near in the drive | one low electric buzz of 0.59 s: a pulse wave (three tenths of each cycle high) built from its first 47 harmonics, whose pitch whoops up from F2 (87 Hz) to A2 (110 Hz) in the first 0.2 s, fast at first, and then holds; each harmonic is weighed by where it lies among three fixed bands (about 880, 1540 and 2500 Hz) over a faint floor, so the colour sweeps as the pitch climbs and little of it is as low as the drive's hum; it starts at once, is cut off in 0.02 s, and the last 0.03 s is silent |
| `menu_move.wav` | moving along a menu | one tick on E5 |
| `menu_confirm.wav` | choosing | D5 then A5 |
| `deal.wav` | a deal struck | D5 F5 A5 D6, struck in turn and left to ring |
| `drive_spin_up.wav`, `drive_loop.wav`, `drive_spin_down.wav`, `drive_run.wav` | the drive | see *The drive* below (seed 61) |

The pitched effects use notes of D dorian, the tune's key. Each effect has a 2 ms fade in and a 12 ms fade out, its
mean taken off, and starts and ends on zero.

## The drive (`audio/drive_*.wav`)

A low hum that climbs to a steady note, the note itself, and its fall: warm and round, a drum's hum more than a
beam. All of it is one voice, `drive_tone` in `sfx.py`: the note's eight partials (each weaker than the last), the
octave below it, a second voice 7 cents sharp that makes the whole swell slowly, eight shallow swells of loudness
to the loop, and a little noise about 900 Hz (seed 61).

| File | Length | What it is |
|---|---|---|
| `drive_spin_up.wav` | 3.000 s (66,150 frames) | a soft drum stroke, then the pitch climbs from 49 Hz to 147 Hz (D3) in 2.58 s, fast at first, wavering by up to 1.2 per cent; the upper partials come in and the swells quicken from 2.2 to 4.9 a second and grow shallow; the last 0.42 s is the steady note |
| `drive_loop.wav` | 1.633 s (36,000 frames) | the steady note: 240 cycles of 150 frames, with a whole number of cycles of everything in it, so its end runs into its start |
| `drive_spin_down.wav` | 1.800 s (39,690 frames) | the pitch falls to 56 Hz, slowly at first; the upper partials go, the swells slow and deepen and the loudness falls to nothing |
| `drive_run.wav` | 4.633 s (102,150 frames) | the spin-up and the loop in one file, to be looped from 3,000 ms: one cue then plays the whole of the drive's start and its steady note with no join to time |

**The joins.** The spin-up's cycles and swells are counted back from its end, so the frame after its last is the
loop's first; the spin-down starts as the loop's first frame. So the spin-up runs into the loop, the loop into
itself and the loop's end into the spin-down with no step: `check_levels.py` measures each join against the largest
step inside the loop. The four share one gain (the loudest, the loop, peaks at -6 dB), so there is no step of
loudness either. The spin-up fades in over 2 ms and the spin-down ends on zero; the joined ends are not faded.

**The loudness.** The files are at the effects' peak (-6 dB), but a held note is far louder in the mean than a
short effect: the loop's RMS is -12.9 dB against -18 to -25 dB for the effects and -22.5 dB for the tune. Most of
it is low, so as the ear weighs it (A-weighted) the loop is at -22.3 dB against the tune's -27.6 dB. The cues
therefore play the drive at a volume of 0.5 (6 dB down): -18.9 dB RMS and -28.3 dB A-weighted, level with the tune
at its cue's 0.9 (-28.5 dB A-weighted) and under every effect's loudest moment.

### For the programmer: when each plays

The cues are in `cues.json` under the game's own names, and the cockpit asks for them (see *Wired* below the table).

| Event | Ask for | What plays |
|---|---|---|
| the drive is started (the stars begin to streak) | `effect.drive.run` | `drive_run.wav`: the 3 s spin-up, then the loop from 3,000 ms until stopped |
| the drive is running and the spin-up was not heard (a game loaded in the drive, or the sound switched on) | `effect.drive.loop` | `drive_loop.wav`, looping from its start |
| the drive ends: the ship comes out at its destination (where the program asks for `effect.cockpit.drive_slowing`) | stop the voice of `effect.drive.run` (or `.loop`), and ask for `effect.drive.spin_down` in the same tick | `drive_spin_down.wav`, once |
| the drive is refused (no fuel, a fight under way) | nothing of the drive's: no drive sound may start. The game has no sound for a refusal yet (`effect.ui.refused` is not in its cues) | |
| the drive is cut short after it started | as the drive's end | |

- **Stopping the loop.** The mixer could stop every recording (`control.stop`) but not one effect's voice. A screen
  can now start a cue as a voice and stop that voice later with a fade (`screen_context::start_voice` and
  `stop_voice`; the mixer's `play_effect_voice` and `stop_effect`), and `control.stop` leaves a voice that is fading
  out to finish its fade. The cockpit does it with the drive's hum (see *Wired*).
- **The join at the end.** The spin-down starts as the loop's first frame. Stopped at any other moment, the loop
  and the spin-down differ by a part of a cycle; a cross-fade of 20 to 40 ms from the one to the other hides it.
  Without a cross-fade the stop can click.
- **A drive shorter than the spin-up.** The spin-up takes 3 s. If the drive ends before that, the same stop and
  spin-down apply; the spin-down then starts higher than what was playing, which the cross-fade softens.
- **`effect.drive.spin_up`** is the spin-up alone, once, for a program that would rather start the loop itself. The
  loop must then start exactly 66,150 frames (at 22,050 Hz) after it, to the frame; a start timed by the game's
  ticks will not do. `effect.drive.run` needs no such timing and is the one to use.
- **Volume and priority.** All four cues have a volume of 0.5 and a priority of 5 (with the blow on the tug; only
  the explosion is higher), so that a busy fight does not take the drive's voice. They must keep the same volume as
  one another, or the joins step.
- **To wire the end with no change to the program's code**, `tools/cues_merge.py` could give `effect.drive.spin_down`
  the program's name `effect.cockpit.drive_slowing` in `RENAMES`. It is not done: a fall with no hum before it
  has not been heard.

### Wired

The cockpit of the rush (`combat_screen`, a rush of `drive_frames` game frames) asks for the cues as the table says,
in a game that has `effect.drive.run`:

- The rush begins (its first update, with all its frames to run): `effect.drive.run`, as a voice.
- The rush is joined late (its frames are fewer than it began with: a game loaded in it, or the sound switched on in
  it) or the voice was lost (the sound was switched off and on, or a voice of a higher priority took it):
  `effect.drive.loop`, as a voice (a game without that cue hears nothing then).
- The rush ends, or the cockpit is left or covered in it: the voice is faded out over 30 ms, and then
  `effect.drive.spin_down` plays, after the stop of the sounds a cockpit that is left sends. When the rush goes on
  to the way in (`come_out_of_drive`), the cockpit of the way in plays it, in its first update, and the cockpit of
  the rush does not; so it is heard once.
- A drive that is refused starts no rush, so nothing of the drive sounds.
- The pause and the pages (the chart, the engine room) cannot be opened in the rush, so none is open over a hum;
  one that was would fade it as the screen is covered.
- A game without `effect.drive.run` hears nothing of this, and nothing is asked for that it does not have.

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

`python3 tools/check_levels.py --table`, on the committed files (dB of full scale; "silence" is below -60 dB;
"A-weighted" is the RMS with each frequency weighed as the ear hears it):

| File | Length s | Peak dB | RMS dB | A-weighted dB | Loudest 50 ms dB | Clipped | Silence before ms | Silence after ms | Centre Hz | First | Last |
|---|---|---|---|---|---|---|---|---|---|---|---|
| blaster.wav | 0.260 | -6.00 | -19.6 | -20.9 | -13.1 | 0 | 0.1 | 4.8 | 1209 | 0.0000 | 0.0000 |
| bump.wav | 0.600 | -6.00 | -20.4 | -34.4 | -11.9 | 0 | 0.2 | 4.6 | 117 | 0.0000 | 0.0000 |
| bump_heavy.wav | 1.050 | -6.00 | -22.1 | -33.1 | -11.8 | 0 | 0.2 | 9.6 | 168 | 0.0000 | 0.0000 |
| deal.wav | 1.000 | -6.00 | -19.5 | -20.2 | -13.8 | 0 | 0.2 | 11.9 | 888 | 0.0000 | 0.0000 |
| drive_loop.wav | 1.633 | -6.00 | -12.9 | -22.3 | -11.5 | 0 | 0.0 | 0.0 | 208 | 0.0706 | 0.0107 |
| drive_run.wav | 4.633 | -6.00 | -14.5 | -24.3 | -11.5 | 0 | 0.5 | 0.0 | 196 | 0.0000 | 0.0107 |
| drive_spin_down.wav | 1.800 | -7.63 | -18.2 | -30.4 | -12.5 | 0 | 0.0 | 33.4 | 155 | 0.0706 | 0.0000 |
| drive_spin_up.wav | 3.000 | -6.16 | -15.6 | -26.0 | -11.5 | 0 | 0.5 | 0.0 | 183 | 0.0000 | 0.0107 |
| ebb.wav | 69.984 | -12.00 | -22.5 | -27.6 | -18.2 | 0 | 0.3 | 306.3 | 414 | 0.0000 | 0.0000 |
| explosion.wav | 1.600 | -6.00 | -23.9 | -26.5 | -13.9 | 0 | 0.4 | 7.1 | 1677 | 0.0000 | 0.0000 |
| hail.wav | 0.420 | -6.00 | -18.2 | -17.9 | -12.3 | 0 | 0.1 | 13.4 | 1174 | 0.0000 | 0.0000 |
| hit_given.wav | 0.220 | -6.00 | -24.2 | -23.5 | -18.1 | 0 | 0.0 | 8.0 | 2541 | 0.0000 | 0.0000 |
| hit_taken.wav | 0.320 | -6.00 | -19.8 | -29.4 | -12.3 | 0 | 0.1 | 25.8 | 188 | 0.0000 | 0.0000 |
| klaxon.wav | 0.620 | -6.00 | -17.8 | -17.8 | -16.9 | 0 | 0.2 | 30.4 | 1264 | 0.0000 | 0.0000 |
| lance.wav | 0.500 | -6.00 | -22.4 | -24.1 | -13.5 | 0 | 0.1 | 6.5 | 1537 | 0.0000 | 0.0000 |
| launch.wav | 0.800 | -6.00 | -20.3 | -20.5 | -15.4 | 0 | 0.9 | 5.7 | 2026 | 0.0000 | 0.0000 |
| menu_confirm.wav | 0.220 | -6.00 | -18.7 | -19.6 | -14.2 | 0 | 0.1 | 10.4 | 797 | 0.0000 | 0.0000 |
| menu_move.wav | 0.070 | -6.00 | -18.1 | -19.7 | -16.7 | 0 | 0.1 | 6.6 | 680 | 0.0000 | 0.0000 |

| Join | Step | Change of step |
|---|---|---|
| drive_loop.wav into drive_loop.wav | 0.87 | 0.19 |
| drive_spin_up.wav into drive_loop.wav | 0.87 | 0.19 |
| drive_loop.wav into drive_spin_down.wav | 0.87 | 0.19 |
| drive_run.wav into drive_loop.wav | 0.87 | 0.19 |

A join's step and change of step are shares of the largest inside the loop: 1 or less cannot be told from the
loop's own frames.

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
- The lance (`effect.fight.lance`, the program's `effect.cockpit.main_gun`) plays at full volume: it was at 0.8
  when it was two falling sines, and as the ear weighs it the new one is 3.6 dB quieter in the mean at the same
  peak, most of it being low. `check_levels.py` holds its length (0.3 to 0.7 s) and wants a fifth of its energy
  below 250 Hz and a twelfth above 2000 Hz.
- The blasters: `effect.fight.blaster` (`blaster.wav`, at 0.8 with priority 3), which the fight asks for by the
  number 3 (a bolt leaving a barrel). The game had no sound for that number before. The turret's bolts send the
  same number, so a turret would sound the same. It is 0.26 s and a craft fires again after 0.8 s
  (`blaster_delay`, 12 frames); a craft with two barrels sends the number twice in one frame and is heard once.
  `check_levels.py` holds its length (0.15 to 0.4 s), wants a fifth of its energy below 250 Hz and a twentieth
  above 2000 Hz, and wants it shorter than the lance and with less of its energy below 150 Hz.
- The bumps: `effect.fight.bump` (`bump.wav`, at 0.7 with priority 4) and `effect.fight.bump_heavy`
  (`bump_heavy.wav`, at full volume with priority 5). The fight says which by the blow's impulse
  (`bump_sound`, `heavy_sound` and `heavy_impulse` of `rules/fight_world.json`, the numbers 10 and 15, which
  `tools/cues_merge.py` gives these two cues). `check_levels.py` holds both to their lengths and lets no more
  than a tenth of either's energy lie above 500 Hz, so that neither can be a clink.
- The blow on the tug: `effect.cockpit.system_damaged` at full volume and `effect.cockpit.hit` at 0.6 (asked for
  by name when a shot lands on the tug, and on top of a bump that costs something) both play `hit_taken.wav`.
  It has no tones in it, so that neither a shot nor a ram clinks. `check_levels.py` holds its length (0.2 to
  0.45 s, and shorter than the lighter bump), lets no more than a twenty-fifth of its energy lie above 700 Hz,
  wants a quarter of it above 150 Hz (so that it is not a thud too low to hear), and wants it no quieter as the
  ear weighs it than the lighter bump.
- The klaxon: `effect.cockpit.klaxon` (`klaxon.wav`, at 0.7 with priority 5), the program's own name: the
  cockpit sounds it once a second while a fleet is near in the drive, over the drive's hum, so six tenths of
  each second are the alarm and the rest the hum alone. It is in the manner of the alarms of the synthesiser
  modules of about 1990: one buzzing voice that whoops up and holds, hard on and hard off, sounded again and
  again, and not a siren of two notes. Its pitches are of the key (F2 to A2, the third and the fifth of the
  hum's D), most of its energy lies between 700 and 3000 Hz, well over the hum, and as the ear weighs it it is
  among the loudest of the effects (-17.8 dB A-weighted), which is why its cue is turned down. `check_levels.py`
  holds its length (0.4 to 0.8 s) and wants its pitch under 200 Hz, climbing 1.5 to 12 semitones from its start
  to its middle and the same at its middle and near its end, no fall of more than 4 dB inside it, and half of
  its energy above 500 Hz.
- The drive: `effect.drive.run` (`drive_run.wav`, looping from 3,000 ms), `effect.drive.spin_up`,
  `effect.drive.loop` (looping) and `effect.drive.spin_down`, each at 0.5 with priority 5. See *The drive*.
- `numbers` 1 to 5 are the lance, hit given, explosion, hail and deal, for fight code that has a number. They are
  this game's own choice; fight code may as well ask by name.

## Choices made here

- Effect file names: `lance`, `blaster`, `hit_taken`, `bump`, `bump_heavy`, `hit_given`, `explosion`, `launch`, `hail`, `klaxon`, `menu_move`, `menu_confirm`,
  `deal`, and `drive_spin_up`, `drive_loop`, `drive_spin_down`, `drive_run`.
- The drive's note is 147 Hz, not D3's 146.83 Hz (1.9 cents sharp), so that a cycle is 150 whole frames and the
  loop needs no cross-fade.
- `drive_run.wav` repeats the other two files' frames (204 kB): the mixer has no way to start one recording at
  the frame another ends, and a loop start within one file does that.
- `audio/ebb.wav` is 22,050 Hz mono like the effects (3.1 MB), not stereo at 44,100 Hz (12 MB).
- Three time, not four: 48 bars in about 70 s is 1.46 s a bar, which is slow with one chord a bar and three beats.
- The ledger check is `tools/check_ledger_audio.py`, named for its area so that it does not collide with another
  area's.

## What only listening can tell

None of this has been heard. A listener should check: that the three instruments are pleasant and not thin or
buzzing, and that the glass does not click at each note's start; that the tune holds interest over 70 seconds and
its join is not felt as a stumble; that the middle voice's off-beat figure does not turn it into a waltz; that the
lance is big and not a thud with a hiss on it, and that its tail is not a smear (it is 0.5 s long and the gun
fires again after 1.6 s at the soonest: `gun_delay` less 12 frames an emitter, at 15 frames a second); that the blow on the tug can be heard on small speakers (nearly
all of it is below 700 Hz and three fifths of it below 150 Hz); that the explosion's start is not harsh; and that the menu tick is not tiring.
Of the blasters: that they are a small craft's guns, lighter than the lance and not puny, that the two cannot be
mistaken for one another, and that 0.8 beside the lance's full volume is the right balance.
Of the bumps: that they sound like two massive things striking and not like a drum, that the light one can be
heard at all on small speakers (nearly all of both is below 500 Hz), and that a ram that costs something, which
the program also answers with the blow on the tug (`effect.cockpit.hit`, `hit_taken.wav`, asked for by name),
is heavier for that sound and not muddied by it.
Of the blow on the tug: that it is a dull heavy impact and nothing in it clinks or rings, that a shot landing
and a ram can be told apart (the blow is half the bump's length and has no plate in it), and that it is not
too loud at its cues' volumes: at the same peak its mean level is 5 dB over the sound it replaced.
Of the klaxon: that it reads as a ship's electronic alarm and neither as a siren nor as a fault in the sound,
that the whoop at its start can be heard as a climb, that ten of them a second apart over the hum are urgent
and not tiring, and that 0.7 is the right volume.
Of the drive: that it is warm and not a buzz, that its rise reads as a drive spinning up and the drum stroke at
its start is not a thump too many, that the loop's slow swell (once in 1.6 s) is not felt as a repeat over a long
journey, that it can be heard on small speakers (most of it is below 300 Hz), and that 0.5 is the right volume
beside the fight's sounds.
