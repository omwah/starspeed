# starspeed

A modern C++23 recreation of *Lightspeed* (1990) and *Hyperspeed* (1991) that
reads the original game files and can be extended through mods. You need your
own copy of the games; none of their data is included here.

Status: both games can be played through, from the opening to the ending, with
the original's menus, star chart, journeys, fights against every race,
conversations, trading, the engine room, mining, the status page and saved
games. The rules, pictures and sounds are the original's and are checked against
it. After the ending the game goes back to its first menu. Only the VGA
(256-colour) graphics and the AdLib sound are reproduced: the originals' CGA,
EGA and Tandy modes and their other sound cards are not. See
`docs/architecture.md`.

## Build

Needs CMake 3.25+ and a C++23 compiler (GCC 13+, Clang 17+, MSVC 2022).
Dependencies (EnTT, toml++, nlohmann/json, GoogleTest) are found with
`find_package` (for example from vcpkg) or otherwise downloaded at pinned
versions. SDL3 must be installed for the window, sound, mouse and gamepads;
without it everything else still builds, and the launcher can only run headless
(`--keys`/`--shot`, below).

    cmake --preset linux-debug
    cmake --build --preset linux-debug
    ctest --preset linux-debug

With vcpkg (`VCPKG_ROOT` set) use the `linux-vcpkg` or `windows-msvc` presets.
A preset builds into `build/<preset>/`.

Tests that need game files run only when `STARSPEED_DATA` points at them
(one or more game directories, separated by `:`).

## Using your game files

Point the launcher at one game directory: a supported release of Lightspeed or
Hyperspeed (see `docs/importing.md`), recognised by its program files.

    export STARSPEED_DATA=/path/to/your/Lightspeed    # several: dir1:dir2

    build/linux-debug/tools/starspeed-import $STARSPEED_DATA my-pack   # convert to PNG/TOML
    build/linux-debug/tools/starspeed-inspect $STARSPEED_DATA summary  # look inside

See `docs/importing.md` and `docs/formats/original-formats.md`.

## Playing

    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed

| Option | What it does |
|---|---|
| `--data DIR` | the game directory (required); which game it is comes from its files |
| `--save-dir DIR` | where games are saved (default `$XDG_DATA_HOME/starspeed`, else `~/.local/share/starspeed`, else `%APPDATA%\starspeed`) |
| `--settings FILE` | a TOML settings file (below); without it `starspeed/settings.toml` in your configuration folder (`~/.config`), if there is one |
| `--scale N` | the window's size as a multiple of 320x200 (overrides the settings) |
| `--mods DIR` | the directory of data mods (default `./mods` if there is one; see `docs/modding/README.md`) |
| `--flight-controls NAME` | the control layer of the fights, `original` or `quick` (overrides the settings) |
| `--no-intro`, `--intro` | leave out the logos and the opening movie; or show them in a headless run too |
| `--fight RACE[:LEVEL]` | start in a practice fight against race 2 to 18 (2 to 30 in Hyperspeed) at level 0 to 3 |
| `--approach` | with `--fight`: start before anyone has fired |
| `--import-sav FILE` | start from a saved game of the original (`*.SAV`) |
| `--ending` | show the ending of a new game |
| `--keys CODES --shot FILE.png` | no window: feed the keys (comma-separated codes such as `key:return`), one a tick, and write the last screen as a PNG |
| `--controls` (alone) | print the actions and their default keys as Markdown |

The keys, mouse and gamepad controls are in `docs/controls.md`.

### Settings

    [video]
    scale = 3              # window size as a multiple of 320x200
    fullscreen = false
    detail = 3             # graphics detail in a fight (Alt-D): 3 Full; 2 Still Target (the chosen
                           # target is shown still); 1 Simple Ships (and ships in simpler shapes)

    [audio]
    volume = 0.8           # 0.0 .. 1.0
    music = true           # the tunes
    effects = true         # the other sounds
    sound = true           # all sound (Alt-V)

    [simulation]
    tick_rate = 70         # ticks per second; 70 matches the original

    [controls]
    flight = "original"    # the control layer of the fights: "original" or "quick"
    mouse_speed = 1.0      # 0.25 to 4: the mouse under "quick"
    airplane = false       # up and down steering turned round (Alt-A in a fight)

    [mods]
    enabled = ["my-mod"]   # only these data mods (without the line: every one found)

    [bindings]             # overrides; unlisted actions keep their defaults
    "flight.fire" = ["key:f", "pad:south"]

These replace the original's command-line switches and set-up. All but the game's speed and the mods can also be
changed in the game, under "Settings" on the first menu (up and down or the pointer choose; Return or a click, and left and right,
change; Escape or the right button goes back). Its "Keys" pages rebind the actions: choose one and press the key or button, which takes the place of
the action's others of the same kind; one that another action on the same screen has is allowed, and both lines say
so. What Alt-A, Alt-D and Alt-V change is written back
into the file (made if there is none); only the changed lines are rewritten, and a file that does not parse is left
alone.

Escape in a cockpit (without Shift, which is the escape pod's), or a gamepad's Start button, pauses: resume, save,
load, settings, back to the first menu or quit; in a practice fight, resume, leave, settings or quit.

The first menu's "Practice Combat" and "View Ships" ask for a cluster first: the game's own (Hyades and Cerberus,
and in Hyperspeed Sassanid and Ragnarok too), then which of the races living there to fight (more than seven are
shown six at a time, with "More aliens" below), or their ships after the player's own. A practice fight left comes
back to the list of races. "Quit game", the last line, asks before it ends the program.

### Saved games

The games are saved and loaded with the original's file dialog (Alt-G and
Alt-L in the cockpit, and the first menu's load entry); a loaded game goes on in
the cockpit, where it was saved. A name is saved in this
game's own format (`.json`) unless it is typed with `.SAV`: then it is written
in the original's format, which the original can load. Choosing a `.SAV` file
in the save directory loads a saved game of the original. Both games read and
write the original's format; what an imported file held that this game does not
use is kept and written out again.
