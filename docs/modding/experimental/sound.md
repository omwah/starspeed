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

**Names** are `<class>.<area>.<what>` in lower-case letters, digits and `_`. The class is `music` (a tune), `effect`
(a sound effect) or `control` (silencing a tune or moving it on); an entry's `"class"` may say otherwise.

**Sources** are tried in order, and the first that can play now is used:

| Source | Fields | Plays when |
|---|---|---|
| `{"recording": path}` | `loop`, `loop_start_ms`, `length_ticks` | there is sound, and the file can be read: WAV, Ogg Vorbis, FLAC or MP3 |
| `{"midi": path}` | `loop`, `length_ticks` | there is sound, the file names a `"soundfont"` and both files can be read |
| `{"driver": device, "effect": n}` | `argument` | the device is in use: `"adlib"`, `"mt32"`, or `"any"` (an original game's drivers) |

Paths are among the game's files (a pack's, with any mods' over them). A file that cannot be read is told of once,
and the next source is tried. An MP3 cannot loop without a gap (its encoder adds silence), so a looping MP3 is told
of when the file is read; OGG, FLAC and WAV loop exactly.

**What else an entry says:**

- `priority` (0 to 100, 1 if not given): eight recorded effects can sound at once. With all eight busy, a new effect
  takes the place of the oldest of the lowest priority, if that is lower than its own; otherwise it is not heard.
- `volume` (0 to 1): its loudness on its bus. The player's own volume applies on top.
- `when_recorded` (`none`, `stop_music` or `fade_out`), for a control cue: what it does to a tune playing from a
  recording or MIDI file (a fade takes a second).
- `closing`: the game waits for this tune to end (an ending's last tune). Each of its recording and MIDI sources
  must then give `length_ticks`: how long the game waits, in its ticks (70 a second), counted by the game and not by
  the sound, so that a recording cannot change when the game moves on.

**`soundfont`**: the SoundFont 2 bank (`.sf2`) MIDI files play on. MIDI files are played through it once, when first
asked for; channel 10 plays the bank's drums (bank 128), as General MIDI has it. A bank whose parts point outside it
is refused.

**`numbers`** says which cue an effect number means, for code that has a number (a species' fight code). Every
number must name a cue.

## Buses and what stops what

Music and effects are two buses, which follow the Settings' *Music* and *Effects* switches. One tune plays at a time:
a new one stops the last, whether it was a recording or the driver's (the game's `control.silence` stops a driver's
tune). `control.stop`, and switching the sound off, stops everything.

## Layers

A mod's `cues.json` over a pack's goes over it name by name: an entry replaces the cue of its name, and its sources
come first with the pack's after them, so a recording the player lacks falls back to the pack's sound. Say
`"keep_lower": false` to drop the pack's sources. An entry for a name the pack does not have is told of at load, with
the nearest names there are, and never plays, unless it says `"new": true`. A `cues.json` that cannot be read stops
the launcher, naming the mod and the cue.
