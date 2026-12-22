#!/bin/bash
# The shared code names none of the original games' species: what the originals' species do lives in the originals'
# own modules (games/originals, games/lightspeed, games/hyperspeed) and in their data.
#   usage: tools/lint_species.sh [root]     root: the tree to check (default: the one this script is in)
# The names are in tools/lint/original_species_names.txt; a file that must keep a name is in
# tools/lint/original_species_allowed.txt, one path a line with the reason in a comment after it.
# Exit status 1 on a hit.
#   tools/lint_species.sh --paths   prints the directories it reads, one a line (tools/lint.sh checks that every
#                                     directory of the layered code is among them)
paths=(games/common games/dos16 games/wide engine app)
if [ "${1:-}" = --paths ]; then
    printf '%s\n' "${paths[@]}"
    exit 0
fi
here="$(cd "$(dirname "$0")" && pwd)"
root="${1:-$here/..}"
names="$here/lint/original_species_names.txt"
allowed="$here/lint/original_species_allowed.txt"

pattern=$(perl -ne 'chomp; next if /^\s*(#|$)/;
                    if (s/^=//) { push @w, "(?<![A-Za-z])$_(?:s|es)?(?![A-Za-z])" } else { push @w, "(?<![A-Za-z])$_" }
                    END { print join("|", @w) }' "$names")
skip=$(perl -ne 's/\s*#.*//; next if /^\s*$/; chomp; print "$_\n"' "$allowed")

cd "$root" || exit 2
hits=""
while IFS= read -r -d '' file; do
    [ -f "$file" ] || continue
    if printf '%s\n' "$skip" | grep -qxF -- "$file"; then
        continue
    fi
    found=$(grep -nIiP -- "$pattern" "$file" | sed "s|^|$file:|")
    [ -n "$found" ] && hits="$hits$found"$'\n'
done < <(git ls-files -z -- "${paths[@]}")
if [ -n "$hits" ]; then
    echo "lint: shared code names a species of an original game (move it to games/originals, or list the file in tools/lint/original_species_allowed.txt with a reason):"
    printf '%s' "$hits"
    exit 1
fi
exit 0
