#pragma once
// What a fight in either world is given from outside: the player's launchable weapons, the tables
// and numbers it runs on, and the damage unit of the player's ship.
#include "core/bytes.h"
#include "core/rng.h"
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_object.h"
#include "games/common/combat/fight_options.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/flight/flight_math.h"
#include "games/common/space3d/trig.h"
#include "games/common/world/species_ids.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace starspeed::games::combat {

/// How much damage breaks one point of the player's ship (see `world::damage_unit`): in the first
/// cluster it starts at 192 and comes down to 64 as the expedition's time (`score`) goes by; from
/// the second cluster on it is 64.
std::int16_t player_damage_unit(int cluster, std::int64_t score);

/// The player's launchable weapons (the original's three types), as the program's table has
/// them: what each does when it hits, what rides on it, how guided it is and how fast it
/// goes. Type 0 is a kamikaze (a missile that does a lot of damage, flown by the pilot), 1 a guided
/// missile (homing) and 2 a fighter (a small ship the pilot flies, which does its damage with
/// blasters, not by hitting).
struct weapon_stats {
    static constexpr int types = 3;
    static constexpr std::size_t bytes = 0x12; ///< the table's length
    std::array<std::int16_t, types> damage{};
    std::array<std::uint8_t, types> parts{}; ///< the weapon count the object carries
    std::array<std::uint8_t, types>
        guidance{};                 ///< 0 flies straight, anything else homes on a target
    std::array<int, types> speed{}; ///< (a game whose fights have a pace goes past a byte)
    int count = types;              ///< how many of the three kinds the game has
    /// Where each kind starts relative to the ship (x across, y ahead, z up, in units), where a
    /// game gives it; a kind without one leaves from under the ship.
    std::array<std::optional<std::array<int, 3>>, types> launch_at{};
    /// The push out of the bay and the frames it lasts, of the wide fight (0: none; see
    /// `launch_type`).
    std::array<int, types> eject_speed{}, eject_frames{}, eject_release_frames{};
    /// The model each launched craft is, in the wide fight (-1: the fight's own choice).
    std::array<int, types> model{-1, -1, -1};
    /// The wide fight's drive and steering of each kind (see `launch_type`).
    std::array<int, types> top_speed{}, accel{}, turn_rate{}, steer_after{};
    std::array<int, types> turn_gain{1, 1, 1};
    std::array<int, types> missile_mass{}; ///< see `launch_type`
    explicit weapon_stats(core::byte_view data);
    /// The kinds a game gives (at most three).
    explicit weapon_stats(std::span<const launch_type> given);
};

/// What the rules need from outside.
struct environment {
    const flight::flight_math* math = nullptr;
    const space3d::trig* trig = nullptr;
    const hit_boxes* boxes = nullptr;
    core::rng* rng = nullptr;
    int species =
        first_alien_species; ///< the enemy species (numbered from 2; the player's people are 1)
    int frame_ticks = 4;     ///< the ticks of a frame as the AI counts them
    int move_ticks = 4;      ///< ticks that passed since the last frame (movement is scaled by it)
    const weapon_stats* weapons = nullptr;
    /// The species' rules are the revised ones, where there are two (the species' own trait).
    bool revised_ai = false;
    fight_options options; ///< the rules turned on or off
    fight_shape shape;     ///< the size of the table of objects
    fight_numbers
        numbers; ///< the numbers the fight is made of (the originals' unless the game gives others)
};

} // namespace starspeed::games::combat
