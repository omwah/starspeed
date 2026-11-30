#!/bin/bash
# Checks of the source tree that no compiler makes. Exit status 1 on a hit.
#   1. Nothing under games/, engine/ or app/ decides by comparing a game's name.
#   2. The engine includes nothing under games/, and the blocks the hooks are built on do not include them.
#   3. The word for the games' peoples is "species": the earlier word appears only where old saved games are
#      converted and old mods refused, and in the notes on the original's file formats.
cd "$(dirname "$0")/.." || exit 2
status=0

# (Known: the sound descriptions are still chosen by the game's name. games/common/game_profile.h is where what
# differs between the games is chosen.)
hits=$(git grep -nIE '(==|!=) *"(hyper|light)speed"|starts_with\("(hyper|light)speed|build_id_? *(==|!=) *"' -- \
           games engine app ':!games/common/game_profile.h' ':!games/common/audio/sound_data.cpp')
known=$(git grep -cIE '(==|!=) *"(hyper|light)speed"' -- games/common/audio/sound_data.cpp | cut -d: -f2)
if [ -n "$hits" ] || [ "${known:-0}" -gt 2 ]; then
    echo "lint: a branch on a game's name (the sound data's known lines: ${known:-0}, allowed 2):"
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
hits=$(git grep -nIE '#include *"games/common/hooks/' -- engine games/common/combat games/common/trade \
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

old='(?<![A-Za-z])([Rr]aces?|RACES?)(?![A-Za-z])'
hits=$(git grep -nIP "$old" -- . ':!games/common/old_names.h' ':!tests/unit/old_names_test.cpp' ':!tools/lint.sh' \
           ':!docs/formats' ':!docs/modding/README.md' ':!third_party')
# (The modding page names the earlier names in one section of its own.)
page=$(awk '/^## /{skip = ($0 == "## Old names")} !skip' docs/modding/README.md | grep -nP "$old" |
           sed 's|^|docs/modding/README.md (without its section on old names):|')
if [ -n "$hits$page" ]; then
    echo "lint: the earlier word for species:"
    printf '%s\n' "$hits" "$page" | sed '/^$/d'
    status=1
fi
exit $status
