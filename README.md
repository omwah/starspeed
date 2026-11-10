# starspeed

A modern C++23 recreation of *Lightspeed* (1990) and *Hyperspeed* (1991) that
reads the original game files and can be extended through mods. You need your
own copy of the games; none of their data is included here.

Status: M1 (foundations) done: core types, extension framework, virtual file
system, ECS simulation loop, input, settings and the SDL3 platform layer.
No game content yet. See `docs/architecture.md`.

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
