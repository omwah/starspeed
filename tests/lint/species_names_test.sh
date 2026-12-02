#!/bin/bash
# The lint that keeps the original games' species out of the shared code: the real tree passes, and a sample tree with
# a species' name in the shared code fails, with the name in an original game's module passes, and so on.
#   usage: species_names_test.sh <root of the port's tree>
root="$1"
script="$root/tools/lint_species.sh"
[ -x "$script" ] || { echo "no $script"; exit 2; }
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "$tmp"' EXIT

failures=0
expect() { # expect <pass|fail> <what the sample holds>
    local want="$1" what="$2" out
    out=$("$script" "$tmp" 2>&1)
    local got=$?
    if [ "$want" = pass ] && [ "$got" -ne 0 ]; then
        echo "FAIL: $what should pass, and gave: $out"
        failures=$((failures + 1))
    elif [ "$want" = fail ] && [ "$got" -ne 1 ]; then
        echo "FAIL: $what should fail (status $got)"
        failures=$((failures + 1))
    fi
}
sample() { # sample <path> <text>: the one file of the sample tree
    (cd "$tmp" && git rm -rq --cached . >/dev/null 2>&1; rm -rf games engine app; mkdir -p "$(dirname "$1")" &&
         printf '%s\n' "$2" >"$1" && git add -A >/dev/null 2>&1)
}

"$script" "$root" >/dev/null || { echo "FAIL: the real tree names a species in the shared code"; failures=$((failures + 1)); }

(cd "$tmp" && git init -q .) || exit 2

sample games/common/a.cpp 'void f() { run("brood"); }'
expect fail "a species' name in the shared code"
sample games/common/a.cpp 'int brood_stage = 0;'
expect fail "a species' name in an identifier"
sample games/common/a.cpp '// The Broodmasters come back.'
expect fail "a name with another ending, in a comment"
sample games/common/a.cpp '// The Humans come back.'
expect fail "a short name in the plural"
sample games/common/a.cpp '// A fell wind.'
expect pass "a word that only begins like a short name"
sample engine/a.h 'enum { fel_standing };'
expect fail "a short name in the engine"
sample games/common/a.cpp 'int fell = 0; // the jot of it, felt'
expect fail "a short name as a whole word among others"
sample games/common/a.cpp 'int fell = 0; int felt = 1;'
expect pass "words that only start with a short name"
sample games/originals/a.cpp 'void f() { run("brood"); }'
expect pass "a species' name in the originals' module"
sample games/hyperspeed/a.cpp 'void f() { run("fel"); }'
expect pass "a species' name in a game's module"
sample games/common/screens/screens.cpp 'return "HUMAN";'
expect pass "a name in a file the allow-list gives a reason for"
sample games/common/a.cpp 'void f() { run("nothing"); }'
expect pass "a file that names no species"

[ "$failures" -eq 0 ]
