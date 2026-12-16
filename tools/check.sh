#!/bin/bash
# What is checked before a change is pushed: a build and the tests with GCC and with Clang, with no compiler warning
# in the project's own code, the lints, the shaders' header against the shaders, and the format of the changed lines.
#   tools/check.sh [<commit to compare the format against>]      (default: the branch's upstream)
# Tests that need a game run when STARSPEED_DATA names it. The format check only reports, unless
# STARSPEED_FORMAT_STRICT=1. CHECK_JOBS sets the number of parallel jobs. STARSPEED_REQUIRE_GPU=0 lets the GPU
# tests skip where there is no device.
cd "$(dirname "$0")/.." || exit 2
jobs=${CHECK_JOBS:-$(nproc)}
export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}
# (The GPU tests choose their own video driver, and lavapipe where it is installed; here a machine
# without a GPU device fails them rather than skipping them.)
export STARSPEED_REQUIRE_GPU=${STARSPEED_REQUIRE_GPU:-1}
status=0

echo "== lints"
tools/lint.sh || status=1

echo "== shaders"
# (The committed header against the shaders compiled again; passes with a note where glslang is not installed.)
tools/shaders/compile_shaders.sh --check || status=1

echo "== format of the changed lines"
base=${1:-$(git rev-parse --verify -q '@{upstream}' || echo HEAD)}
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

for compiler in "gcc g++" "clang clang++"; do
    read -r cc cxx <<< "$compiler"
    dir=build/check-$cc
    echo "== $cc: build"
    generator=()
    # Ninja where it is installed, but never switch a directory that is already configured.
    [ -f "$dir/CMakeCache.txt" ] || ! command -v ninja > /dev/null || generator=(-G Ninja)
    built=1
    { cmake -S . -B "$dir" "${generator[@]}" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" &&
      cmake --build "$dir" -j"$jobs"; } > "$dir.log" 2>&1 || built=0
    # The compiler's warnings in the project's own code fail the check (the build itself does not stop at them): those
    # of the vendored libraries and of a library built from its own source (third_party, _deps) and of the system's
    # headers are not counted. Only what this build compiled is seen, so the files that warned are touched: the next run
    # compiles them again and cannot pass until they are clean. The builds are Debug: a warning that only an optimising
    # build gives (maybe-uninitialized, array-bounds) is not seen.
    warnings=$(grep -E '(^|: )warning: ' "$dir.log" | grep -vE '(^|/)(third_party|_deps)/|^/usr/' | sort -u)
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
    echo "== $cc: tests"
    ctest --test-dir "$dir" -j"$jobs" --output-on-failure < /dev/null > "$dir-tests.log" 2>&1 || {
        status=1
        echo "tests failed: $dir-tests.log"
    }
    grep -E 'tests passed|tests failed|\*\*\*Failed' "$dir-tests.log"
done
[ $status = 0 ] && echo "== all passed" || echo "== FAILED"
exit $status
