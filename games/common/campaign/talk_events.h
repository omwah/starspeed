#pragma once
// The changes to the world that a conversation makes (the actions `event:N` of its graph).
#include "games/common/world/components.h"

#include <entt/entt.hpp>
#include <string>

namespace starspeed::games::lightspeed {

/// What an emptied system is left as: the name the game gives it and the byte of its header that marks it.
struct emptied_system {
    std::string name;            ///< "(a line of the game)" (from the game's own data)
    std::uint8_t header_byte = 0; ///< the third of the header's three fields
};

/// Event 2: every system of `race` is given up. It has no owner, is no home or colony, is marked as taken,
/// and is renamed.
void give_up_systems(entt::registry& world, int race, const emptied_system& left);

} // namespace starspeed::games::lightspeed
