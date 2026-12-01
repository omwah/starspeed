#pragma once
// What the end of the game is made of.

#include "games/common/campaign/ending_screen.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Content a game does not have is empty.
struct ending_content {
    std::vector<std::uint8_t> presence; ///< which species live in which cluster
    std::string picture;                ///< the planet's picture file
    std::vector<std::string> words;
    std::array<common::ending_screen::fade_group, 13> fades{}; ///< the colour fades of the outcome
};

} // namespace starspeed::games::supply
