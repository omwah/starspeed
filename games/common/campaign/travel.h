#pragma once

#include "games/common/campaign/attacks.h"
#include "games/common/campaign/encounters.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace starspeed::games::common {

/// The straight distance between two systems (the whole part of the root of the squares' sum).
int system_distance(int dx, int dy, int dz);

/// What the spindrive burns for a stretch of `length`: a ship with more than three working pairs of
/// turbines and accelerators (`working`, the fourth group's working count) burns less.
int spindrive_fuel(int length, int working);

/// The stretches a journey of this distance is flown in: legs of about fifty, the remainder last.
/// (A single leg is flown as half of it and the remainder grows by the other half.) What each
/// stretch adds to the time is its length; what it burns is `spindrive_fuel` of it.
std::vector<int> journey_legs(int distance);

/// The stretches of a journey in a game with the rule `journey_meetings`: as many as `leg_length` is reached by
/// (at least one), each as long as the others (the rest goes to the later ones). Their sum is the distance.
std::vector<int> even_journey_legs(int distance, int leg_length);

/// A system as an encounter sees it.
struct encounter_site {
    std::int16_t x = 0, y = 0, z = 0;
    int species = 0;
    int number = -1; ///< its place in the cluster's file, from 0 (-1: not told)
};

/// The species of an encounter in which nobody is met.
inline constexpr int no_meeting = -1;

/// What the ship meets at the end of a leg: a species (`no_meeting` for nothing) and the kind of
/// fight it would be (2 near a species' base, 3 in deep space).
struct encounter {
    int species = no_meeting;
    int level = 3;
};

/// What the world offers an encounter roll.
struct encounter_world {
    int cluster = 1;
    const encounter_table* table = nullptr;     ///< who is met in this cluster (none: no one)
    std::function<bool(int species)> never_met; ///< the species is not met on a journey
    std::function<int()> random; ///< 15-bit random numbers
    std::vector<encounter_site> systems;
    std::array<std::int16_t, 3> position{};      ///< the ship
    std::function<bool(int species)> lives;         ///< the species has a system left
    std::function<bool(int species)> signed_treaty; ///< the ship has a treaty with it
    /// Reads a byte or field of a species' record (as `species_attacks` does), for the ranges' `when`.
    std::function<int(int species, unsigned offset)> standing;
    /// In a game with the rule `journey_meetings` the program rolls the leg's chance (`meet_one_in` or `meet_percent`)
    /// itself, before the rule is asked, and says here whether it passed; the roll then draws no number for it. Not set
    /// (the original games): the roll draws it.
    std::optional<bool> met;
    /// A species that has made up its mind to find the ship (0 for none): the next meeting is with it,
    /// whatever the table or the treaties say. It is cleared once it has been met.
    int* forced = nullptr;
};

/// Whether a leg of the journey meets anyone, and whom, by the cluster's table (`world.table`): a species the table
/// picks, or the nearest base's species when the ship is near it.
encounter roll_encounter(const encounter_world& world);

/// Whether a species met attacks (and so pulls the ship out of the drive) or only offers the ship the chance to
/// attack it, by its rule for the cluster. `standing(species, offset)` reads a byte of the species
/// records; `random` gives 15-bit numbers.
bool species_attacks(const attack_rule& rule, int species,
                     const std::function<int(int species, unsigned offset)>& standing,
                     const std::function<int()>& random);

/// Where the ship is after the `leg`-th of `legs` stretches (the journey's position is kept in
/// sixteenths so the rounding is the original's). `halve` is set when the journey is a single leg.
struct journey_position {
    std::array<std::int16_t, 3> sixteenths{};
    std::array<std::int16_t, 3> whole{};
};
journey_position journey_step(journey_position now, const std::array<std::int16_t, 3>& destination,
                              int legs, int leg);

} // namespace starspeed::games::common
