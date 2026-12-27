#pragma once
// Where a pack's files speak of a star system: by its name, by what other files call it, by its
// docking places, or by a bare number that may be its own.

#include "studio/core/held_game.h"
#include "studio/core/project.h"
#include "studio/core/system_file.h"

#include <string>
#include <vector>

namespace starspeed::studio {

struct system_mention {
    std::string file;
    int line = 0;
    std::string text; ///< the words that name it, or the whole line with a number
    /// Whether it only says the name to the player, as a sentence does. (What the game finds the
    /// system by is the whole of a text, as `Slag`, `systems/slag` or `slag.dock`.)
    bool prose = false;
    /// Whether it is the system's own look, docking places, prices, bodies or page line, which
    /// stay in the pack with it.
    bool own = false;
};

struct system_mentions {
    std::vector<system_mention> named;
    /// Lines that compare a system with a bare number, or give one: they may mean this system, and
    /// only a person can tell.
    std::vector<system_mention> numbers;
};

/// Looks through every file the game reads.
core::result<system_mentions> mentions_of(const project& pack, const held_game& game,
                                          const system_place& place);

} // namespace starspeed::studio
