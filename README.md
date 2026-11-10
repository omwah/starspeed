# starspeed

A modern C++23 recreation of *Lightspeed* (1990) and *Hyperspeed* (1991) that
reads the original game files and can be extended through mods. You need your
own copy of the games; none of their data is included here.

Status: early scaffold. See `docs/architecture.md`.

## Build

    cmake --preset linux-vcpkg   # needs VCPKG_ROOT
    cmake --build --preset linux-vcpkg
    ctest --preset linux-vcpkg

Tests that need game files run only when `STARSPEED_DATA` points at them.
