# Sounds by name: `cues.json`

*Experimental.* Every sound a game makes is asked for by a name: `music.title`, `effect.ui.confirm`,
`control.stop`. A game's `cues.json` says what each name plays. In a [pack](packs.md) a name can play a recording
or a MIDI file; in Lightspeed and Hyperspeed every name plays an effect of the original's sound driver.

**Who may give a `cues.json`.** A pack gives one at its top, beside `game.toml`. A mod over a pack may give one too,
which goes over the pack's (see *Layers* below). A mod over Lightspeed or Hyperspeed may not yet: the launcher stops
and says so. Such a mod changes how the drivers play an effect with `sound.json` and `mt32.json`, as before (see
[the modding guide](../README.md)). The names of the original games' cues are not promised: a release may rename one.

## The file

    {
      "soundfont": "music/bank.sf2",
      "cues": {
        "music.title":       {"sources": [{"recording": "audio/title.ogg", "loop": true, "loop_start_ms": 2400}]},
        "music.ending.won":  {"closing": true, "sources": [{"midi": "music/won.mid", "length_ticks": 1400}]},
        "effect.ui.confirm": {"priority": 2, "volume": 0.8, "sources": [{"recording": "audio/confirm.wav"}]},
        "control.next_part": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 3}]}
      },
      "numbers": {"26": "effect.ui.confirm"}
    }

**Names** are `<class>.<area>.<what>` or `<class>.<what>` (two parts or more), in lower-case letters, digits and `_`.
The class is `music` (a tune), `effect` (a sound effect) or `control` (silencing a tune or moving it on); an entry's
`"class"` may say otherwise.

**Sources** are tried in order, and the first that can play now is used:

| Source | Fields | Plays when |
|---|---|---|
| `{"recording": path}` | `loop`, `loop_start_ms`, `length_ticks` | there is sound, and the file can be read: WAV, Ogg Vorbis, FLAC or MP3, of one or two channels |
| `{"midi": path}` | `loop`, `length_ticks` | there is sound, the file names a `"soundfont"` and both files can be read |
| `{"driver": device, "effect": n}` | `argument` | the device is in use: `"adlib"`, `"mt32"`, or `"any"` (an original game's drivers) |

Paths are among the game's files (a pack's, with any mods' over them), written with `/`. A path that starts with `/`
or `\`, holds a `:`, or climbs out with `..` is refused, and so is an extension other than `.wav`, `.ogg`, `.flac` or
`.mp3` for a recording and `.mid` or `.midi` for MIDI. A file that cannot be played is told of once, and the next
source is tried. An MP3 cannot loop without a gap (its encoder adds silence), so a looping MP3 is told of at load;
OGG, FLAC and WAV loop exactly.

**What else an entry says:**

- `priority` (0 to 100, 1 if not given): eight recorded effects can sound at once. With all eight busy, a new effect
  takes the place of the oldest of the lowest priority, if that is lower than its own; otherwise it is not heard.
- `volume` (0 to 1): its loudness on its bus. The player's own volume applies on top.
- `loop_start_ms` (0 to 600000): where a loop starts again. One at or past the end of the recording is told of when
  it first plays, and the recording then loops from its start.
- `when_recorded` (`none`, `stop_music` or `fade_out`), for a control cue: what it does to a tune playing from a
  recording or MIDI file. A fade takes a second; asking for another while one is under way changes nothing.
- `closing`: the game waits for this tune to end (an ending's last tune). Each of its recording and MIDI sources
  must then give `length_ticks` (0 to 252000): how long the game waits, in simulation ticks. Ticks are counted by the
  game, not by the sound, so a recording cannot change when the game moves on. There are as many ticks a second as
  the settings' `tick_rate` says (70 unless changed).

**`soundfont`**: the SoundFont 2 bank (`.sf2`, at most 128 MB) MIDI files play on. A MIDI file is played through it
once, when first asked for, into a recording the game keeps; channel 10 plays the bank's drums (bank 128), as
General MIDI has it. At most 64 notes sound at once (a note beyond them takes the place of one dying away, or is not
heard), notes still sounding when the song ends are cut off, and a song may last at most ten minutes and hold at most
500000 events. A bank whose parts point outside it, or whose samples or loops can end at or past the end of its
sample data, is refused. The same song and bank give the same samples on one platform; another platform's
mathematics library may differ in the last bits.

**`numbers`** says which cue an effect number means, for code that has a number (a species' fight code). Every
number must name a cue.

## Limits

A recording is read whole (a file of at most 256 MB) and decoded when it first plays, which can make the game pause
for a moment on a long one; it may last at most ten minutes at 48000 frames a second. A recording of more than two
channels is refused when it first plays, and the next source is tried. Decoded recordings and played MIDI files are
kept for the run up to 128 MB; past that, the least recently used that is not playing is let go and read again
when next asked for.

## Buses and what stops what

Music and effects are two buses, which follow the Settings' *Music* and *Effects* switches. One tune plays at a time:
a new one stops the last, whether it was a recording or the driver's (the game's `control.silence` stops a driver's
tune). Asking for `control.silence` stops a recorded tune, and `control.stop` (or switching the sound off) stops
every recording, whether or not the game's `cues.json` has those names.

A looping effect is stopped by nothing but a stop of everything, unless the program that started it asks for its
voice to be stopped: the spindrive's hum is, and fades out over 30 milliseconds (a voice already fading out when
everything is stopped finishes its fade). The program asks for the drive's cues only where the game has them:
`effect.drive.run` (a looping recording, whose `loop_start_ms` may skip a spin-up) as the drive's rush begins,
`effect.drive.loop` (looping) in its place when the rush is joined late (a game loaded in it, or the sound switched
on in it; a game with `effect.drive.run` and no `effect.drive.loop` hears nothing then), and `effect.drive.spin_down`
once as the rush ends or is left. A game with none of them hears nothing of the drive.

## Layers

A mod's `cues.json` over a pack's goes over it name by name. An entry replaces what it names of the cue of its name
(`class`, `priority`, `volume`, `when_recorded`, `closing`) and keeps the rest, so a recording laid over a closing
tune still closes the game (and must then give `length_ticks`). Its sources come first, with the pack's after them,
so a recording the player lacks falls back to the pack's sound; say `"keep_lower": false` to drop the pack's
sources. An entry for a name the pack does not have is told of at load, with the nearest names there are, and never
plays, unless it says `"new": true`. A `cues.json` that cannot be read stops the launcher, naming the mod and the
cue.
