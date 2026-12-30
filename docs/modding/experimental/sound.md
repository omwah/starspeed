# Sounds by name: `cues.json`

*Experimental.* Every sound a game makes is asked for by a name: `music.title`, `effect.ui.confirm`,
`control.stop`. A game's `cues.json` says what each name plays. In a [pack](packs.md) a name can play a recording,
a MIDI file on a SoundFont, or a MIDI file on the emulated Roland MT-32; in Lightspeed and Hyperspeed every name plays
an effect of the original's sound driver.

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
        "music.chase":       {"sources": [{"mt32": "music/chase.mid", "loop": true},
                                          {"recording": "audio/chase.ogg", "loop": true}]},
        "effect.ui.confirm": {"priority": 2, "volume": 0.8, "sources": [{"recording": "audio/confirm.wav"}]},
        "control.next_part": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 3}]}
      },
      "numbers": {"26": "effect.ui.confirm"}
    }

**Names** are `<class>.<area>.<what>` or `<class>.<what>` (two parts or more), in lower-case letters, digits and `_`.
The class is `music` (a tune), `effect` (a sound effect), `control` (silencing a tune or moving it on) or `ambience`
(the background sound of a place, [below](#background-sounds-of-places)); an entry's `"class"` may say otherwise.

**Sources** are tried in order, and the first that can play now is used:

| Source | Fields | Plays when |
|---|---|---|
| `{"recording": path}` | `loop`, `loop_start_ms`, `length_ticks` | there is sound, and the file can be read: WAV, Ogg Vorbis, FLAC or MP3, of one or two channels |
| `{"midi": path}` | `loop`, `length_ticks` | there is sound, the file names a `"soundfont"` and both files can be read |
| `{"mt32": path}` | `loop`, `length_ticks` | the player has chosen the Roland MT-32 in Settings and its ROMs loaded, and the file can be read: see [music on the MT-32](#music-on-the-mt-32) |
| `{"driver": device, "effect": n}` | `argument` | the device is in use: `"adlib"`, `"mt32"`, or `"any"` (an original game's drivers) |

Paths are among the game's files (a pack's, with any mods' over them), written with `/`. A path that starts with `/`
or `\`, holds a `:`, or climbs out with `..` is refused, and so is an extension other than `.wav`, `.ogg`, `.flac` or
`.mp3` for a recording and `.mid` or `.midi` for MIDI, whether a SoundFont or the MT-32 plays it. A file that cannot be played is told of once, and the next
source is tried (an `mt32` source the device cannot play is passed over without a word). An MP3 cannot loop without a gap (its encoder adds silence), so a looping MP3 is told of at load;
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

## Background sounds of places

A place can have a sound of its own that goes on while the player is there: the air of a cabin, the hum of a hall. Give
it as a cue whose name begins with `ambience.`, and say in `"places"`, beside `"cues"`, which screens have it:

    {
      "cues": {
        "ambience.cabin": {"volume": 0.5, "sources": [{"recording": "audio/cabin.flac", "loop": true}]},
        "ambience.hall":  {"volume": 0.5, "sources": [{"recording": "audio/hall.ogg", "loop": true}]}
      },
      "places": {
        "cockpit": "ambience.cabin",
        "room.hall": "ambience.hall",
        "main_menu": null,
        "scene3d.*": null
      }
    }

- **Screens** are named as `screen_opened` tells them: `cockpit`, `practice_fight`, `chart`, `engine_room`,
  `talk`, `trade`, `system_view`, `main_menu`, a room as `room.<name>`, a 3D scene as `scene3d.<name>`, a sequence as `sequence.<name>`. A name
  ending in `.*` stands for every screen that begins so; an exact name is taken first.
- **The topmost screen that `"places"` names chooses.** A screen it does not name changes nothing, so a menu, a chart
  or a talk opened over the cockpit keeps the cockpit's sound. `null` makes a screen quiet. With no screen on display
  named, it is quiet.
- **It plays on without a break** between screens of the same sound, and crosses over to another, or fades out, in one
  second. It also plays on through fights, calls and `control.stop`.
- **The player's settings** apply as to effects: *Sound* or *Effects* switched off silences it, and switched on again
  it comes back. It takes none of the eight effect voices, and the *Music* switch leaves it alone.
- **Sources** must be recordings with `"loop": true` (FLAC, OGG or WAV; an MP3 cannot loop without a gap), of one or
  two channels. `volume` sets how loud it is: keep it under the tunes and the effects. Only `"places"` plays an
  `ambience` cue; asking for one by name (`ss.sound`, say) plays nothing and says so.
- **It is only heard.** It changes nothing of the game, its saved games or its recordings of play.
- A mod's `cues.json` may give `"places"` of its own, which go over the pack's screen by screen, and may name the
  pack's `ambience` cues or new ones (`"new": true`). Its file has `"cues"` all the same, `{}` where it changes no
  cue. A place that names no `ambience` cue is an error when the file is read.

## Music on the MT-32

An `mt32` source plays a Standard MIDI File (format 0 or 1) note for note on the emulated Roland MT-32, the synthesiser
the original games' MT-32 sound is made on. The ROMs it needs are the player's own and are in no pack. The source is
chosen only when the player has chosen *Device: Roland MT-32* in Settings (`device = "mt32"` in the settings file; the
folder of ROMs is `mt32_roms`, see [MT-32 sound](../../playing.md#mt-32-sound)) and the ROMs loaded; otherwise the next source of the
cue is tried. A pack that has an `mt32` source anywhere is offered the MT-32 in Settings, as the original games are;
a pack with none is not. So list the `mt32` source first, then a recording, then a `midi` source on the SoundFont,
for the player who has no MT-32 or has not chosen it. A mod on one of the original games (Lightspeed or Hyperspeed)
never has an `mt32` source played: those games' own drivers play on the MT-32 and take no files, so the source is
always skipped there, without a word, and the next source is tried.

- **What is played.** Every message of the file goes to the synthesiser as the file has it, at the time its tempo
  gives (tempo changes included): notes, program changes, controllers, pitch bend and system-exclusive messages
  (reverb, part settings, timbres, the system area's channel assignment), on the channels the file says. An MT-32's
  default is its melodic parts on channels 2 to 9 and the rhythm part on channel 10; channel 1 plays nothing unless
  a system message gives it a part. Meta events other than the tempo (names, lyrics, key signatures) are not played.
  A system-exclusive message that is not for an MT-32 (a General MIDI reset, say) is sent and does nothing.
- **Start and stop.** A tune begins with the synthesiser reset, as one switched on, so every tune is heard as the
  file makes it and not as the tune before left the synthesiser; a file that sets up its parts, reverb or timbres
  must do it itself, at its start. A tune that ends, or is stopped, has its notes released (a hold pedal up, all
  notes off, on every channel). One that ends of itself is let ring on for three seconds. One that is stopped is cut
  off at once.
- **Loops.** With `loop`, the whole file plays again from its first event when it ends, after the notes still
  sounding at its end are released (only those: a message sent at the seam would delay the first notes of the next
  pass); a file that loops must play for at least 250 ms, or the cue is refused (told once, and the next source is
  tried) and the checker fails it; its length is the time of its last event or the end of its longest track, whichever is later (put a
  meta end-of-track event, or a rest, after the last note to let a loop breathe). There is no loop start other
  than the file's start (`loop_start_ms` is not read here).
  **What a loop resets and what it does not.** At the seam, on each channel that strikes notes, the controllers
  are reset (the MT-32's "reset all controllers": modulation, expression, hold pedal) and the pitch bend is
  centred, and then the messages the file sends on that channel after its start (not at time 0) and before its
  first note (program changes, controllers such as volume and pan, pitch bends) are sent again, so a pass starts
  as the first did. Not reset: a volume or pan that the file changes later but never sets before the channel's
  first note (set it near the start if the loop is to restore it), and anything a system-exclusive message of the
  file set after the start of the pass (timbres, reverb, part settings, channel assignments): the seam itself sends
  no system-exclusive message and the synthesiser is not reset between passes. The file plays again from its first
  event, so its own messages at time 0, system-exclusive ones included, are sent again at each pass (a reverb or
  timbre setup at the start of the file is repeated, with the same values, which does no harm), and a
  system-exclusive message later in the file is sent again each time the pass reaches it.
  So a file that fades with controller 7 and loops should set controller 7 before its first note.
- **Time.** The tune keeps its own tempo in the time of the audio that is rendered, not the game's ticks: a slow
  frame or a stall of the game does not make the music late or leave a gap, and each message reaches the synthesiser
  at the exact time the file gives (the synthesiser is kept about 30 ms ahead of what is heard). The synthesiser
  takes each message at that time, without the delay a real MT-32's serial input adds. The synthesiser's
  rendering for a pack's tune runs on the audio thread, with the mixing: on a slow build (a Debug build, say) it
  can make the whole mix underrun and crackle, not only the music; use a Release build to judge it. (The original games'
  drivers are stepped by the game's ticks, as before.) `length_ticks` and `closing` mean what they mean for the
  other kinds: the game counts its ticks, and the tune is not stopped by it; each `mt32` source of a closing cue
  must give `length_ticks`.
- **Volume and the switches.** `volume` is how loud the synthesiser is heard while the tune plays (a gain on its
  output, 1 is as it sounds; the player's own volume applies on top). The *Music* switch off stops the tune and
  starts none. `control.silence` and `control.stop` (as set by the game) stop it, another tune takes its place,
  and a control cue with `"when_recorded": "fade_out"` fades it out over a second, as it does a recording, whether
  the cue's own source is a recording, a driver effect or a MIDI file.
- **Switching device while a tune plays.** The tune stops when the device changes (the synthesiser it played on is
  gone) and is not started again at once: the cue is chosen again, from its first source, the next time the game
  asks for it. A tune from a recording is not touched by the change, and plays on until then.
- **What an `mt32` source may be on.** Tunes: `music` cues, and `control` cues given sources as a recording is. An
  `effect` cue with an `mt32` source is refused when `cues.json` is read.
- **Limits** are those of the other MIDI kind: at most 500000 events, at most ten minutes, a file of at most 256 MB,
  and a system-exclusive message of at most 32768 bytes (a real MT-32 takes about a thousand; the checker warns
  above that), and at most 8 MB of such messages in all. A real MT-32's MIDI input takes about 1300 short messages
  a second at most (31250 baud) and queues 1024: the emulator renders more than that, a real one would not (the emulator's own queue of 1024 messages
  still drops a burst larger than that arriving at one instant), and the
  checker warns of a file that asks for more than 1300 in any quarter of a second (counted as a rate). A file that is cut short, is of format 2, counts time in frames or has events the reader does not
  accept is refused with the reason, told once, and the next source is tried.

To hear a file before it is in a cue, render it with `starspeed-mt32-render` (see [MT-32 sound](../../playing.md#mt-32-sound)). The pack
checker (`starspeed-pack check`) reads each `mt32` file as the game does, and warns of what an MT-32 cannot play as
written: more than eight melodic channels (an MT-32 has eight melodic parts), notes on channel 1 and on no other
melodic channel (an MT-32 uses channels 2 to 9 and 10 by default, so they are not heard),
system-exclusive messages longer than the hardware takes, more short messages a second than its input takes, and
messages that are not for an MT-32; and it fails a looping file shorter than 250 ms. (A MIDI file has
sixteen channels at most: a channel number above 16 cannot be written in one.)

## Limits

A recording is read whole (a file of at most 256 MB) and decoded when it first plays. In a pack's game played in a
window a tune (a `music` cue, from a recording or a MIDI file) is decoded beside the game, so a long one starts a moment
late, and what played before it plays until then. A cue of another kind, a tune with `"closing": true`, and any
recording of a mod on an original game are decoded at once, which can make the game pause for a moment on a long
one. A recording may last at most ten minutes at 48000 frames a second. A recording of more than two
channels is refused when it first plays, and the next source is tried. Decoded recordings and played MIDI files are
kept for the run up to 128 MB; past that, the least recently used that is not playing is let go and read again
when next asked for.

## Buses and what stops what

Music and effects are two buses, which follow the Settings' *Music* and *Effects* switches. One tune plays at a time:
a new one stops the last, whether it was a recording or the driver's (the game's `control.silence` stops a driver's
tune). Asking for `control.silence` stops a recorded tune, and `control.stop` (or switching the sound off) stops
every recording and any tune on the MT-32, whether or not the game's `cues.json` has those names. A game whose
`control.silence` says `"when_recorded": "fade_out"` has the tune faded out over a second instead, on the MT-32 too.
Loading a game, or any other start afresh of the screens (the main menu from the pause, the title after an
ending), does to a tune from a recording, a MIDI file or on the MT-32 what `control.silence` does, where the game's
`cues.json` has it (stopped, or faded), so a tune of the screens left (a talk's, say) does not play on into the
game loaded; nothing is sent to an original game's driver.

`control.stop` leaves the [background sound](#background-sounds-of-places) of a place playing, which the screens
shown choose; switching the sound off stops it too.

A looping effect is stopped by nothing but a stop of everything, unless the program that started it asks for its
voice to be stopped: the spindrive's hum is, and fades out over 30 milliseconds (a voice already fading out when
everything is stopped finishes its fade). The program asks for the drive's cues only where the game has them:
`effect.drive.run` (a looping recording, whose `loop_start_ms` may skip a spin-up) as the drive's rush begins,
`effect.drive.loop` (looping) in its place when the rush is joined late (a game loaded in it, or the sound switched
on in it; a game with `effect.drive.run` and no `effect.drive.loop` hears nothing then), and `effect.drive.spin_down`
once as the rush ends or is left. A game with none of them hears nothing of the drive.

## Music for a screen

The cockpit has a tune of its own in a game whose C++ rules name the stage the game is at
([`music_stage`](game-flow.md)): `music.flight.<stage>` while no fight is on and `music.fight.<stage>` while one is
(from the moment an attack is decided or the first shot is fired, until the fight is over). What played before has a
second to fade and then the tune starts, from its beginning: as the cockpit comes up, as a fight begins or ends, and
whenever something has stopped it (the pause, a page, a call). The stage is asked only then, so a tune that plays is
not changed by it. A stage whose cue the game's `cues.json` lacks starts nothing, and a game whose rules name no
stage, the original games among them, has no such tune.

The program plays no tune of its own for the star chart, the system's page or the trading page (only the title,
the opening, a talk's `music.talk.<species>`, the cockpit above and the ending have theirs). A game's script gives them one with the
events the screens tell and the `music` request ([what a handler may ask for](README.md#what-a-handler-may-ask-for)).
`screen_opened` is told as a screen comes on display, with its `name`; `screen_closed` as one leaves. A pack's star
chart is `chart`, the page of a system `system_view`, the trading page `trade` and a talk `talk` (the cockpit is
`cockpit`; the event's `name` is what to match, and a script that prints it sees every one). A screen that comes back
into view as the one over it closes is not told `screen_opened` again: the page of a system is opened over the chart,
and a talk or the trading page over the page, so leaving the page uncovers the chart with no event but the page's
`screen_closed`. A script that keeps the screens shown, as the events tell them, can play the tune of whichever is on
top. A tune asked for in a handler starts at the end of that tick, and one tune plays at a time, so asking for
another replaces it.

```lua
local ss = starspeed
local tunes = {chart = "music.travel", system_view = "music.business", trade = "music.business"}
local shown = {}  -- the screens on display, from the bottom, as the events tell them
local playing     -- the tune last asked for, while it is the one playing
local function follow()
    local top = shown[#shown]
    local tune = top and tunes[top]
    if not tune then playing = nil return end -- (a screen of no tune here: a talk plays its own)
    if tune ~= playing then ss.music(tune) playing = tune end
end
ss.on("game_loaded", function() shown, playing = {}, nil end) -- (the screens left are not told)
ss.on("screen_opened", function(e) shown[#shown + 1] = e.name follow() end)
ss.on("screen_closed", function(e)
    for i = #shown, 1, -1 do
        if shown[i] == e.name then table.remove(shown, i) break end
    end
    follow()
end)
```

Played through on small-trade (New game, the chart; Quay chosen and reached, its page; the trading page and back; a
talk with Pell and back; Leave, the chart again), it asks for `music.travel`, `music.business`, nothing as the trading
page comes and goes (its tune is the page's), nothing as the talk opens (the talk's own plays), `music.business` as the
talk closes, and `music.travel` as the page is left. `music.travel` and `music.business` are cues of the pack's
`cues.json` (any names of class `music`). A screen not in `tunes` (a cockpit, the title) leaves what is playing, or
plays its own, and the tune is asked for again when a screen of `tunes` is on top once more. `playing` is not saved:
loading a game silences the tune, and the loaded game's screen, told `screen_opened`, asks again (only that screen
is told: the screens under it are not known to the script until they are opened again). The walk plays no
sound, so this changes nothing it reports.

## Layers

A mod's `cues.json` over a pack's goes over it name by name. An entry replaces what it names of the cue of its name
(`class`, `priority`, `volume`, `when_recorded`, `closing`) and keeps the rest, so a recording laid over a closing
tune still closes the game (and must then give `length_ticks`). Its sources come first, with the pack's after them,
so a recording the player lacks falls back to the pack's sound; say `"keep_lower": false` to drop the pack's
sources. An entry for a name the pack does not have is told of at load, with the nearest names there are, and never
plays, unless it says `"new": true`. A `cues.json` that cannot be read stops the launcher, naming the mod and the
cue.
