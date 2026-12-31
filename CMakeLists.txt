cmake_minimum_required(VERSION 3.25)
project(starspeed VERSION 3.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(STARSPEED_BUILD_TESTS "Build the unit tests" ON)
option(STARSPEED_BUILD_TOOLS "Build the inspect and pack tools with the default target" ON)

if(MSVC)
  # (/MP: the files of one project are compiled at once, not one after another.)
  # (/bigobj: a large test file has more sections than a plain object file holds.)
  add_compile_options(/W4 /permissive- /MP /bigobj)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Link-time optimisation in the Release configuration, where the toolchain can link with it (a
# build for the tests, which is a Debug one, is left as it is). It is off unless asked for with
# STARSPEED_LTO=ON: measured, it shortens a frame's drawing by about a percent, and the checks
# build no Release configuration, so what it links is not tested.
option(STARSPEED_LTO "Link-time optimisation in Release builds where the toolchain supports it" OFF)
if(STARSPEED_LTO AND NOT MSVC)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT starspeed_ipo_ok OUTPUT starspeed_ipo_why LANGUAGES CXX)
  if(starspeed_ipo_ok)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  else()
    message(STATUS "No link-time optimisation: ${starspeed_ipo_why}")
  endif()
endif()

# The program optimised in a Debug build, its tests not: STARSPEED_FAST_CHECKS=ON compiles the program, the vendored
# libraries and those built from their own source with -O2, and tests/ (with the games' own tests) without. NDEBUG is
# not defined, so every assert stays, and the standard library's own checks, which GCC's turns off where it is optimised,
# are kept on. tools/check.sh builds so: its tests spend their time in the program. GCC and Clang only.
option(STARSPEED_FAST_CHECKS "Optimise the program but not its tests, and keep the asserts (GCC and Clang)" OFF)
set(starspeed_library_options "") # (for a library that is built without the project's own options: cmake/mt32.cmake)
if(STARSPEED_FAST_CHECKS)
  if(MSVC)
    message(WARNING "STARSPEED_FAST_CHECKS is for GCC and Clang; it is not applied with MSVC")
  else()
    set(starspeed_library_options -O2 -D_GLIBCXX_ASSERTIONS)
    add_compile_options(${starspeed_library_options})
    # In a loop over a part of a value made there, for (x : made().part()), C++23 keeps the value until the loop ends:
    # GCC does from release 15. A compiler before that does not, and the loop reads freed memory. The checks follow the
    # earlier rule, so that the tests meet such a loop with a newer GCC too (tools/lint_loops.py finds most).
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-fno-range-for-ext-temps starspeed_has_no_range_for_ext_temps)
    if(starspeed_has_no_range_for_ext_temps)
      add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-range-for-ext-temps>)
    endif()
  endif()
endif()

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(deps)
include(mt32)
include(runtime_dlls)
include(words)

add_subdirectory(third_party)

# Float arithmetic is never fused into multiply-adds: the mesh painter's pixels (its edge tests and
# depths are doubles) must come out the same on a machine that has the instruction and on one that
# does not. (Both GCC and Clang fuse an a*b+c in C++ when the target has the instruction, as with
# -march=haswell or on AArch64; on a plain x86-64 build there is none, and nothing changes.) Set
# after the libraries are found, for the program's own directories (the MT-32 library, built
# from its own source, is compiled without it).
if(NOT MSVC)
  add_compile_options(-ffp-contract=off)
endif()

# A compiler warning in the program's own code stops the build (-Werror) where STARSPEED_WERROR is ON. tools/check.sh
# turns it on in its Debug builds with GCC and Clang; it is off by default, so that a build of one's own, and a Release
# build above all, is never stopped by a warning a newer compiler adds. Set here, after the libraries are found and the
# vendored ones added, so that it reaches the program's directories alone, as -ffp-contract=off does. GCC and Clang only.
option(STARSPEED_WERROR "Treat compiler warnings in the program's own code as errors (GCC and Clang)" OFF)
if(STARSPEED_WERROR)
  if(MSVC)
    message(WARNING "STARSPEED_WERROR is for GCC and Clang; it is not applied with MSVC")
  else()
    add_compile_options(-Werror)
  endif()
endif()

add_subdirectory(engine)
add_subdirectory(games)
add_subdirectory(app)

if(STARSPEED_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
add_subdirectory(tools)
# (The unit tests of each side link only that side and the core: checked once the tools' libraries are made.)
starspeed_check_layered_programs()
include(release)

# Just the game and the importer it needs: `cmake --build <dir> --target starspeed_play`.
# (Without SDL3 the game is still built, and runs headless.)
add_custom_target(starspeed_play)
foreach(play_target starspeed starspeed-import)
  if(TARGET ${play_target})
    add_dependencies(starspeed_play ${play_target})
  endif()
endforeach()
