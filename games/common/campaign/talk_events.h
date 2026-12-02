#pragma once
// The changes to the world that a conversation makes (the actions `event:N` of its graph).
#include "core/rng.h"
#include "games/common/world/components.h"

#include <array>
#include <cstdint>
#include <entt/entt.hpp>
#include <map>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What an emptied system is left as: the name the game gives it and the byte of its header that marks it.
struct emptied_system {
    std::string name;            ///< the name of an uninhabited world (from the game's own data)
    std::uint8_t header_byte = 0; ///< the third of the header's three fields
};

/// What event 5 makes of the first system: a colony of the species given, under a new name.
struct founded_system {
    std::string name;
    std::uint8_t header_byte = 0;
};
void found_system(star_system_info& first, int species, const founded_system& what);

/// The gift of a base: the first system becomes a base of the species
/// given, under a new name.
void found_base(star_system_info& first, int species, const founded_system& what);

/// A new home: a system that has been taken becomes a colony of the species that settles it under a
/// new name.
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

/// Carries out what a conversation has written about the cluster's systems and takes those
/// variables away. Each is `system.<n>.<field>` (`hs_system.` in the second game's graphs), `n`
/// counting the systems in file order, and the field `species`, `color` (of its dot on the chart),
/// `visited`, `surveyed`, `taken` or `kind`. Other names are left alone; what is written of a
/// system the cluster does not have is taken away too, with no effect.
void apply_system_changes(entt::registry& world, std::map<std::string, std::int64_t>& vars);

/// Takes the system variables away without carrying them out: a saved game holds none, but one from
/// an earlier version may, left by a talk that changed nothing then.
void drop_system_changes(std::map<std::string, std::int64_t>& vars);

/// The action `rename_system:<n>:<key>` of a conversation: the n-th system in file order takes the
/// name held for the key. False when the action is not that one; a system or a name that is not
/// there changes nothing.
bool rename_system(entt::registry& world, std::string_view action,
                   const std::map<std::string, std::string>& names);

} // namespace starspeed::games::common
