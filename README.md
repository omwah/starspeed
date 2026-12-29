# starspeed

A C++23 reimplementation of the DOS games *Lightspeed* (1990) and *Hyperspeed* (1991). It reads the data of your own
copy of the games and runs them on a modern machine. None of the games' data is in this repository, and the program
does nothing without it.

starspeed is an independent project. It is not affiliated with, or endorsed by, the games' authors, publisher or
present rights holders; the games and their names belong to their owners.

## Status

Both games can be played from the opening to the ending: the menus, the star chart, journeys, the fights against
every species, conversations, trading, the engine room, mining, the status page, saved games and the ending.

The rules, pictures and sounds are the original's. What the program adds (a settings menu with key rebinding, a
pause menu, a faster optional control layer, a free mouse pointer in the menus and so on) leaves them as they are;
[docs/differences.md](docs/differences.md) lists every addition, whether it is a choice, and what it is set to at
the start.

Only the VGA (256-colour) graphics and the AdLib sound are reproduced, not the originals' CGA, EGA and Tandy modes
or their other sound devices.

## What you need

A copy of the game you want to play, *Lightspeed* or *Hyperspeed*, as its files in a directory:

| Game | Program file | Overlay file |
|---|---|---|
| Lightspeed | `LIGHTSPD.EXE` | `LIGHTSPD.OVL` |
| Hyperspeed | `HYPER.EXE` or `HYPERSPD.EXE` | `HYPERSPD.OVL` |

File names may be in either case. Files the program does not know are refused with a message that says what was
found. See [docs/importing.md](docs/importing.md).

## Build

Needs CMake 3.25 or later, a C++23 compiler, Git and, for the window, sound and input, SDL3 with its development
files. The other libraries (EnTT, toml++, nlohmann/json and, for the tests, GoogleTest) are used if installed and
otherwise downloaded at fixed versions while CMake configures, so the first configuration needs a network
connection.

Shaders: the GPU path's SPIR-V is committed, so a build needs no shader compiler. Only changing the shaders
(`engine/platform/shaders/`) does: install glslang and the SPIRV tools (on Ubuntu `glslang-tools` and `spirv-tools`) and
run `tools/shaders/compile_shaders.sh`, which compiles every shader there with glslang (16.2.0 or 16.4.0, which write the same) and checks the result with `spirv-val`.

Sound for the Roland MT-32 is built on libmt32emu, from the [Munt](https://github.com/munt/munt) project: an
installed copy (2.6 or later) is used, else a pinned release is downloaded and built, and if neither works the
configuration warns and carries on without it. `-DSTARSPEED_MT32=OFF` leaves it out; `=ON` makes its absence an
error. Playing it needs ROMs of your own as well (see [MT-32 sound](#mt-32-sound)).

    git clone <this repository>
    cd starspeed
    cmake --preset linux-debug
    cmake --build --preset linux-debug
    ctest --preset linux-debug

That is the debug build. Where Ninja is installed (`apt install ninja-build`), the `ninja-debug` and `ninja-release`
presets (same commands, `build/ninja-debug/` and `build/ninja-release/`) build faster, mostly after a change. A build
directory keeps the generator it was configured with, so the `linux-*` presets go on working in their old directories.

To only play, without the tests and the inspect and pack tools (which makes a clean build a good deal shorter):

    cmake --preset play
    cmake --build --preset play
    build/play/app/starspeed --data /path/to/your/Hyperspeed

The same without Ninja: `cmake -S . -B build/play -DCMAKE_BUILD_TYPE=Release -DSTARSPEED_BUILD_TESTS=OFF
-DSTARSPEED_BUILD_TOOLS=OFF`, then `cmake --build build/play --target starspeed_play`.

For an optimized one, to play with:

    cmake --preset linux-release
    cmake --build --preset linux-release
    build/linux-release/app/starspeed --data /path/to/your/Hyperspeed

`ctest --preset linux-release` runs its tests. Without presets, give CMake the build type itself:
`cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build/release`.

A preset builds into `build/<preset>/`. With vcpkg (`VCPKG_ROOT` set) there are the `linux-vcpkg` and `windows`
presets. Without SDL3 everything still builds, but the launcher can only draw a screen to a file (`--keys` and
`--shot`, below).

On Windows, with Visual Studio 2022 and vcpkg (which also fetches SDL3), an optimized build is:

    cmake --preset windows
    cmake --build --preset windows-release
    build\windows\app\Release\starspeed.exe --data C:\path\to\your\Hyperspeed

`ctest --preset windows-release` runs its tests. The debug build is the `windows-debug` build and test presets.

The program is developed and played on Linux; the Windows build is not tested regularly.

Before a change is pushed, `tools/check.sh` builds with GCC and with Clang (each that is installed), fails on any
compiler warning in the project's own code that its builds give, runs the tests, compiles the shaders again, checks a
few rules of the source tree (`tools/lint.sh`) and reports changed lines that `clang-format` would lay out differently.
Its last line says whether all passed and what was not checked. There are two ways to run it:

- `tools/check.sh`, for every day: the tests run with one compiler (GCC where it is installed), without the long ones
  marked overnight, and with short random walks of the original games.
- `tools/check.sh --all`: every test, with both compilers.

The tests marked overnight are those named in `tests/overnight_tests.txt`, one a line. Add a test's name there to leave
it out of the everyday check, or take it out to have it run every time; nothing is built again for it. In a build of
your own, `ctest -LE overnight` leaves them out and `ctest -L overnight` runs them alone.

Tests that need a game run when `STARSPEED_DATA` names the installations (separated by `:`).

The check's builds are configured with `-DSTARSPEED_WERROR=ON`, which makes a warning in the program's own code an error
(`-Werror`, GCC and Clang); the vendored libraries and those built from their own source are not affected. The option is
off by default, so a build of your own, and a Release build above all, is never stopped by a warning: a newer compiler
may add some, and the check builds no Release configuration. They are configured with `-DSTARSPEED_FAST_CHECKS=ON` too,
which optimises the program and the libraries built with it (`-O2`) in a Debug build, with every assert kept, and leaves
the tests' own code as it is: the tests run several times as fast. Turn both on in your own Debug build to see a warning
as the check will.

## A folder to give to others

A build of the programs a pack maker needs, with the example packs, the documentation and the licences, is put in one
folder that runs from wherever it is copied:

    cmake --preset linux-release
    cmake --build --preset linux-release --target starspeed_release
    cmake --install build/linux-release --component starspeed --prefix out/starspeed

On Windows:

    cmake --preset windows
    cmake --build --preset windows-release --target starspeed_release
    cmake --install build/windows --config Release --component starspeed --prefix out\starspeed

It holds `starspeed`, `starspeed-studio`, `starspeed-pack`, `starspeed-import` and `starspeed-mt32-render`,
`lang/` (the programs' [words](docs/modding/words.md)), `studio-data/` (the studio's fonts and words),
`packs/examples/`, `docs/` and `licences/`. On Windows the libraries
found by vcpkg, SDL3 among them, are copied beside the programs; the Visual C++ runtime is not. On Linux the libraries
installed on the system (SDL3, and libmt32emu where the build used an installed one) are not copied: the machine the
folder is copied to needs them.

[starspeed-studio's guide](docs/modding/experimental/studio-guide.md) begins from that folder.

## Play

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
| `STARSPEED_GPU_MODELS=1` | (an environment variable) an original game's models drawn by the GPU, sharper, under the cockpit: Settings, Display, GPU-drawn models, or `[video] gpu_models` in the settings file, which this overrides (`0`, `false`, `no` and `off` turn it off). It needs a window and a GPU, and is not had with `--renderer=software` nor `--record`; it brings the GPU executor with it. From the settings the models are drawn as finely as the window shows them (2 to 8 pixels a unit); `1` asks for 4 and a number from 2 to 16 for that many. See [controls](docs/controls.md#the-original-games-models-drawn-by-the-gpu) |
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
| `--language CODE` | the language of the program's own words, from the files of [words](docs/modding/words.md) beside it; also `STARSPEED_LANGUAGE` |
| `--ending` | show the ending of a new game |
| `--keys CODES --shot FILE.png` | no window: feed the keys (comma-separated codes such as `key:return`), one a tick, and write the last screen as a PNG (for more than one screen, use `--replay`); the opening is left out unless `--intro` is given, and no settings are written |
| `--walk` | no window: start a new game, make every screen the game can be asked for (the chart, each system's page, each species' trade page and conversation, the ending), print a line for each and exit 1 if any cannot be made; see [testing](docs/modding/experimental/testing.md#walking-every-screen) |
| `--seed N` | start the random stream at N (by the clock without it) |
| `--record FILE` | write the run's input down when the window closes (`--mark-every N` adds a mark every N ticks); see [testing](docs/modding/experimental/testing.md) |
| `--replay FILE` | no window: play a recorded input; `--hashes FILE` writes the state's hash at each mark, `--picture-hashes FILE` the hash of the picture at each mark, `--shot FILE.png` the last picture |
| `--allow-files FILE`, `--trace-files FILE` | limit a run to the files `FILE` lists (any other fails it, status 3), and write down every file it asked for |
| `--controls` (alone) | print the actions and their default keys as Markdown |
| `--benchmark` | no window unless `--benchmark-window` asks for one: measure how fast the machine draws and runs a pack game, by the standard set (`packs/benchmark/standard-1`) or `--data`'s own sequences; see [benchmarks](docs/modding/experimental/benchmarks.md) |

### Controls

The keys are the original's, so the games' manuals apply. In the cockpit: the arrow keys steer (with Shift, roll),
`+`, `=` and `-` are the throttle, Return fires, Space changes the view, `T` picks a target, `K`, `G` and `F`
launch a kamikaze, a guided missile and a fighter, `N` is the star chart, `S` the spindrive, `E` the engine room,
`C` the status page and `P` the probe. Alt-G saves and Alt-L loads, and in a game whose ships hold their attitude (The Long Ebb) Alt-H switches the tug's hold on and off. The mouse and a gamepad steer as well.

Not the original's: Escape pauses (Shift with Escape is still the escape pod), and leaving the program is asked
about first.

Every action, its default keys and buttons and the two control layers are in [docs/controls.md](docs/controls.md).

### Settings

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

### MT-32 sound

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
[sounds by name](docs/modding/experimental/sound.md#music-on-the-mt-32)); a pack with no such cue does not offer the
device. To hear a MIDI file on the MT-32 without a game, `starspeed-mt32-render` writes it to a WAV file:

    build/linux-debug/tools/starspeed-mt32-render [--roms <folder>] song.mid song.wav [--seconds N] [--rate 44100]

It looks for the ROMs in `--roms`, else in the variable `STARSPEED_MT32_ROMS`, then the first two places above (by
the same code as the game; the game's directory is not one it knows), prints the length, the peak level and the most
partials (of the MT-32's 32) sounding at once, and exits with 2 for a file it cannot read, an output that is the
input file, ROMs it cannot find, or a WAV it cannot write (it is written under another name and renamed when whole,
so a failed write leaves no half a file).

Changing the device during play takes effect at once; the new one is silent until the game next starts a tune or a
sound. When MT-32 sound cannot be had, the settings line says why and AdLib plays instead. The MT-32 is quieter than
the AdLib, as emulated here.

### Saved games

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

## Mods

Files in a mod's directory are layered over the game's, so a mod can replace a picture, a model, a conversation, the
ships' statistics or the description of the sound driver. A mod can also hold a script in Lua that changes the game's
rules, flies a species' ships or shows pages of its own. See [docs/modding/README.md](docs/modding/README.md). To make a whole game as a pack of files, start with
the [pack quickstart](docs/modding/experimental/pack-quickstart.md). Three example packs are in `packs/examples`:
[small-trade](packs/examples/small-trade/README.md) (trade and talks), [small-flight](packs/examples/small-flight/README.md)
(flight and fights) and [small-rooms](packs/examples/small-rooms/README.md) (sprites and rooms the player points into).
`starspeed-import` converts your copy of a game into a pack of PNG, OBJ, TOML, WAV and MIDI files to start from, and
`starspeed-inspect` looks inside the program files:

    build/linux-debug/tools/starspeed-import /path/to/your/Lightspeed my-pack
    build/linux-debug/tools/starspeed-inspect /path/to/your/Lightspeed summary

The pack is made from the game's own material: it is yours to use, not to pass on.

## Tests

    ctest --preset linux-debug

The unit tests need no game files. They are built as one program for each layer of the libraries, each linking only
what its layer may (`starspeed_core_tests`, `starspeed_dos16_tests` for the original games' side, `starspeed_wide_tests`
for the wide side), and `starspeed_unit_tests` for those that need both sides or the built-in modules; a test has the
same name whichever program holds it, and carries its program's layer as a label (`ctest -L dos16` runs the original
games' side's tests, with those that read their files; `ctest -L wide` the wide side's and the packs'; `both` those of
`starspeed_unit_tests`). The tests that read a game run only when `STARSPEED_DATA` names one or more game
directories (separated by `:`, or `;` on Windows), and are skipped otherwise:

    STARSPEED_DATA=/path/to/your/Lightspeed:/path/to/your/Hyperspeed ctest --preset linux-debug

With `STARSPEED_REQUIRE_DATA=1` as well, a test that finds no game it needs fails instead of being skipped.

The test of the MT-32 synthesiser, the test that renders a scale with `starspeed-mt32-render` and the one that
plays a looping pack tune on the real synthesiser, also need
`STARSPEED_MT32_ROMS` to name a directory with the ROMs of an MT-32 or CM-32L, which are not part of this program;
they are skipped without it.

## Documentation

| | |
|---|---|
| [docs/differences.md](docs/differences.md) | how the program differs from the original games |
| [docs/controls.md](docs/controls.md) | actions, keys, the mouse, gamepads, the control layers |
| [docs/importing.md](docs/importing.md) | supported games, import manifests, the content pack |
| [docs/modding/README.md](docs/modding/README.md) | mods: data and Lua |
| [docs/modding/words.md](docs/modding/words.md) | the files of the programs' own words: changing them, and other languages |
| [docs/modding/experimental/studio-guide.md](docs/modding/experimental/studio-guide.md) | starspeed-studio, the editor of packs: a first scene and encounter |
| [docs/modding/experimental/benchmarks.md](docs/modding/experimental/benchmarks.md) | the benchmark: how to run it and how a pack gives sequences |
| [docs/architecture.md](docs/architecture.md) | how the source is laid out |
| [docs/formats/original-formats.md](docs/formats/original-formats.md) | the original games' file formats |
| [docs/subsystems/](docs/subsystems) | flight, combat, 3D, conversations, trade, survey and mining |

## Licence

[docs/credits.md](docs/credits.md) names the outside art, sound, fonts and code used, and who made each.

The source of starspeed is under the MIT licence (see [LICENSE](LICENSE)). The OPL2 emulation in
`third_party/ymfm` is ymfm by Aaron Giles, under the BSD 3-Clause licence (see `third_party/ymfm/LICENSE`).
Lua, in `third_party/lua`, is by Lua.org, PUC-Rio, under the MIT licence (see `third_party/lua/LICENSE`). The
reader of Aseprite files, `third_party/cute_aseprite`, is cute_aseprite.h by Randy Gaul, under the zlib licence or
in the public domain, as one chooses (see `third_party/cute_aseprite/LICENSE`). Dear
ImGui, in `third_party/imgui`, which the window of starspeed-studio is made with, is by Omar Cornut, under the MIT
licence (see `third_party/imgui/LICENSE.txt`). The
window's fonts, in `app/studio/fonts`, are Noto Sans, under the SIL Open Font License 1.1, and DejaVu Sans Mono,
under the Bitstream Vera licence with DejaVu's changes in the public domain (the licence files are beside them). The
pictures of the pages a pack gets by default, in `games/common/art`, are under CC0 (see `games/common/art/LICENSE`). The
libraries the build finds or downloads (EnTT, toml++, nlohmann/json, GoogleTest, SDL3) have their own licences.
libmt32emu, when the build has it, is under the GNU Lesser General Public License 2.1 or later and is linked as a
shared library; a copy of the program passed on with it must come with that licence and say where its source is.

The licence covers this program only. The games' data is not part of it and is not distributed with it.
