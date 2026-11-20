# starspeed

A modern C++23 recreation of *Lightspeed* (1990) and *Hyperspeed* (1991) that
reads the original game files and can be extended through mods. You need your
own copy of the games; none of their data is included here.

Status: M3 (a vertical slice) done: the engine reads the original files, renders with a
renderer verified against the original's graphics driver, runs the original animation
scripts, and plays a thin path through Lightspeed (title menu, star chart, system page,
a sample conversation, trading with the aliens by the original's rules, save and load). Flight,
combat are not written yet. Hyperspeed starts from the original's menu (new cluster, saved game, practice combat). See `docs/architecture.md`.

## Build

Needs CMake 3.25+ and a C++23 compiler (GCC 13+, Clang 17+, MSVC 2022).
Dependencies (EnTT, toml++, GoogleTest) are found with `find_package` (for
example from vcpkg) or otherwise downloaded at pinned versions. SDL3 must be
installed to build the platform layer; without it the rest still builds.

    cmake --preset linux-debug
    cmake --build --preset linux-debug
    ctest --preset linux-debug

With vcpkg (`VCPKG_ROOT` set) use the `linux-vcpkg` or `windows-msvc` presets.

Tests that need game files run only when `STARSPEED_DATA` points at them.

## Using your game files

    export STARSPEED_DATA=/path/to/your/Lightspeed    # several: dir1:dir2

    build/dev/tools/starspeed-import $STARSPEED_DATA my-pack   # convert to PNG/TOML
    build/dev/tools/starspeed-inspect $STARSPEED_DATA summary  # look inside

See `docs/importing.md` and `docs/formats/original-formats.md`.

## Playing the slice

    build/dev/app/starspeed --data $STARSPEED_DATA     # one Lightspeed directory
