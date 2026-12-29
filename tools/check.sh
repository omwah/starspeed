#!/bin/bash
# What is checked before a change is pushed: a build with GCC and with Clang, with no compiler warning in the project's
# own code, the tests, the lints, the shaders' header against the shaders, and the format of the changed lines.
#   tools/check.sh [--all] [<commit to compare the format against>]      (default: the branch's upstream)
# Two ways to run it, which differ in the tests alone:
#   tools/check.sh          every day: the tests with one compiler (GCC where it is installed), without those marked
#                           overnight, and with short random walks of the original games (STARSPEED_WALKS=1).
#   tools/check.sh --all    every test, with both compilers.
# The tests marked overnight are those named in tests/overnight_tests.txt: put a test's name in or take it out there
# (they carry the ctest label "overnight": `ctest --test-dir build/check-gcc -L overnight` runs them alone).
# The builds are Debug ones with STARSPEED_WERROR=ON: a warning in the program's own code stops the build as an error
# (-Werror), in either compiler; and with STARSPEED_FAST_CHECKS=ON: the program and the libraries built with it are
# optimised (-O2) with their asserts kept, the tests are not. A compiler that is not installed is not built with, and
# says so; the check fails where neither is. No Release configuration is built.
# Tests that need a game run when STARSPEED_DATA names it. The format check only reports, unless
# STARSPEED_FORMAT_STRICT=1. CHECK_JOBS sets the number of parallel jobs. STARSPEED_REQUIRE_GPU=0 lets the GPU
# tests skip where there is no device. The last line says whether all passed, and what was not checked.
all=0 base=
for argument in "$@"; do
    case $argument in
        --all) all=1 ;;
        -*)
            echo "tools/check.sh does not know '$argument': it takes --all (every test, with both compilers) and a" \
                "commit to compare the format against, for example: tools/check.sh --all origin/main" >&2
            exit 2
            ;;
        *) base=$argument ;;
    esac
done
cd "$(dirname "$0")/.." || exit 2
jobs=${CHECK_JOBS:-$(nproc)}
# Where ccache is installed, what one build directory compiled is reused by the next, in another work tree too:
# paths under this tree are hashed as relative ones, and the directory is left out of the hash (a debug path in a
# reused object may then name the tree that compiled it first).
launcher=()
if command -v ccache > /dev/null; then
    export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$PWD} CCACHE_NOHASHDIR=1 CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-20G}
    launcher=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}
# (The GPU tests choose their own video driver, and lavapipe where it is installed; here a machine
# without a GPU device fails them rather than skipping them.)
export STARSPEED_REQUIRE_GPU=${STARSPEED_REQUIRE_GPU:-1}
status=0
unchecked=() # (what the last line says was not checked)
chosen=()
if [ $all = 0 ]; then
    chosen=(-LE '^overnight$')
    export STARSPEED_WALKS=${STARSPEED_WALKS:-1}
fi

echo "== lints"
tools/lint.sh || status=1

echo "== shaders"
# (The committed header against the shaders compiled again; where glslang is not installed, or is a release that is
# not known to write the same header, it is not checked (77), and the last line says so.)
tools/shaders/compile_shaders.sh --check
case $? in
    0) ;;
    77) unchecked+=("THE SHADERS WERE NOT CHECKED (see == shaders)") ;;
    *) status=1 ;;
esac

echo "== format of the changed lines"
base=${base:-$(git rev-parse --verify -q '@{upstream}' || echo HEAD)}
# (C++ only: the data files keep their own layout.)
changes=$(git clang-format --extensions c,cc,cpp,h,hpp --diff "$base" -- . ':!third_party' 2>&1)
case $changes in
    "" | "no modified files to format" | "clang-format did not modify any files") echo "as configured" ;;
    "diff "*)
        echo "$(grep -c '^+[^+]' <<< "$changes") lines would be formatted differently (git clang-format --extensions cpp,h --diff $base)"
        [ "${STARSPEED_FORMAT_STRICT:-0}" = 1 ] && status=1
        ;;
    *)
        echo "the format check could not be run: $changes"
        status=1
        ;;
esac

compilers=0
tested=
mkdir -p build
for compiler in "gcc g++" "clang clang++"; do
    read -r cc cxx <<< "$compiler"
    dir=build/check-$cc
    echo "== $cc: build"
    if ! command -v "$cxx" > /dev/null; then
        echo "$cxx is not installed: not built with it"
        unchecked+=("NOT BUILT WITH $cxx, which is not installed")
        continue
    fi
    compilers=$((compilers + 1))
    generator=()
    # Ninja where it is installed, but never switch a directory that is already configured.
    [ -f "$dir/CMakeCache.txt" ] || ! command -v ninja > /dev/null || generator=(-G Ninja)
    built=1
    # The build goes on past a file that fails, so that every warning made an error is seen in one run.
    { cmake -S . -B "$dir" "${generator[@]}" "${launcher[@]}" -DCMAKE_BUILD_TYPE=Debug -DSTARSPEED_WERROR=ON -DSTARSPEED_FAST_CHECKS=ON \
          -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" &&
      if grep -q '^CMAKE_GENERATOR:INTERNAL=Ninja$' "$dir/CMakeCache.txt"; then
          cmake --build "$dir" -j"$jobs" -- -k 0
      else
          cmake --build "$dir" -j"$jobs" -- -k
      fi; } > "$dir.log" 2>&1 || built=0
    # A warning in the project's own code is an error there (STARSPEED_WERROR), which fails the build and the check.
    # The warnings the build still prints as warnings (the linker's, or those of a directory the option does not reach)
    # fail the check too, unless they are the vendored libraries', a library's built from its own source (third_party,
    # _deps) or the system headers'. Only what this build compiled is seen, so the files that warned are touched: the
    # next run compiles them again and cannot pass until they are clean.
    warnings=$(grep -E '(^|: )warning: |\[-Werror[,=]' "$dir.log" | grep -vE '(^|/)(third_party|_deps)/|^/usr/' | sort -u)
    if [ -n "$warnings" ]; then
        echo "$(wc -l <<< "$warnings") compiler warnings in the project's own code ($dir.log):"
        head -n 20 <<< "$warnings"
        status=1
        cut -d: -f1 <<< "$warnings" | sort -u | while read -r warned; do
            [ -f "$warned" ] && touch "$warned"
            [ -f "$dir/$warned" ] && touch "$dir/$warned"
        done
    fi
    if [ $built = 0 ]; then
        grep -m10 -E 'error' "$dir.log"
        echo "the build failed: $dir.log"
        status=1
        continue
    fi
    # (What the configuration left out, as it says itself: its tests are then not there to fail.)
    left_out=$(grep -oE 'SDL.*launcher are not built|STARSPEED_GPU is OFF: no GPU path|Building without MT-32 sound' \
        "$dir.log" | sort -u | paste -sd, -)
    [ -z "$left_out" ] || unchecked+=("LEFT OUT OF THE BUILD with $cc: $left_out")
    if [ $all = 0 ] && [ -n "$tested" ]; then
        echo "== $cc: tests not run ($tested's were; tools/check.sh --all runs both)"
        continue
    fi
    tested=$cc
    echo "== $cc: tests"
    # (No test found at all is a failure too; ctest alone takes it for a success.)
    ctest --test-dir "$dir" -j"$jobs" "${chosen[@]}" --no-tests=error --output-on-failure < /dev/null \
        > "$dir-tests.log" 2>&1 || {
        status=1
        echo "tests failed: $dir-tests.log"
    }
    grep -E 'tests passed|tests failed|\*\*\*Failed' "$dir-tests.log"
    # (A test that skips itself, for want of a game or of a device, counts as passed with ctest.)
    skipped=$(grep -c '\*\*\*Skipped' "$dir-tests.log")
    [ "$skipped" = 0 ] || unchecked+=("$skipped tests skipped themselves with $cc (***Skipped in $dir-tests.log)")
done
if [ $compilers = 0 ]; then
    echo "neither g++ nor clang++ is installed: nothing was built"
    status=1
fi
[ -n "${STARSPEED_DATA:-}" ] || unchecked+=("THE ORIGINAL GAMES WERE NOT TESTED (STARSPEED_DATA names none)")
[ $all = 1 ] || unchecked+=("the overnight tests were left out: tools/check.sh --all runs them")
notes=
[ ${#unchecked[@]} = 0 ] || notes=$(printf '; %s' "${unchecked[@]}")
[ $status = 0 ] && echo "== all passed$notes" || echo "== FAILED$notes"
exit $status
