# starspeed

A modern C++23 recreation of *Lightspeed* (1990) and *Hyperspeed* (1991) that
reads the original game files and can be extended through mods. You need your
own copy of the games; none of their data is included here.

Status: M2 (formats and import) done: the engine reads the original picture,
animation, font, model, catalog and program files, recognises supported
releases by hash, extracts text and tables from Lightspeed's program file, and
can export a modern content pack. No gameplay yet. See `docs/architecture.md`.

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
