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
    /// Whether it is the system's own look, docking places, prices, bodies, page line or lines
    /// on the star map, which stay in the pack with it.
    bool own = false;
    /// How the pack's tool is run that writes this part of the file (empty: a person does). The
    /// mention goes when what the tool goes by has none and it is run again.
    std::string made_by;
};

struct system_mentions {
    std::vector<system_mention> named;
    /// Lines that compare a system with a bare number, or give one: they may mean this system, and
    /// only a person can tell.
    std::vector<system_mention> numbers;
};

/// Looks through every file the game reads. What a script or a pack's own value holds without
/// saying that it is a system is not found: `not_looked_for` says so in words.
core::result<system_mentions> mentions_of(const project& pack, const held_game& game,
                                          const system_place& place);

/// What `mentions_of` cannot find, as a sentence.
std::string not_looked_for();

} // namespace starspeed::studio
