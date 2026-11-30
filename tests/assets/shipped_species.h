#pragma once
#include "games/common/world/species_vars.h"

#include <algorithm>
#include <array>
#include <string_view>

/// The species as the shipped games number them, for tests that run a handler on bare variables.
inline starspeed::games::common::species_vars shipped_species_vars() {
    return starspeed::games::common::species_vars([](std::string_view name) {
        static constexpr std::array<std::string_view, 29> names{
            "brood",     "cicisbeo", "didin",    "fel",     "lutin",      "stentor",
            "acari",     "athdal",   "automata", "balath",  "dacian",     "dignee",
            "halicot",   "jot",      "monad",    "venge",   "vort",       "blephar",
            "human",     "vitagen",  "thoth",    "trajan",  "vorc",       "zor",
            "collector", "moonchi",  "rill",     "zeveult", "archzeveult"};
        const auto at = std::find(names.begin(), names.end(), name);
        return at == names.end() ? 0 : static_cast<int>(at - names.begin()) + 2;
    });
}
