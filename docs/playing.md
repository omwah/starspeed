# Playing Lightspeed and Hyperspeed

How to run the two DOS games from your own copy, with the launch options, controls, settings, MT-32 sound and saved
games. Several options apply to pack games too. To build the program first, see the [README](../README.md#try-starspeed)
and [building](building.md). Commands here use a debug build's path; use your own build's.

## What you need

A copy of the game you want to play, *Lightspeed* or *Hyperspeed*, as its files in a directory:

| Game | Program file | Overlay file |
|---|---|---|
| Lightspeed | `LIGHTSPD.EXE` | `LIGHTSPD.OVL` |
| Hyperspeed | `HYPER.EXE` or `HYPERSPD.EXE` | `HYPERSPD.OVL` |

File names may be in either case. Files the program does not know are refused with a message that says what was
found. See [importing](importing.md).

## Launch options

    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed

Which game it is comes from the files. The first menu starts a game, loads one, and has practice combat, the ship
viewer, Settings and Quit game.

| Option | What it does |
|---|---|
| `--data DIR` | the game directory (required) |
| `--save-dir DIR` | where games are saved (default `$XDG_DATA_HOME/starspeed`, else `~/.local/share/starspeed`, else `%APPDATA%\starspeed`) |
| `--settings FILE` | the settings file (default `starspeed/settings.toml` under `$XDG_CONFIG_HOME`, else `~/.config`, else `%APPDATA%`) |
| `--scale N` | the window's size as a multiple of 320x200 (overrides the settings) |
| `--flight-controls NAME` | the control layer of the fights, `original` or `quick` (overrides the settings) |
| `--mods DIR` | the directory of mods (default `./mods`, if there is one) |
| `--no-sound` | play in silence: no sound device is opened |
| `--renderer=auto\|gpu\|software` | the graphics path of a game that draws on the GPU (a pack game): `auto` (the default) the GPU where one can be had, else the software painter; `gpu` the same, and where the GPU cannot be had the log says it was asked for; `software` the software painter. Also `STARSPEED_RENDERER` (in any case; a value that names no path is not taken, and the log says so); the command line's is taken over the environment's, and that over the settings' (`[video] renderer`); the start-up log says which path is in use, the choice and where it was made |
| `--software` | the same as `--renderer=software` (also `STARSPEED_SOFTWARE=1`; empty, `0`, `false`, `no` and `off` leave it off; `STARSPEED_RENDERER`, where set, is taken over it) |
| `--gpu-executor` | with the GPU (not `--renderer=software`): the window is the GPU's own and the GPU makes each picture from the frame's layers and shows it. A pack game does this without being asked; an original game only when asked (its 320x200 picture of palette indices, which opens a GPU for this alone). Also `STARSPEED_GPU_EXECUTOR=1`. Where it cannot be had or fails, everything is drawn in software; F3 says which |
| `STARSPEED_GPU_MODELS=1` | (an environment variable) an original game's models drawn by the GPU, sharper, under the cockpit: Settings, Display, GPU-drawn models, or `[video] gpu_models` in the settings file, which this overrides (`0`, `false`, `no` and `off` turn it off). It needs a window and a GPU, and is not had with `--renderer=software` nor `--record`; it brings the GPU executor with it. From the settings the models are drawn as finely as the window shows them (2 to 8 pixels a unit); `1` asks for 4 and a number from 2 to 16 for that many. See [controls](controls.md#the-original-games-models-drawn-by-the-gpu) |
| `--vsync on\|low-latency` | pictures wait for the display's refresh (`on`, the default), or do not (`low-latency`: less delay, and they may tear); also `STARSPEED_VSYNC`; overrides the settings |
| `--interpolation on\|off` | smooth motion: pictures in a window are drawn between the game's ticks, a pack game's fight moving evenly at the display's rate, about a frame late (`on`, the default), or each at its last tick (`off`); also `STARSPEED_INTERPOLATION`; overrides the settings |
| `--antialias off\|4\|8` | the 3D scenes of a pack game drawn with their models' edges smoothed, by 4 or 8 samples a pixel, or not (`off`, the default); also `STARSPEED_ANTIALIAS`; overrides the settings; the flying views and the original games are never smoothed |
| `--lights auto\|off\|medium\|high` | the lighting of a pack game that asks for it (`auto`, the default: `medium` with a graphics card, `off` without); overrides the settings |
| `--surface-detail auto\|on\|off` | the patterns and markings on the models of a pack game that has them (`auto`, the default: `on` with a graphics card, `off` without; a picture made without a window has them unless told `off`); overrides the settings |
| `--glass auto\|on\|off` | the see-through glass on the models of a pack game that has any (`auto`, the default: `on` with a graphics card, `off` without; a picture made without a window has it unless told `off`); overrides the settings |
| `--no-intro` | leave out the logos and the opening |
| `--fight SPECIES[:LEVEL]` | start in a fight against species 2 to 18 (2 to 30 in Hyperspeed) at level 0 to 3 (2 unless given) |
| `--approach` | with `--fight`: start before anyone has fired |
| `--import-sav FILE` | start from a saved game of the original (`*.SAV`) |
| `--language CODE` | the language of the program's own words, from the files of [words](modding/words.md) beside it; also `STARSPEED_LANGUAGE` |
| `--ending` | show the ending of a new game |
| `--keys CODES --shot FILE.png` | no window: feed the keys (comma-separated codes such as `key:return`), one a tick, and write the last screen as a PNG (for more than one screen, use `--replay`); the opening is left out unless `--intro` is given, and no settings are written |
| `--walk` | no window: start a new game, make every screen the game can be asked for (the chart, each system's page, each species' trade page and conversation, the ending), print a line for each and exit 1 if any cannot be made; see [testing](modding/experimental/testing.md#walking-every-screen) |
| `--seed N` | start the random stream at N (by the clock without it) |
| `--record FILE` | write the run's input down when the window closes (`--mark-every N` adds a mark every N ticks); see [testing](modding/experimental/testing.md) |
| `--replay FILE` | no window: play a recorded input; `--hashes FILE` writes the state's hash at each mark, `--picture-hashes FILE` the hash of the picture at each mark, `--shot FILE.png` the last picture |
| `--allow-files FILE`, `--trace-files FILE` | limit a run to the files `FILE` lists (any other fails it, status 3), and write down every file it asked for |
| `--controls` (alone) | print the actions and their default keys as Markdown |
| `--benchmark` | no window unless `--benchmark-window` asks for one: measure how fast the machine draws and runs a pack game, by the standard set (`packs/benchmark/standard-1`) or `--data`'s own sequences; see [benchmarks](modding/experimental/benchmarks.md) |

## Controls

The keys are the original's, so the games' manuals apply. In the cockpit: the arrow keys steer (with Shift, roll),
`+`, `=` and `-` are the throttle, Return fires, Space changes the view, `T` picks a target, `K`, `G` and `F`
launch a kamikaze, a guided missile and a fighter, `N` is the star chart, `S` the spindrive, `E` the engine room,
`C` the status page and `P` the probe. Alt-G saves and Alt-L loads, and in a game whose ships hold their attitude (The Long Ebb) Alt-H switches the tug's hold on and off. The mouse and a gamepad steer as well.

Not the original's: Escape pauses (Shift with Escape is still the escape pod), and leaving the program is asked
about first.

Every action, its default keys and buttons and the two control layers are in [controls.md](controls.md).

## Settings

"Settings" on the first menu and on the Pause menu changes the control layer, the mouse speed, airplane control,
the keys and buttons, the sound and the display. What it changes is kept in the settings file, which can also be
written by hand:

    [video]
    scale = 3              # window size as a multiple of 320x200 (1 to 16)
    window_percent = 50    # only for a game made of files that names its own picture size: the window as a percent
                           # of that size (25 to 400), in place of `scale`
    fullscreen = false
    vsync = true           # pictures wait for the display's refresh; false: low latency (they do not, and may
                           # tear); only written when false (Settings, Display, Vsync)
    interpolation = true   # smooth motion: pictures drawn between the ticks in a window (a pack game's
                           # fight, about a frame late); false: each at its last tick; only written when
                           # false (Settings, Display, Smooth motion)
    star_map_turns = true  # the star map in three dimensions turns slowly by itself (a pack game that has one);
                           # only written when false (Settings, Display, Star map turns)
    gpu_models = false     # an original game's models drawn by the GPU, sharper; STARSPEED_GPU_MODELS overrides
                           # it; only written when true
    lights = "auto"        # the lighting of a pack game that asks for it: "auto", "off", "medium" or "high";
                           # --lights overrides it; only written when not "auto"
    surface_detail = "auto" # the patterns and markings on a pack game's models: "auto", "on" or "off";
                           # --surface-detail overrides it; only written when not "auto"
    glass = "auto"         # the see-through glass on a pack game's models: "auto", "on" or "off"; --glass
                           # overrides it; only written when not "auto"
    antialias = 0          # the 3D scenes of a pack game with their models' edges smoothed: 0 (off), 4 or 8
                           # samples a pixel; --antialias and STARSPEED_ANTIALIAS override it; only written
                           # when not 0 (Settings, Display, Scene anti-aliasing: in a window, of a game that
                           # has 3D scenes)
    renderer = "auto"      # a game that draws on the GPU (a pack game): "auto" (the GPU where one can be had,
                           # else software), "gpu" (the same; the log says so where it falls back) or
                           # "software"; taken at the next start; --renderer and STARSPEED_RENDERER (or
                           # STARSPEED_SOFTWARE) override it; only written when not "auto" (Settings,
                           # Display, Renderer)
    scaling = "auto"       # how the picture is scaled to the window: "auto" (the game's own), "nearest",
                           # "sharp" (sharp-bilinear) or "linear"; only written when not "auto" (Settings,
                           # Display, Scaling)
    correct_aspect = false # the original games' 320x200 picture shown 4:3, as on the displays it was made for,
                           # in a window sized to that; only written when true (Settings, Display, Aspect)
    hit_effects = true     # a game that shows where a blow struck (The Long Ebb): the flashes, sparks and the
                           # static over the view; only written when false
    view_label = true      # a game that names the view at its top left (The Long Ebb): FORE, STARBOARD, AFT,
                           # PORT or TURRET; only written when false
    cinematic = "look"     # a game with cinematic views (cameras outside the ship, F2 in a fight): "steer",
                           # "look" (only look: the flying keys do nothing) or "off"; only written when not "look"
    cinematic_auto = true  # such a game's views that come by themselves; only written when false
    detail = 3             # graphics detail in a fight (Alt-D): 3 Full; 2 Still Target (the chosen
                           # target is shown still); 1 Simple Ships (and ships in simpler shapes)

    [audio]
    volume = 0.8           # 0.0 to 1.0
    music = true           # the tunes
    effects = true         # the other sounds
    sound = true           # all sound (Alt-V)
    device = "adlib"       # the sound card played: "adlib" or "mt32"
    mt32_roms = ""         # a folder with the MT-32's ROMs, searched before the usual ones

    [menus]
    new_pages = true       # a pack game's Settings and Pause pages are made of controls (check boxes, sliders,
                           # choices); false: pages of words; --menus overrides it; only written when false

    [simulation]
    tick_rate = 70         # ticks per second; 70 matches the original

    [controls]
    flight = "original"    # the control layer of the fights: "original" or "quick"
    mouse_speed = 1.0      # 0.25 to 4: the mouse under "quick"
    airplane = false       # up and down steering turned round (Alt-A in a fight)

    [mods]
    enabled = ["my-mod"]   # only these mods (without the line: every one found)

    [bindings]             # overrides; unlisted actions keep their defaults
    "flight.fire" = ["key:f", "pad:south"]

The values shown are the defaults; a file need only hold what differs. `tick_rate`, `mt32_roms` and `[mods]` can
only be set in the file. When the program changes a setting it rewrites that line alone (the file is made if there is none). A
settings file of your own that does not parse is passed over with a warning and left as it is; one named with
`--settings` that does not parse stops the program.

## MT-32 sound

The games also came with music and effects for the Roland MT-32. To hear them you need the control ROM and PCM ROM
of an MT-32 or CM-32L, which are not part of this program; the
[mt32-pi project's notes](https://github.com/dwhinham/mt32-pi/wiki/MT-32-synthesis) describe them. Put them in a
folder and choose "Device: Roland MT-32" under Settings, Sound (or `device = "mt32"` in the file). The program
looks, in this order, in:

1. the folder named by `mt32_roms` (`~/` stands for your home folder);
2. `mt32-roms` in the program's data folder (`~/.local/share/starspeed/mt32-roms`);
3. the game's directory.

It looks there and in the folders just inside, and recognises ROMs by their contents, whatever their names; dumps
split into halves work too. With several sets, it prefers a first-generation MT-32 (version 1.x), then a later one,
then a CM-32L. The game's own directory must hold `RSOUND.LT`.

A pack's music can use the MT-32 too: a cue of its `cues.json` may name a MIDI file in an `mt32` source, which plays
note for note on the emulated MT-32 when you have chosen it here (see
[sounds by name](modding/experimental/sound.md#music-on-the-mt-32)); a pack with no such cue does not offer the
device. To hear a MIDI file on the MT-32 without a game, `starspeed-mt32-render` writes it to a WAV file:

    build/linux-debug/tools/starspeed-mt32-render [--roms <folder>] song.mid song.wav [--seconds N] [--rate 44100]

It looks for the ROMs in `--roms`, else in the variable `STARSPEED_MT32_ROMS`, then the first two places above (by
the same code as the game; the game's directory is not one it knows), prints the length, the peak level and the most
partials (of the MT-32's 32) sounding at once, and exits with 2 for a file it cannot read, an output that is the
input file, ROMs it cannot find, or a WAV it cannot write (it is written under another name and renamed when whole,
so a failed write leaves no half a file).

Changing the device during play takes effect at once; the new one is silent until the game next starts a tune or a
sound. When MT-32 sound cannot be had, the settings line says why and AdLib plays instead. A game with MT-32 sound
says so too as it starts; a game with none, such as most packs, plays its own sound and says nothing. The MT-32 is
quieter than the AdLib, as emulated here.

## Saved games

Games are saved and loaded with the original's dialog: Alt-G and Alt-L in the cockpit (not during a battle), the
Pause menu, and the first menu's load line. A loaded game goes on in the cockpit, where it was saved.

A game saved by an earlier version of this program is converted as it is loaded; once saved again, that earlier
version can no longer read it.

Saved games are kept in the save directory. A name is saved in the program's own format (`<name>.json`) unless it
is typed with `.SAV`: then the file is written in the original's format, which the original can load. To go on with
a game saved by the original, copy its `.SAV` file into the save directory, where the load dialog lists it, or start
with `--import-sav FILE`. Both games' formats are read and written, and what a `.SAV` file holds that this program
does not use is kept and written out again. A saved game belongs to the game it was made with; in the program's
own format it also needs the same program files.
