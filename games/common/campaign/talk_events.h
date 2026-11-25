#pragma once
// The changes to the world that a conversation makes (the actions `event:N` of its graph).
#include "games/common/world/components.h"

#include "core/rng.h"

#include <entt/entt.hpp>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::lightspeed {

/// What an emptied system is left as: the name the game gives it and the byte of its header that marks it.
struct emptied_system {
    std::string name;            ///< "(a line of the game)" (from the game's own data)
    std::uint8_t header_byte = 0; ///< the third of the header's three fields
};

/// What event 5 makes of the first system: a colony of race 17 under a new name.
struct founded_system {
    std::string name;
    std::uint8_t header_byte = 0;
};
void found_system(star_system_info& first, const founded_system& what);

/// Event 2: every system of `race` is given up. It has no owner, is no home or colony, is marked as taken,
/// and is renamed.
void give_up_systems(entt::registry& world, int race, const emptied_system& left);

/// Event 0: one of the eight engine-room controls the Balathide can break is broken, picked at random
/// (up to 20 tries for one still sound); the count of broken ones goes up. Stored as the variables
/// `balath.slot.0` .. `balath.slot.7` and `panels_broken` (the count).
void break_a_control(variables& vars, core::rng& rng);

/// Event 1: all eight are sound again, the count is 0, and the flag `panels_mended` is set.
void mend_the_controls(variables& vars);

/// Event 3: a counter the conversations raise by one (`event_counter`).
void raise_the_counter(variables& vars);

/// Event 4: the ship is put at a random system (the first draw picks it), up to 50 off its place on
/// each axis (one draw per axis). `places` are the systems' places in the cluster file's order.
struct ship_place {
    int system = 0;                   ///< the index into `places`
    std::array<std::int16_t, 3> at{}; ///< where the ship is
};
ship_place random_ship_place(const std::vector<std::array<std::int16_t, 3>>& places, core::rng& rng);

} // namespace starspeed::games::lightspeed
