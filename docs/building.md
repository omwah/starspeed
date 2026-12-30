# Building, checking and testing

## What a build needs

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
error. Playing it needs ROMs of your own as well (see [MT-32 sound](playing.md#mt-32-sound)).

## Build presets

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

## The check before a push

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

The check also expects `clang-format` (with `git clang-format`) and a GPU device; `STARSPEED_REQUIRE_GPU=0` lets the GPU
tests skip.

## Benchmarks

    build/linux-release/app/starspeed --benchmark                      # the full set, with scores
    build/linux-release/app/starspeed --benchmark --benchmark-quick    # a short trial that everything runs; no score
    build/linux-release/app/starspeed --benchmark --benchmark-window   # the full set, then again in a window:
                                                                       # the figures that compare software and GPU

The standard set is still experimental; results compare only with matching content, profiles and settings. See the
[benchmark reference](modding/experimental/benchmarks.md).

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
`lang/` (the programs' [words](modding/words.md)), `studio-data/` (the studio's fonts and words),
`packs/examples/`, `docs/` and `licences/`. On Windows the libraries
found by vcpkg, SDL3 among them, are copied beside the programs; the Visual C++ runtime is not. On Linux the libraries
installed on the system (SDL3, and libmt32emu where the build used an installed one) are not copied: the machine the
folder is copied to needs them.

[starspeed-studio's guide](modding/experimental/studio-guide.md) begins from that folder.

The Long Ebb (`games/long_ebb`) is not copied into the folder; it is in the source tree only.
