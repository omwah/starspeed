#pragma once
// What the end of the game is made of.

#include "games/common/campaign/ending_layout.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Content a game does not have is empty.
struct ending_content {
    std::vector<std::uint8_t> presence; ///< which species live in which cluster
    std::string picture;                ///< the planet's picture file
    /// The picture of its glow, in full colour, laid over the planet as its colours change (empty:
    /// none).
    std::string glow;
    std::vector<std::string> words;
    /// Where the ending puts what it shows, its colours and its fades (none: the game has no
    /// ending).
    std::optional<common::ending_layout> layout;
};

} // namespace starspeed::games::supply
