#pragma once
// The changes to the world that a conversation makes (the actions `event:N` of its graph).
#include "games/common/world/components.h"

#include "core/rng.h"

#include <entt/entt.hpp>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What an emptied system is left as: the name the game gives it and the byte of its header that marks it.
struct emptied_system {
    std::string name;            ///< the name of an uninhabited world (from the game's own data)
    std::uint8_t header_byte = 0; ///< the third of the header's three fields
};

/// What event 5 makes of the first system: a colony of species 17 under a new name.
struct founded_system {
    std::string name;
    std::uint8_t header_byte = 0;
};
void found_system(star_system_info& first, const founded_system& what);

/// The Stentors' gift of a base: the first system becomes a base of species 7 under a new name.
void found_base(star_system_info& first, const founded_system& what);

/// The Didin's new home: a system that has been taken becomes a colony of theirs (species 4) under a new name.
void settle_colony(star_system_info& system, int species, const founded_system& what);

/// Event 2: every system of `species` is given up. It has no owner, is no home or colony, is marked as taken,
/// and is renamed.
void give_up_systems(entt::registry& world, int species, const emptied_system& left);

/// One system left as an emptied one (see `give_up_systems`); some talks do it to the system they are held at.
void abandon_system(star_system_info& system, const emptied_system& left);

/// Event 3: a counter the conversations raise by one (`event_counter`).
void raise_the_counter(variables& vars);

/// Event 6 (Hyperspeed): in `stripping_cluster` the ship is picked nearly clean; anywhere else the
/// goal the third cluster sets for the third resource's page goes up by one (`goal_raise`).
inline constexpr int stripping_cluster = 3, raised_cluster = 2;

/// Event 4: the ship is put at a random system (the first draw picks it), up to 50 off its place on
/// each axis (one draw per axis). `places` are the systems' places in the cluster file's order.
struct ship_place {
    int system = 0;                   ///< the index into `places`
    std::array<std::int16_t, 3> at{}; ///< where the ship is
};
ship_place random_ship_place(const std::vector<std::array<std::int16_t, 3>>& places, core::rng& rng);

} // namespace starspeed::games::common
