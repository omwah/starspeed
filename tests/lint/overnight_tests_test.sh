#!/bin/bash
# Every name in tests/overnight_tests.txt is a test's, and is there once: a test renamed or deleted, or a name mistyped,
# would otherwise be marked no more without a word. Names are looked for in the sources, so that a test this build
# leaves out (one that needs Lua or a GPU) counts.
# Usage: overnight_tests_test.sh <the source tree>
cd "$1" || exit 2
list=tests/overnight_tests.txt
status=0
names=$(grep -v '^#' "$list" | grep .)
twice=$(sort <<< "$names" | uniq -d)
[ -z "$twice" ] || { echo "$list names a test twice: $twice"; status=1; }
tests=$({
    # (A name may stand on the line after its TEST(.)
    find tests games -name '*_test.cpp' -exec cat {} + | tr '\n' ' ' |
        grep -oE '\bTEST(_F)?\( *[A-Za-z0-9_]+, *[A-Za-z0-9_]+ *\)' | sed -E 's/^TEST(_F)?\( *//; s/, */./; s/ *\)$//'
    grep -oE 'add_test\(NAME [^ ]+' tests/CMakeLists.txt | cut -d' ' -f2
} | sort -u)
while read -r name; do
    grep -qxF -- "$name" <<< "$tests" || { echo "$list names '$name', which is no test"; status=1; }
done <<< "$names"
[ $status = 0 ] && echo "$(wc -l <<< "$names") overnight tests"
exit $status
