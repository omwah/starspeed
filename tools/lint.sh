#!/bin/bash
# Checks of the source tree that no compiler makes. Exit status 1 on a hit.
#   1. Nothing under games/, engine/ or app/ decides by comparing a game's name.
#   2. The engine includes nothing under games/, and the blocks the hooks are built on do not include them.
#   3. What the games share (games/common, and the engine parts of each side: games/dos16, games/wide), the engine
#      and the launcher name no game (comments may).
#   4. The word for the games' peoples is "species": the earlier word appears only where old saved games are
#      converted and old mods refused, and in the notes on the original's file formats.
#   5. The shared code (games/common, games/dos16, games/wide, engine, app) names no species of the original games
#      (tools/lint_species.sh).
#   6. The wide simulation (games/wide/combat, games/common/combat/fight_world.h, games/common/flight/wide,
#      games/wide/screens/fight_view_wide.*, games/wide/screens/cinematic_camera.*, games/wide/script/lua_wide_fields.*)
#      and a 3D scene's world (games/wide/scene3d: its set file, motions, world, cameras and what it is at each tick) use no
#      floating point, literals included (tools/lint_float_literals.pl).
#   7. The program reads the 2D scenes from scenes/2d/ only: no code names a path directly in scenes/ (the folder
#      judgement, which tells of a file left there, aside).
cd "$(dirname "$0")/.." || exit 2
status=0

# (What differs between the games is in each one's module and data.)
hits=$(git grep -nIE '(==|!=) *"(hyper|light)speed"|starts_with\("(hyper|light)speed|build_id_? *(==|!=) *"' -- \
           games engine app)
if [ -n "$hits" ]; then
    echo "lint: a branch on a game's name:"
    echo "$hits"
    status=1
fi

# (Layers: the engine knows nothing of the games, and what the hooks are built on knows nothing of the hooks.)
hits=$(git grep -nIE '#include *"games/' -- engine)
if [ -n "$hits" ]; then
    echo "lint: the engine includes a game's header:"
    echo "$hits"
    status=1
fi
hits=$(git grep -nIE '#include *"games/common/hooks/' -- engine games/common/combat games/dos16/combat games/dos16/space3d games/wide/combat \
           games/common/trade \
           games/common/survey games/common/world games/common/audio games/common/space3d games/common/flight \
           games/common/controls games/common/ui games/common/dialog games/common/campaign/ending_report.h \
           games/common/campaign/encounters.h games/common/campaign/attacks.h games/common/campaign/rating_weights.h \
           games/common/campaign/travel.h games/common/campaign/travel.cpp \
           games/common/campaign/ending_report.cpp)
if [ -n "$hits" ]; then
    echo "lint: a building block of the hooks includes them:"
    echo "$hits"
    status=1
fi

# (The import's table of builds, and what detects them, are where a build is told by name.)
hits=$(git ls-files -z -- games/common games/dos16 games/wide engine app ':!engine/import/detect.h' ':!engine/import/detect.cpp' \
           ':!engine/import/manifest.cpp' ':!engine/import/CMakeLists.txt' |
           grep -zE '\.(cpp|h|txt|cmake)$' |
           xargs -0 perl -ne 's{//.*}{}; s{#.*}{} if $ARGV =~ /(txt|cmake)$/;
                              print "$ARGV:$.: $_" if /hyper_?speed|light_?speed/i; close ARGV if eof')
if [ -n "$hits" ]; then
    echo "lint: shared code names a game:"
    echo "$hits"
    status=1
fi

old='(?<![A-Za-z])([Rr]aces?|RACES?)(?![A-Za-z])'
hits=$(git grep -nIP "$old" -- . ':!games/common/old_names.h' ':!tests/unit/old_names_test.cpp' \
           ':!tests/unit/lua_mod_test.cpp' ':!tools/lint.sh' \
           ':!docs/formats' ':!docs/modding/README.md' ':!third_party')
# (The modding page names the earlier names in one section of its own.)
page=$(awk '/^## /{skip = ($0 == "## Old names")} !skip' docs/modding/README.md | grep -nP "$old" |
           sed 's|^|docs/modding/README.md (without its section on old names):|')
if [ -n "$hits$page" ]; then
    echo "lint: the earlier word for species:"
    printf '%s\n' "$hits" "$page" | sed '/^$/d'
    status=1
fi

# (The shared code names no species of the original games: what they do is in games/originals and the games' modules.)
if ! hits=$(tools/lint_species.sh .); then
    echo "$hits"
    status=1
fi

# (The wide simulation is whole numbers only, so that it comes out the same on every compiler and machine: no float, no
# double, none of <cmath>'s functions and no floating literal (0.5, 1e3, 2.f, 3.0f; comments and strings are left out).
# The paths may not exist yet; then there is nothing to find.)
wide_paths=(games/wide/combat games/common/combat/fight_world.h games/common/flight/wide
            games/wide/screens/fight_view_wide.h games/wide/screens/fight_view_wide.cpp
            games/wide/screens/cinematic_camera.h games/wide/screens/cinematic_camera.cpp
            games/wide/script/lua_wide_fields.h games/wide/script/lua_wide_fields.cpp
            games/wide/scene3d/scene3d_set.h games/wide/scene3d/scene3d_set.cpp
            games/wide/scene3d/scene3d_track.h games/wide/scene3d/scene3d_track.cpp
            games/wide/scene3d/scene3d_world.h games/wide/scene3d/scene3d_world.cpp
            games/wide/scene3d/scene3d_camera.h games/wide/scene3d/scene3d_camera.cpp
            games/wide/scene3d/scene3d_director.h games/wide/scene3d/scene3d_director.cpp)
hits=$(git grep --untracked -nIE '\b(float|double)\b|<cmath>|<math\.h>|std::(sqrt|sin|cos|tan|atan2?|asin|acos|pow|exp|log|floor|ceil|round|lround|hypot|fabs|fmod)\b' -- \
           "${wide_paths[@]}")
literals=$(git ls-files --cached --others --exclude-standard -z -- "${wide_paths[@]}" |
           grep -zE '\.(cpp|h|inc)$' | xargs -0 -r perl tools/lint_float_literals.pl)
hits=$(printf '%s\n%s\n' "$hits" "$literals" | sed '/^$/d')
if [ -n "$hits" ]; then
    echo "lint: floating point in the wide simulation:"
    echo "$hits"
    status=1
fi
# (The 2D scenes are in scenes/2d/ and the 3D scenes' sets in scenes/3d/: a path built directly in scenes/ would read
# a file the launcher refuses.)
hits=$(git grep -nIP '"scenes/(?![23]d[/"])' -- games engine app tools ':!games/wide/pack/json_kinds.cpp' ':!tools/lint.sh')
if [ -n "$hits" ]; then
    echo "lint: a path directly in scenes/ (the 2D scenes are in scenes/2d/):"
    echo "$hits"
    status=1
fi
exit $status
