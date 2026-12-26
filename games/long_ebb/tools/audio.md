# Sounds and music: how they are made

The tune, its MIDI file and its three Ebb instruments are written by the scripts beside this file, from numbers in
those scripts: nothing in them is recorded or sampled. The game's SoundFont, `music/ebb.sf2`, holds those three
instruments on bank 1 and a General MIDI bank on banks 0 and 128, cut down from MuseScore's sampled "MS Basic" bank
(MIT; see *The bank* below). The effects (`audio/*.wav` but `ebb.wav`) are designed in
`tools/sfx_design/` and rendered with the sound-effects skill (owoevan-dev/sfx-skill, 0.5.0): most of each is
synthesis (oscillators, FM, noise, struck modes, filters, envelopes), and some layer field recordings under the
synthesis, all of them CC0 recordings of FSD50K from Freesound (see *The recordings* below for which, and in which
effects). The composed music, the title theme and the four peoples' talk themes, is written for the Roland MT-32
outside this repository and brought in by `tools/music_import.py` (see *The composed music* below). All of it is
CC0 1.0 but the SoundFont and the composed pieces' recordings, which are under MS Basic's MIT licence
(`LICENSE-MS-BASIC.md`, `LICENSE`). The files and their hashes are in `ledger/audio.toml`, which names each
effect's recordings and each piece's origin too.

## Rebuilding

From this game's directory:

    python3 tools/sfx_design/ship.py RENDER   # audio/<effect>.wav from a render of tools/sfx_design/project.json
                                              # (how to render it: tools/sfx_design/README.md)
    python3 tools/gm_bank.py --source "$MS_BASIC"      # music/ebb.sf2 ($MS_BASIC: the source, see *The bank*)
    python3 tools/tune.py                     # music/ebb.mid
    python3 tools/tune.py --render            # audio/ebb.wav
    python3 tools/music_import.py             # the composed pieces, from their folders (The composed music)
    python3 tools/tune.py --check             # the tune's rules and note counts
    python3 tools/gm_bank.py --check          # the bank against a careful reader's rules
    python3 tools/check_levels.py             # measures audio/*.wav and checks form, loudness and the drive's joins
    python3 tools/check_ledger_audio.py       # hashes, unlisted files, the cues fragment's paths

`bank.py` and the MIDI file of `tune.py` need only Python's standard library; `gm_bank.py` needs numpy, scipy and
SoX with Ogg Vorbis (`sox`, to decode the source's samples), and the same source and tools give the same bytes (checked:
two runs gave the same file); `ship.py`, `tune.py --render` and
`check_levels.py` need numpy, and a render needs the skill and its library of recordings. The same render gives the
same bytes from `ship.py`, and the same project the same render (checked: a second render of the committed
`project.json` gave every shipped file byte for byte). Another machine's mathematics library could differ in a last
bit; if a rebuilt file's hash differs there, compare by ear and by `check_levels.py` before trusting it. After
changing an output, run `python3 tools/check_ledger_audio.py --update` and `python3 tools/assets_ledger.py`. The test
`long_ebb.sound_levels` runs `check_levels.py`.

`tools/sfx.py` made the earlier effects (22,050 Hz, mono, 16 bit, peak -6 dB, from sines and seeded noise). It is
retired: it still writes them, for comparison, but only into a directory given with `--out`, never into `audio/`.

## The palette

A worn salvage tug in a cold, thin, patched-together world: heavy, mechanical, dull metal. Weight is unpitched
(thumps falling in pitch, low noise, rumbles) and metal is damped soon (recorded hits, struck modes with a short
ring), so nothing reads as a bell; only the radio's chirp, the menu notes and the deal are tonal, on notes of D
dorian, the tune's key. One small steel cabin is the shared space of the fight's sounds (a room of size 0.5 with a
0.45 s decay, at a tenth), with a darker balance (-2 dB tilt); the interface, the bay and the drive have their own
rooms or none. The set is levelled to one loudness, -18 LUFS (ITU-R BS.1770, a one-shot by its loudest 200 ms, a
loop by its whole), under a true-peak ceiling of -1 dB for each file, each sound moved from it by its `trim_db`; the
cue volumes of `cues.json` set the balance in the game on top of that.

**Headroom.** The game's mixer adds its voices into 16 bits with no headroom and no limiter, so effects the game
sounds in the same tick must leave room for one another: summed from a common start at their cue volumes, none of the
cases in `SIMULTANEOUS` of `check_levels.py` (a blow and a part lost, the tug's end, a ram that costs, a ram that also
breaks the other ship, a kill by the lance or the blasters, the escape pod beside a blast, ...) passes -1 dB (the
table under *Measurements*; the worst is -1.2 dB). That is reached in the sounds: the blast of the explosion comes
40 ms after a first small rupture, so that it does not peak with the hit that caused it; the part lost keeps its own
blow 6 dB under the hit's, which the game plays with it when a part breaks; and the blow on the tug and the heavy bump
are 1.5 and 2 dB under the set.

## The effects (`audio/*.wav`, 48,000 Hz, mono, 16 bit)

Each is the first variant of its sound in `tools/sfx_design/project.json`, where `build.py` describes it in a line.

| File | What it is | How it is built |
|---|---|---|
| `lance.wav` | the tug's gun (0.44 s) | a crack; a recorded fist-on-metal-pipe thump 9 semitones down for the breech; an FM growl falling 220 to 60 Hz; a band of noise falling 2.4 kHz to 300 Hz; a thump 140 to 40 Hz; a rumble |
| `blaster.wav` | a craft's blasters, and the turret's (0.31 s) | a pulse zap falling 1.5 kHz to 260 Hz through a closing low-pass, a saw under it, a knock 190 to 70 Hz, a band of noise at 1.8 kHz, a tick |
| `hit_taken.wav` | a blow on the tug (0.31 s) | a recorded metal-pipe thump 6 semitones down, a thud 104 to 42 Hz, a crunch of noise closing 900 to 200 Hz, bands of noise at 420 Hz and 1.1 kHz, a crack; nothing rings |
| `system_damaged.wav` | a part lost to a blow (0.46 s) | a dull blow kept under the hit's (another take of the pipe thump, 7 semitones down), then sparks (five short bursts of high noise) and an electric whine falling 900 to 120 Hz with a 55 Hz roughness |
| `bump.wav` | two hulls touching (0.55 s) | a boom 70 to 38 Hz, the pipe thump an octave down, a dull plate (five damped steel modes from 96 Hz), a low-mid scrape of noise, a rumble |
| `bump_heavy.wav` | two massive hulls ramming (1.05 s) | two blows 0.11 s apart (the pipe thump 13 and 14 semitones down, booms from 62 and 58 Hz), a crunch closing 1.4 kHz to 170 Hz, the hull groaning (a recorded door creak two octaves down, low-passed) and a long rumble |
| `hit_given.wav` | a shot landing on another ship (0.39 s) | a far crack, noise about 1.2 kHz, a damped steel tick about 640 Hz, a knock; band-limited and in a larger room |
| `explosion.wav` | a ship breaking up (1.32 s) | a first small crack, then 40 ms later the blast: a crack, noise whose cut-off falls 5 kHz to 200 Hz, a boom 80 to 28 Hz, a long rumble, debris (recorded rocks shaken in a bucket, 7 and 9 semitones down) |
| `launch.wav` | a craft or a hail buoy leaving (0.77 s) | the clamp (the pipe thump 4 semitones down, a thump), a gasp of gas (a recorded steam hiss), then noise rising 300 Hz to 2.4 kHz and a saw climbing 110 to 330 Hz |
| `hail.wav` | the hail's chirp (0.41 s) | the three notes of before, A5 D6 E6, as FM notes band-passed 400 Hz to 3.5 kHz over a breath of static |
| `klaxon.wav` | the alarm of a fleet near in the drive (0.60 s) | two pulse voices (three tenths and a quarter high) whooping F2 to A2 in 0.2 s and holding, an octave apart, band-passed with a boost at 1.4 kHz, a 60 Hz roughness on the upper; hard on and off |
| `menu_move.wav` | a step along a menu (0.07 s) | a dry detent: a damped steel tick about 1.6 kHz, a click of noise, a small knock |
| `menu_confirm.wav` | choosing (0.23 s) | a heavier click and knock, then FM notes D5 and A5 |
| `ui_refused.wav` | a refusal (0.24 s) | two dull knocks and a pulse buzz falling E3 to D3 |
| `deal.wav` | a deal struck (0.79 s) | D4 F4 A4 D5 in turn on heavy damped bars (FM, ratio 3.5, its index falling) over a thump |
| `menu_departure.wav` | a game started from the first menu (1.34 s) | a hatch clunk (a recorded metal door slam, 3 semitones down), then a swell climbing D2 to A2 with rising noise |
| `gun_ready.wav` | the lance ready again (0.15 s) | two pawl clicks of a recorded ratchet, pitched down, and a soft FM tick on D5 |
| `ship_engines_start.wav` | the tug's engines lighting (1.84 s) | a starter whine rising 200 to 600 Hz, three chugs, then the roar (a saw on A1 low-passed, brown noise, a 7 Hz throb) settling and fading |
| `ship_hum.wav` | the tug's engines' note, at a change of view (1.98 s) | the roar of the start, its octave, swelling in and out |
| `craft_engines_start.wav` | a drone's engine lighting (1.27 s) | a small turbine spooling 400 Hz to 1.2 kHz, a puff of noise, a pulse hum on A2 |
| `craft_hum.wav` | a drone's engine note, at a change of view (1.59 s) | the pulse hum on A2 with a whine about 1.1 kHz, swelling in and out |
| `drive_slowing.wav` | coming out of the drive (1.21 s) | a rush of noise falling 3 kHz to 150 Hz and a soft thud; no tone, since the drive's spin-down sounds with it |
| `pass_by.wav` | a place passed by (1.54 s) | noise rising to 1.6 kHz and back, a tone gliding 180 to 110 Hz across it |
| `pod_rush.wav` | the escape pod blown free (1.73 s) | a crack and a thump (the bolts), a blast of gas (the steam hiss, 3 semitones down), a rush of noise to 3 kHz and back, a rumble |
| `engine_room_open.wav` | the engine room opened (0.53 s) | a latch (a ratchet click), a hatch's clunk (the metal door slam), a thump, a breath of the vent fans (a recorded extractor fan) |
| `chart_mine.wav` | a deposit taken (0.85 s) | rock and ice into the scoop pod (the rocks in a bucket, 5 semitones down), the pod's lid shutting (the pipe thump and a knock) |
| `bay_arrival.wav` | arriving in the home bay (1.27 s) | a deep boom 70 to 30 Hz, a long rumble, two clamps (the pipe thumps, 7 and 8 semitones down), in a large room |
| `bay_doors.wav` | the bay's doors closing (3.17 s) | a recorded sliding metal door 4 semitones down, then a recorded big metal door slam with a thump and a rumble, in a large room |
| `bay_doors_open.wav` | the bay's doors opening (2.93 s) | a seal letting go (a recorded hiss of gas), a motor's whine rising 90 to 180 Hz, the sliding door grinding open (5 semitones down), a rumble |
| `bay_turn.wav` | the ship turned in the bay (1.48 s) | a recorded old metal crank's squeak 7 semitones down, a ratchet, a heavy clunk (the pipe thump and a thump) |
| `drive_spin_up.wav`, `drive_loop.wav`, `drive_spin_down.wav`, `drive_run.wav` | the drive | see *The drive* below |

## The recordings

Every recording is from FSD50K (Fonseca et al., 2022), as the skill's library holds it: Freesound recordings whose
authors dedicated them to the public domain (CC0 1.0), which ask for no credit. The authors are named here for the
record. A take is a short stretch of a recording, played lower or higher (and so slower or faster), filtered and
under an envelope, under synthesized layers.

| FSD50K (Freesound number) | Title | Author | Used in |
|---|---|---|---|
| 369119 | VSH-20-fist-thump-metal pipe-short | newagesoup | lance, hit_taken (and its variant 1), bump, bump_heavy, launch, chart_mine, bay_arrival, bay_turn, drive_spin_up, amb_bay |
| 369111 | VSH-12-fist-thump-metal pipe-short | newagesoup | system_damaged, bump_heavy, bay_arrival (and the variants 2 and 3 of hit_taken and bump) |
| 273466 | Big door creak | jemburyturner | bump_heavy, amb_cockpit, amb_engine_room, amb_bay |
| 204110 | Rocks in a bucket | Hortilux | explosion, chart_mine |
| 234782 | Steam/hiss | wubitog | launch, pod_rush |
| 48980 | Metal Door Slam_SoundSmith | Lunardrive | menu_departure, engine_room_open |
| 386203 | Ratchet - Vlc - Tighten 1 | ldezem | gun_ready, engine_room_open, bay_turn, amb_cockpit |
| 219488 | Extractor Fan 02 | JarredGibb | engine_room_open, amb_engine_room |
| 208718 | Wardrobe_Sliding_Door_close_Slow_metal_004 | tompallant | bay_doors, bay_doors_open |
| 406197 | door metal big heavy close kinda slam thud echo offmic | kyles | bay_doors |
| 327534 | hissing_gas - zischendes gas | Taberius | bay_doors_open |
| 395041 | Turn crank_Squeak_Old_Metal_Machine_Loop | AslakHostaker | bay_turn |

Each is at `https://freesound.org/s/NUMBER/`. The effects with no recording are made by synthesis alone: blaster,
hit_given, hail, klaxon, menu_move, menu_confirm, ui_refused, deal, the engines' starts and hums, drive_slowing,
pass_by, drive_loop and drive_spin_down (the spin-up's coil clank is the pipe thump).

## The drive (`audio/drive_*.wav`)

A heavy mass spinning: one voice for all four files (`drive_layers` in `build.py`): the note, a saw low-passed at
900 Hz with a 4 Hz throb; the octave below it, a sine; a second voice 0.5 Hz sharp, so the whole swells once a
second; and a band of noise at 700 Hz. The note is 147 Hz (D3 is 146.83 Hz, 1.9 cents lower), so that a 2.0 s loop
holds a whole number of cycles of everything in it.

| File | Length | What it is |
|---|---|---|
| `drive_spin_up.wav` | 3.000 s (144,000 frames) | a clank of the coils engaging (the pipe thump 9 semitones down), then the pitch climbs from 49 Hz to 147 Hz in 2.55 s, fast at first; the last 0.45 s is the steady note |
| `drive_loop.wav` | 2.000 s (96,000 frames) | the steady note, rendered as a loop: its end runs into its start |
| `drive_spin_down.wav` | 1.744 s | from the steady note the pitch falls to 56 Hz, slowly at first, and the loudness to nothing |
| `drive_run.wav` | 5.000 s (240,000 frames) | the spin-up and the loop in one file, to be looped from 3,000 ms |

**The joins.** The skill renders each sound by itself, so `ship.py` joins them: all four take the loop's gain; the
spin-up's last 60 ms are cross-faded into the loop's last 60 ms, so its last frame runs into the loop's first; the
spin-down's first 60 ms are cross-faded from the loop's first 60 ms, so the loop's end runs into it; and
`drive_run.wav` is the spin-up followed by the loop. The two sides of a cross-fade are the same note at phases the
renders leave to chance, so a linear fade would dip where they are out of phase and an equal-power one swell where
they are in phase (the first version's did, by 2 to 4 dB): `crossfade` in `ship.py` weighs them by their measured
correlation so that the power of the sum holds. `check_levels.py` measures each join's sample step against the largest
inside the loop, and its level (the RMS over 27.2 ms, two periods of the octave below, read every 10 ms for 100 ms
each side of the seam) against the range the loop's own level spans, within 1 dB.

**The loudness.** The loop sits 3 dB under the set (its trim), at -21 LUFS as `check_levels.py` reads it, and the
cues play the four at a volume of 0.5, as before.

### For the programmer: when each plays

As before the redesign; only the numbers changed:

- `effect.drive.run` plays `drive_run.wav`: the 3 s spin-up, then the loop from 3,000 ms until its voice is stopped.
- `effect.drive.loop` plays `drive_loop.wav` looping, `effect.drive.spin_down` the fall once, and
  `effect.drive.spin_up` the spin-up alone: a program that would start the loop itself must start it exactly 144,000
  frames (at 48,000 Hz) after it; `effect.drive.run` needs no such timing and is the one to use.
- All four cues have a volume of 0.5 and a priority of 5 and must keep the same volume as one another, or the joins
  step. The spin-down starts as the loop's first frame: stopped at another moment, a cross-fade of 20 to 40 ms (the
  cockpit fades the voice over 30 ms) hides the difference.
- `effect.cockpit.drive_slowing` now has a sound of its own (`drive_slowing.wav`), which the program asks for as the
  drive ends, with the spin-down: a rush of noise and a thud, with no tone, so that the two do not clash.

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
- Three voices on channels 1 to 3 with presets 0 to 2 of bank 1: the upper (D4 to G5) on the reed, the middle (F3 to G4) on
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
  at tick 69,120. It sets each channel's bank (1, controller 0), preset and place from left to right (64, 76, 56)
  and nothing else.
- All three voices strike their keys about equally hard (80 to 92 of 127). The balance of the voices and the
  loudness of the whole are in the bank's samples (`level` in `bank.py`), because players differ in how they turn
  key strength and a bank's attenuation into loudness.
- Since the composed pieces came in, the tune is heard only in the three endings (`music.ending.outcome_1` to `_3`),
  which have no pieces of their own yet.

## The composed music

Original music for this game, written note by note for the Roland MT-32 with the music-production skill and an
MT-32 plugin of it, each piece in a working folder of its own outside this repository (by default
`~/Devel/long_ebb_music/<folder>`, a Git repository each, with its score script, notes, review answers and builds).
The General MIDI version of each piece is derived from the MT-32 file's notes (programs and drums mapped to General
MIDI, written with sparse drums, or none, for a bank like this game's), and recorded on MuseScore's MS Basic bank
with FluidSynth 2.4.8. The pieces in the game are each folder's current deliverables, approved by the owner or not:

| Piece | Cue | Folder | Version | Length | `length_ticks` | Files here |
|---|---|---|---|---|---|---|
| title theme | `music.title` | `title` | v4 | 48.000 s | 3360 | `music/title_mt32.mid`, `music/title_gm.mid`, `audio/title_gm.ogg` |
| the Vellid's talk | `music.talk.vellid` | `talk_vellid` | v1 | 55.862 s | 3911 | `music/talk_vellid_mt32.mid`, `music/talk_vellid_gm.mid`, `audio/talk_vellid_gm.ogg` |
| the Orrow's talk | `music.talk.orrow` | `talk_orrow` | v2 | 54.545 s | 3819 | `music/talk_orrow_mt32.mid`, `music/talk_orrow_gm.mid`, `audio/talk_orrow_gm.ogg` |
| the Sesh's talk | `music.talk.sesh` | `talk_sesh` | v2 | 51.429 s | 3601 | `music/talk_sesh_mt32.mid`, `music/talk_sesh_gm.mid`, `audio/talk_sesh_gm.ogg` |
| the Warden's talk | `music.talk.warden` | `talk_warden` | v2 | 68.571 s | 4801 | `music/talk_warden_mt32.mid`, `music/talk_warden_gm.mid`, `audio/talk_warden_gm.ogg` |

How each piece is made, and why, is in its folder's `NOTES.md`; the four-note figure the title states, and the
endings are to quote, in the folders' `FIGURE.md`. Not composed yet: the three endings (on the placeholder tune) and
the flight and fight music (no cues).

**Bringing a piece in.** `python3 tools/music_import.py [piece ...]` (`--from DIR`, or `$LONG_EBB_MUSIC`, for
another place; `--list` says what each piece is and its `length_ticks`) copies the MT-32 and General MIDI files of
each folder's `out/` byte for byte and makes the recording from the General MIDI render there. After a new version
of a piece is built in its folder, that one command brings it in; then, if its length changed, its `length_ticks`
in `tools/cues.fragment.json` (and `python3 tools/cues_merge.py`), and the ledgers (`python3
tools/check_ledger_audio.py --update`, `python3 tools/assets_ledger.py`). The script only reads the folders, and
reads nothing in them but those three files of each piece: the folders stay as they are, to be worked on and
built again. It needs numpy and ffmpeg with libvorbis; the same inputs give the same bytes (checked: two runs gave
the same files).

**What ships, and what does not.** The MT-32 files are the cues' first source: the game plays them on its emulated
MT-32 when the player has chosen it and has the ROMs, which are the player's own and are in no pack. The renders
made on the MT-32 in the folders (`*_mt32_v107.wav`, `*_mt32_v207.wav`) are made with Roland's ROMs and are never
copied here; nothing here needs the ROMs. The recording, the second source, is the General MIDI render on MS Basic,
so it is under MS Basic's MIT licence (`LICENSE-MS-BASIC.md`); the MIDI files are CC0 1.0.

**The recordings.** The render on MS Basic runs on past the piece's end until every note has died away (2 to 10 s
more), and FluidSynth's default gain leaves it quiet (-32 to -34.5 LUFS). `music_import.py` cuts it to exactly one
pass (the MT-32 file's length: its tempo and the end of its longest track), lays what rang on past the end over the
start, as a second pass hears the first's last notes, so that the recording loops without a step, and turns it to
the loudness of the same piece on the MT-32 (`LOUDNESS` in the script: the one-pass render on the 1.07 control
ROM, measured with ffmpeg's ebur128: title -23.0, Vellid -25.9, Orrow -26.8, Sesh -26.2, Warden -26.2 LUFS), so that
the cue's volume means the same on both devices, and the music sits 5 to 9 dB under the effects (-18 LUFS) before
the cue volumes (0.9 and 0.7) and the player's sliders. It is encoded as Ogg Vorbis (quality 5, 44,100 Hz, stereo):
the five are 4.5 MB, against 54 MB as WAV; the game decodes Ogg Vorbis to the frame, and the test
`long_ebb.each_composed_piece_plays_on_the_mt32_then_from_its_recording_then_on_the_bank` holds each recording to
exactly one pass of its MT-32 file. Peaks after the gain: -9.3 to -12.5 dB.

**Proved by the tests.** That test also reads each MT-32 file as the game does (no ROM is needed for that) and holds
its length, holds each General MIDI file to the same length and plays it on the game's bank (it is not silent),
and holds the cues' order (MT-32, recording, bank) and `length_ticks`. `long_ebb.a_talk_plays_its_peoples_tune_and_fades_it_when_it_is_left`
holds each people's `talk_tune` to its own cue, opens a new game's talk with the Warden with the game's cues
sounding as the launcher sounds them (the title's tune not playing), finds a tune playing, leaves the talk and finds
it still heard half a second on and gone after the second; `long_ebb.a_game_loaded_from_a_talk_fades_the_talks_tune`
loads a game saved at the cockpit from the Warden's talk with the load key and finds the talk's tune faded the
same way. The pack
checker reads the MT-32 files as well.

**Not known.** Nobody has heard any of it in the game: how the pieces sound, on the MT-32 or from the recordings;
whether the General MIDI files sound right on this game's cut-down bank (the folders rendered them on the whole MS
Basic only; this bank keeps one velocity layer, fewer samples and a sparse kit, and the Orrow's cowbell is a ride
here as there); the seams of the recordings by ear (measured: the step from each recording's last frame to its first is
smaller than the 99.9th percentile of the steps inside it, in both channels); and the level of the music against the effects in play.

## The bank (`music/ebb.sf2`, 24,875,526 bytes)

A General MIDI bank, so that the music written for the MT-32 and given a General MIDI version can be played by
everyone else, and the placeholder tune's three instruments beside it. 132 presets, 173 instruments, 828 mono
16-bit samples:

- **Bank 0, programs 0 to 127**: every General MIDI melodic program, with MS Basic's names (0 "Grand Piano" ...
  127 "Gun Shot"), its zones, envelopes, filters and modulators.
- **Bank 128, preset 0** ("Standard", the kit channel 10 plays): a sparse kit of 17 keys: 35 and 36 bass drum, 38
  and 40 snare, 42 closed, 44 pedal and 46 open hi-hat, 41, 43, 45, 47, 48 and 50 toms, 49 and 57 crash, 51 and 59
  ride. Every other key of channel 10 is silent, and so is every other kit (a program change on channel 10 falls back
  to this one).
- **Bank 1, programs 0 to 2**: "Ebb Reed", "Ebb Glass", "Ebb Pipe", made by `bank.py` as before (one zone over all
  keys, one mono sample at 37,589 Hz: a few lead-in cycles in which the upper harmonics start stronger and settle,
  then a loop of whole cycles, 128 frames a cycle at key 62 for the reed and the glass, 512 at key 38 for the pipe;
  the zone gives the loudness envelope and the loop mode). `music/ebb.mid` selects bank 1 (controller 0) before
  its programs. A player without bank 1 plays bank 0's programs 0 to 2 instead, as a General MIDI player would.

**The source.** MuseScore's "MS Basic.sf3" (MuseScore_General 0.2, a scaled-down MuseScore_General_HQ, after FluidR3Mono and FluidR3), at
MuseScore's commit 32f0a26e5b70d784a891a3637f32124431abed6f,
<https://raw.githubusercontent.com/musescore/MuseScore/32f0a26e5b70d784a891a3637f32124431abed6f/share/sound/MS%20Basic.sf3>,
51,278,610 bytes, SHA-256 `5ea2375e8bd7d8e71def1036978c1621e85b66934169b6a2744b27b9b3c2d99c` (`gm_bank.py` refuses
another). It is under the MIT licence; its notice, `MS Basic_License.md` from the same commit, is
`LICENSE-MS-BASIC.md` here, unchanged, and must go with every copy of the bank. The source is not in the repository: download it
to a folder outside it (`$MS_BASIC` above is its path; Git ignores `*.sf3` all the same, so that it is never added).
Its samples are Ogg Vorbis (an SF3 bank), which the game cannot read; `gm_bank.py` decodes them with SoX.

**What `gm_bank.py` changes** (the numbers are at its top), to bring 467 MB of 16-bit samples down to 24 MB:

- One velocity layer: the zones a key struck at 80 sounds, at the preset's level and the instrument's, now over all
  velocities (the velocity still sets the loudness, by the bank's modulators).
- Stereo pairs mixed to one mono sample in the middle, over the square root of two (157 pairs); a mix that would
  clip is turned down to full scale. The source's stereo links are all 0, so a pair is a right and a left sample
  over the same keys with the same loop.
- Fewer samples across the keys (not for the kit): neighbouring zones whose keys together span at most 8 are played
  by the one whose root key is nearest their middle, over all their keys (a zone the source already spread wider
  stays as it was; of the zones that came together, most now reach 3 to 5 semitones from their sample's root).
- Slower rates: a sample above 22,050 Hz is resampled (scipy's `resample_poly`) by 3/4, 2/3, 1/2, 1/3 or 1/4 to
  22,050 or below, one whose root key is below C3 (48) to 16,000 or below, the kit's to 32,000 or below; a loop
  shorter than 2,000 frames keeps its rate, so its length in frames stays whole. A loop is played on past its end
  before resampling, so its join stays smooth.
- Shorter samples: a looped sample is cut 8 frames after its loop. A loop ending later than 0.8 s after the
  sample's start (465 of 720 looped samples) is replaced by one of about 0.4 s ending there, made so that it cannot
  throb: its start is moved, by up to 10 ms or a cycle of the root, to where the 60 ms before it are most like the
  60 ms before its end; from the fade's start to the loop's end the sound is held at the level it has where the fade
  begins (divided by its own RMS over 20 ms or two cycles of the root, whichever is longer, centred on each frame),
  so a sound dying away no longer falls through the loop and rises at the join; and the last 60 ms fade into the
  60 ms before the start, keeping the power of the sum as far as the two are alike. Each new loop, played twice
  over, is then measured in windows of that length, half a window apart: a loop whose window strays more than
  1.5 dB from the loop's mean power is not made, and the sample runs to its cut like an unlooped one (30 samples);
  the script stops if a made loop strays further. Of the 435 new loops made, the median stray is 0.31 dB and the
  largest 1.49 dB (measured as a reviewer did, in 50 ms windows: median 0.19 dB, none over 3 dB, largest 2.29 dB;
  the first version's 0.4 s loops, faded over 0.15 s with no levelling, had a median of 2.3 dB, 145 over 3 dB and
  22 over 6 dB, the piano's up to 11 dB, and throbbed). An unlooped sample is cut at 1.5 s, fading out over its
  last 0.4 s. A loop that played on into release only (mode 3) now loops on through the release.
- Sample start and loop offsets of the zones are applied to the samples themselves; the other generators, the
  modulators and the samples' root keys and pitch corrections are kept.

`python3 tools/gm_bank.py --source "$MS_BASIC" --plan` lists each preset's samples and bytes before making it.

**Levels.** The samples keep the source's levels. FluidSynth plays an SF3 bank's samples louder than they are, since
it scales each decoded sample to full scale, so the source through FluidSynth sounds 2 to 8 dB louder, program by
program, than this bank. Without that scaling (the source made into an SF2 by the same script with no resampling),
a note of each program at velocity 80 on this bank is within 1 dB of it but for programs 113 (Agogo, -2 dB) and 124
(Telephone, -1.5 dB), and the
kit's hi-hats and cymbals are up to 2 dB quieter (their highest frequencies are gone).

**Time.** The game reads the bank once, and plays each MIDI file through it once, when first asked for, keeping the
result. Measured in a Release build on the development machine (the game's `render_midi` alone, three runs): the
synthesiser reads and checks the bank in about 25 ms (it does so again for each file played, which is not worth
keeping across files), `music/ebb.mid` (70 s) takes 73 ms in all (54 ms on the three-instrument bank) and the title
theme's General MIDI file (48 s) 87 ms. So the title's start costs about 0.1 s of rendering on the calling thread, and
reading 24 MB from disk.

**Proved by the test** `long_ebb.its_general_midi_bank_plays_every_program_the_kit_and_the_ebb_instruments`: the game's
own SoundFont check accepts the bank, it is under 25 MB, and through the game's MIDI player, each note on a player
of its own, every one of the 128 programs is heard and none plays as program 0 (as a program the bank lacked would),
each of the kit's 17 keys is heard and a key it lacks (39) is silent, a piece of five parts in the title's manner (programs 75, 49, 46, 43
and 98 at once) sounds every second and stays below full scale, and bank 1's three instruments sound and are not bank
0's pianos. Nobody has listened to the bank: how the thinned keys, the new loops and the cut samples sound is not
known.

## Measurements

`python3 tools/check_levels.py --table`, on the committed files (dB of full scale; "silence" is below -60 dB;
"A-weighted" is the RMS with each frequency weighed as the ear hears it; "Loudness" is ITU-R BS.1770's K-weighted
loudness of the loudest 200 ms, or of the whole for `drive_loop.wav` and `drive_run.wav`):

| File | Length s | Peak dB | RMS dB | A-weighted dB | Loudest 50 ms dB | Loudness LUFS | Clipped | Silence before ms | Silence after ms | Centre Hz | First | Last |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| bay_arrival.wav | 1.273 | -7.82 | -21.4 | -43.3 | -11.2 | -18.0 | 0 | 0.2 | 20.0 | 61 | -0.0000 | 0.0000 |
| bay_doors.wav | 3.174 | -3.26 | -25.0 | -38.6 | -9.4 | -18.0 | 0 | 1.0 | 20.0 | 147 | 0.0000 | 0.0000 |
| bay_doors_open.wav | 2.932 | -6.92 | -19.6 | -28.0 | -14.8 | -18.0 | 0 | 1.0 | 20.0 | 254 | 0.0000 | 0.0000 |
| bay_turn.wav | 1.478 | -4.62 | -25.7 | -34.5 | -11.9 | -21.0 | 0 | 1.0 | 19.9 | 196 | 0.0000 | 0.0000 |
| blaster.wav | 0.306 | -3.14 | -20.9 | -26.3 | -13.3 | -19.6 | 0 | 0.1 | 20.0 | 511 | 0.0000 | 0.0000 |
| bump.wav | 0.548 | -4.90 | -19.2 | -38.2 | -12.4 | -19.0 | 0 | 0.2 | 19.9 | 76 | 0.0000 | 0.0000 |
| bump_heavy.wav | 1.047 | -4.80 | -22.0 | -40.9 | -13.4 | -20.0 | 0 | 0.2 | 20.0 | 62 | 0.0000 | 0.0000 |
| chart_mine.wav | 0.849 | -2.74 | -24.0 | -39.9 | -11.9 | -20.0 | 0 | 0.6 | 19.3 | 110 | 0.0000 | 0.0000 |
| craft_engines_start.wav | 1.271 | -9.53 | -22.7 | -26.4 | -17.7 | -19.0 | 0 | 1.0 | 12.7 | 506 | 0.0000 | 0.0000 |
| craft_hum.wav | 1.585 | -9.56 | -19.6 | -27.2 | -17.5 | -19.0 | 0 | 1.0 | 20.0 | 268 | 0.0000 | 0.0000 |
| deal.wav | 0.790 | -8.32 | -23.1 | -23.9 | -17.5 | -19.0 | 0 | 0.2 | 20.0 | 1122 | 0.0000 | 0.0000 |
| drive_loop.wav | 2.000 | -12.88 | -18.7 | -34.0 | -17.9 | -21.0 | 0 | 0.0 | 0.0 | 106 | 0.1579 | 0.1572 |
| drive_run.wav | 5.000 | -11.90 | -19.6 | -35.1 | -17.8 | -22.3 | 0 | 0.4 | 0.0 | 100 | 0.0000 | 0.1572 |
| drive_slowing.wav | 1.211 | -9.75 | -26.8 | -31.0 | -15.4 | -22.0 | 0 | 1.0 | 20.0 | 853 | 0.0000 | 0.0000 |
| drive_spin_down.wav | 1.744 | -13.24 | -22.0 | -37.5 | -18.0 | -20.7 | 0 | 0.0 | 20.0 | 98 | 0.1578 | 0.0000 |
| drive_spin_up.wav | 3.000 | -11.90 | -20.4 | -36.1 | -18.0 | -20.4 | 0 | 0.4 | 0.0 | 95 | 0.0000 | 0.1572 |
| ebb.wav | 69.984 | -12.00 | -22.5 | -27.6 | -18.2 | - | 0 | 0.3 | 306.3 | 414 | 0.0000 | 0.0000 |
| engine_room_open.wav | 0.530 | -3.58 | -22.0 | -37.0 | -12.1 | -20.0 | 0 | 0.5 | 20.0 | 128 | 0.0000 | 0.0000 |
| explosion.wav | 1.322 | -4.03 | -21.9 | -34.8 | -11.9 | -18.0 | 0 | 0.2 | 19.9 | 154 | 0.0000 | 0.0000 |
| gun_ready.wav | 0.152 | -5.62 | -20.4 | -22.5 | -15.6 | -22.0 | 0 | 0.4 | 20.0 | 659 | 0.0000 | 0.0000 |
| hail.wav | 0.406 | -13.63 | -20.9 | -20.8 | -16.6 | -18.0 | 0 | 0.4 | 20.0 | 1121 | 0.0000 | 0.0000 |
| hit_given.wav | 0.392 | -1.94 | -23.2 | -28.4 | -14.4 | -21.1 | 0 | 0.1 | 20.0 | 439 | 0.0000 | 0.0000 |
| hit_taken.wav | 0.307 | -3.20 | -18.3 | -31.5 | -12.2 | -19.6 | 0 | 0.1 | 20.0 | 157 | -0.0000 | 0.0000 |
| klaxon.wav | 0.600 | -9.06 | -18.8 | -24.1 | -18.2 | -19.0 | 0 | 0.3 | 20.0 | 425 | 0.0000 | 0.0000 |
| lance.wav | 0.443 | -3.11 | -19.8 | -29.4 | -12.3 | -18.1 | 0 | 0.1 | 20.0 | 278 | 0.0000 | 0.0000 |
| launch.wav | 0.769 | -6.61 | -22.1 | -25.5 | -15.7 | -18.0 | 0 | 0.3 | 20.0 | 562 | -0.0000 | 0.0000 |
| menu_confirm.wav | 0.234 | -3.04 | -20.4 | -21.6 | -16.3 | -20.0 | 0 | 0.2 | 20.0 | 787 | 0.0000 | 0.0000 |
| menu_departure.wav | 1.339 | -7.17 | -21.4 | -27.6 | -14.6 | -18.0 | 0 | 0.3 | 20.0 | 346 | 0.0000 | 0.0000 |
| menu_move.wav | 0.073 | -8.81 | -19.4 | -18.6 | -17.8 | -22.1 | 0 | 0.1 | 10.6 | 1647 | 0.0000 | 0.0000 |
| pass_by.wav | 1.543 | -8.09 | -23.9 | -27.1 | -17.9 | -19.0 | 0 | 1.0 | 20.0 | 666 | 0.0000 | 0.0000 |
| pod_rush.wav | 1.733 | -3.13 | -21.7 | -24.0 | -11.0 | -18.0 | 0 | 0.1 | 20.0 | 1119 | 0.0000 | -0.0000 |
| ship_engines_start.wav | 1.840 | -8.48 | -20.4 | -36.6 | -12.0 | -18.0 | 0 | 1.0 | 20.0 | 91 | 0.0000 | 0.0000 |
| ship_hum.wav | 1.976 | -11.56 | -19.8 | -36.4 | -16.2 | -21.0 | 0 | 0.9 | 19.9 | 86 | 0.0000 | -0.0000 |
| system_damaged.wav | 0.464 | -3.04 | -19.5 | -29.3 | -10.5 | -18.0 | 0 | 0.2 | 20.0 | 262 | -0.0000 | 0.0000 |
| ui_refused.wav | 0.243 | -8.22 | -19.8 | -28.0 | -18.1 | -20.0 | 0 | 0.2 | 8.4 | 254 | 0.0000 | 0.0000 |

| Join | Step | Change of step |
|---|---|---|
| drive_loop.wav into drive_loop.wav | 0.03 | 0.06 |
| drive_spin_up.wav into drive_loop.wav | 0.03 | 0.06 |
| drive_loop.wav into drive_spin_down.wav | 0.03 | 0.06 |
| drive_run.wav into drive_loop.wav | 0.03 | 0.06 |

| Played together | Peak of the sum dB |
|---|---|
| hit_taken + system_damaged | -1.23 |
| hit_taken + explosion | -4.43 |
| bump_heavy + hit_taken | -1.80 |
| bump + hit_taken | -2.58 |
| bump_heavy + hit_taken + explosion | -1.70 |
| bump + hit_taken + explosion | -2.42 |
| lance + explosion | -3.11 |
| blaster + explosion | -3.90 |
| lance + blaster | -2.40 |
| lance + blaster + explosion | -2.16 |
| pod_rush + explosion | -2.39 |
| gun_ready + explosion | -4.03 |
| bay_doors_open + launch | -6.89 |
| drive_slowing + drive_spin_down | -11.67 |
| klaxon + drive_loop | -9.50 |
| launch + craft_engines_start | -6.70 |

A join's step and change of step are shares of the largest inside the loop: 1 or less cannot be told from the
loop's own frames. "Played together" is the peak of the sum of effects the game sounds in one tick, at their cue
volumes, from a common start.

The MIDI file played on the bank, measured when these files were made:

| Player | Length s | Peak dB | RMS dB | Notes |
|---|---|---|---|---|
| the game's own MIDI player and bank check, built into a small test program | 69.984 | -12.00 | -22.2 | the bank passes the check; the last 200 samples are silent |
| `fluidsynth -ni -g 1 -F out.wav -r 44100 music/ebb.sf2 music/ebb.mid` (2.4.8) | 71.986 | -17.93 | -28.8 | loads, with no warning; quieter by its own gain and with its reverb |
| Polyphone, export of the bank to SFZ from the command line | | | | loads and writes 132 presets and 828 samples |

The FluidSynth and Polyphone rows were measured again on the General MIDI bank, with the tune selecting bank 1:
FluidSynth's render is the same, sample for sample, as that of the three-instrument bank before it. The game's
player row is from the three-instrument bank; it chooses the same three presets now, and was not measured again.

The game's player and `audio/ebb.wav` agree: in five bands (to 150 Hz, 400, 1000, 3000, above) their energy is
within 0.5 dB, and their loudness over time correlates at 0.985.

## The cues (`tools/cues.fragment.json`)

A fragment for the game's `cues.json`, of the form in `docs/modding/experimental/sound.md` (`tools/cues_merge.py`
writes `cues.json` from it with the program's names):

- `music.title` and `music.talk.<species>` (vellid, orrow, sesh, warden) play their composed pieces (*The composed
  music*), looping: the MT-32 file first (`music/<piece>_mt32.mid`, heard only when the player has chosen the MT-32
  and its ROMs loaded), then the recording (`audio/<piece>_gm.ogg`), then the General MIDI file on the bank
  (`music/<piece>_gm.mid`); each source gives the piece's length in ticks (`length_ticks`, one pass, which the game
  reads only for a closing tune). The talk tunes are turned down (0.7) so they sit under reading; the title plays at
  0.9.
- A talk asks for its tune by number, and for the silence by number when it is left (the program's conversation
  takes the tune from the species' `talk_tune`, and the silence from `control.silence`'s effect number): so
  `species.json` gives each people a `talk_tune` (242 the Vellid, 243 the Orrow, 244 the Sesh, 245 the Warden: 240
  and the species' number), `cues_merge.py` adds those numbers and 240 for `control.silence` to `numbers`, and
  `control.silence` fades the tune out over a second (`"when_recorded": "fade_out"`; its one source, a driver's
  effect 240, plays nothing in this game, which has no original driver, and is there for the number). The ending
  and the ship viewer ask for `control.silence` by name as they end, and so fade their tune too; and a game loaded
  (from a talk, say), or the main menu chosen, fades a tune playing as `control.silence` does.
- `music.ending.won` is a closing tune of 2,800 ticks (40 s at 70 ticks a second, bar 27 or so of the tune), each
  source with its `length_ticks`.
- The fight and the trade, as before the redesign (each cue keeps its priority and volume): `effect.fight.lance` (the
  program's `effect.cockpit.main_gun`, at full volume), `effect.fight.blaster` (0.8; the number 3, a bolt leaving a
  barrel, the turret's too), `effect.fight.bump` (0.7) and `effect.fight.bump_heavy` (1.0) (the numbers 10 and 15),
  `effect.fight.hit_given` (0.9), `effect.fight.explosion` (`effect.cockpit.explosion`, priority 6),
  `effect.cockpit.launch` (0.8), `effect.fight.hail` (0.7), `effect.cockpit.klaxon` (0.7, sounded once a second over
  the drive's hum while a fleet is near), `effect.ui.move` (0.4), `effect.ui.confirm` (0.6), `effect.trade.deal`
  (0.8). `check_levels.py` holds the lengths: the lance 0.3 to 0.7 s (it fires again after 1.6 s at the soonest), the
  blasters 0.15 to 0.4 s and shorter than the lance (a craft fires again after 0.8 s), the klaxon 0.4 to 0.8 s, the
  bumps 0.3 to 0.8 and 0.7 to 1.2 s (the heavy one the longer), the blow on the tug 0.2 to 0.45 s, shorter than the
  lighter bump and no quieter than it as the ear weighs it, the menu step 0.03 to 0.15 s and the gun's ready tick
  0.08 to 0.4 s.
- The blow on the tug: `effect.cockpit.hit` (0.6, asked for by name when a shot lands on the tug, and on top of a bump
  that costs something) plays `hit_taken.wav`. `effect.cockpit.system_damaged` (a part lost, priority 5) now plays a
  sound of its own, `system_damaged.wav`; it shared `hit_taken.wav` before.
- New: `effect.ui.refused` (0.6, priority 2; the engine room refusing a part, the trade page refusing a deal or a
  step), `effect.menu.departure` (0.8, priority
  3), `effect.cockpit.gun_ready` (0.5, priority 2: it comes after every shot of the lance),
  `effect.cockpit.ship_engines_start` (0.7) and `effect.cockpit.craft_engines_start` (0.6) (priority 3),
  `effect.cockpit.ship_hum` and `effect.cockpit.craft_hum` (0.5, priority 2), `effect.cockpit.drive_slowing` (0.6,
  priority 4), `effect.cockpit.pass_by` (0.7, priority 3), `effect.pod.rush` (full volume, priority 6, with the
  explosion), `effect.engine_room.open` (0.7, priority 2), `effect.chart.mine` (0.8, priority 3), `effect.bay.arrival`,
  `effect.bay.doors` and `effect.bay.doors_open` (0.9, priority 4) and `effect.bay.turn` (0.8, priority 3). Each is a
  one-shot: none loops.
- The drive: `effect.drive.run` (`drive_run.wav`, looping from 3,000 ms), `effect.drive.spin_up`, `effect.drive.loop`
  (looping) and `effect.drive.spin_down`, each at 0.5 with priority 5. See *The drive*.
- `numbers` 1 to 5 are the lance, hit given, explosion, hail and deal, for fight code that has a number. They are
  this game's own choice; fight code may as well ask by name.

## Choices made here

- **The format: WAV, 48,000 Hz, mono, 16 bit.** The game reads WAV, Ogg Vorbis, FLAC and MP3 of one or two channels
  at any rate, but decodes every recording into 16-bit samples, resamples it to the output's rate (44,100 Hz unless
  the settings say otherwise) by straight lines between samples, and plays a mono file on both sides with no place
  in the stereo field. So 24 bits would add size and nothing heard (the 24-bit masters stay with the design's
  renders), and a stereo file of an effect would gain nothing over mono. WAV keeps every frame where it is: the drive's
  joins across three files and the run's loop start at 3,000 ms need exact lengths, which a Vorbis or MP3 encoder
  does not keep (MP3 pads its ends), and the test reading the cues expects the `.wav` names. FLAC would hold the same
  frames in about half the size but would need `check_levels.py` to decode it. The 48 kHz is what the masters are
  rendered at; the mixer's resampling to 44.1 kHz is a straight-line interpolation either way.
- **The size.** The effects are 4.1 MB (34 files) against 0.74 MB for the earlier 17 at 22,050 Hz; with the tune
  (3.1 MB) `audio/` is 7.2 MB, against 3.8 MB before. The largest effect is `drive_run.wav`, 480 kB.
- **One variant ships.** The design has two to four variants of the sounds heard often (the guns, the hits, the bumps,
  the menu step), for listening; the game's mixer has no random choice among a cue's sources, so the first ships
  (`VARIANTS` in `ship.py` can name another).
- **The hums are one-shots.** A looping effect is stopped only by the program that starts it as a voice (the drive's
  hum) or by a stop of everything, and the program plays `ship_hum` and `craft_hum` with no voice and stops them with
  `control.engines_quiet`, which a recording does not hear. A looping hum would run on after the engines stop, so the
  starts and hums are one-shots of about two seconds that swell and fade; `ship_hum_loop` and `craft_hum_loop` are in
  the design for a program that holds them (see *What the game would need*).
- The drive's note is 147 Hz, not D3's 146.83 Hz, so that a 2.0 s loop has whole cycles.
- `drive_run.wav` repeats the other two files' frames (480 kB): the mixer has no way to start one recording at the
  frame another ends, and a loop start within one file does that.
- `audio/ebb.wav` stays 22,050 Hz mono (3.1 MB): the tune is not part of this redesign.
- The ledger check is `tools/check_ledger_audio.py`, named for its area so that it does not collide with another
  area's.

## The background sounds of places

`amb_cockpit`, `amb_engine_room` and `amb_bay` are stereo loops, 14 to 16 dB under the effects as rendered, shipped as
48,000 Hz, stereo, 16 bit FLAC (lossless, so each loop's end runs into its start; 1.8 MB the three). `cues.json` names
them `ambience.cabin`, `ambience.engine_room` and `ambience.bay`, each at a volume of about a half, which puts them
under the music, and its `"places"` says which screens have which (`docs/modding/experimental/sound.md`, *Background
sounds of places*):

| Screens | Sound |
|---|---|
| the cockpit (`cockpit`, `practice_fight`), and the rooms aboard the tug (`room.tug_bridge`, `tug_cockpit`, `tug_lock`, `tug_below`) | `ambience.cabin` |
| the engine room (`engine_room`) | `ambience.engine_room` |
| the ark's airlock (`room.ark_lock`) | `ambience.bay` |
| the ark's bridge (`room.bridge`), the title and main menu, 3D scenes, sequences, the credits and the ending | none |

A screen not named (the chart, a system's page, trading, a talk, the Pause menu) keeps the sound of the screen under
it. No bed has been made for the ark's bridge or for a station.

## What the game would need

Sounds that are designed (in `tools/sfx_design/`, heard on the audition page) but that no cue can play as they are
meant to without a change to the program:

- **Held engine hums.** `ship_hum_loop` (6 s) and `craft_hum_loop` (4 s) are loops. The cockpit would have to start
  `effect.cockpit.ship_hum` (or the craft's) as a voice, as it does the drive's, and stop that voice with a short fade
  where it now sends `control.engines_quiet` (the throttle shut, a change of view); the cues would then loop them.
- **Variants.** A cue whose sources were chosen among at random (without repeating the last) would let the variants
  of the guns, hits, bumps and menu step ship.

## What only listening can tell

None of this has been heard. A listener should check, on the audition page or in the game: that the set is heavy,
mechanical and dull and not a pile of booms; that the lance reads as a cannon and the blasters as a smaller gun; that
the blow on the tug and the bumps can be heard on small speakers (most of them is below 150 Hz: the bump keeps 22 dB
under its whole above 400 Hz, the bay's arrival 25 dB, the hum 21 dB); that the system damage is told from a plain hit;
that the recorded layers sit inside the sounds and do not stand out as samples (the door slams and the creaks
especially); that the menu step is not tiring at 0.4; that the klaxon still reads as an alarm over the new drive; that
the drive's spin-up runs into its loop and the loop into the spin-down with no click or step (the measured joins are
smooth) and that its swell once a second is not felt as a repeat; that the engines' starts and hums, as one-shots, do
not sound cut off; and that each cue's volume suits it in the game.
