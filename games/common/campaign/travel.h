#pragma once

#include "games/common/campaign/attacks.h"
#include "games/common/campaign/encounters.h"

#include <array>
#include <cstdint>
#include <functional>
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

/// A system as an encounter sees it.
struct encounter_site {
    std::int16_t x = 0, y = 0, z = 0;
    int species = 0;
};

/// What the ship meets at the end of a leg: a species (-1 for nothing) and the kind of fight it would
/// be (2 near a species' base, 3 in deep space).
struct encounter {
    int species = -1;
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
    /// A species that has made up its mind to find the ship (0 for none): the next meeting is with it,
    /// whatever the table or the treaties say. It is cleared once it has been met.
    int* forced = nullptr;
};

/// Whether a leg of the journey meets anyone (one in four times), and whom: a species picked by a
/// table of the cluster, or the nearest base's species when the ship is near it.
encounter roll_encounter(const encounter_world& world);


/// Whether a species met attacks, by its rule for the cluster. `standing(species, offset)` reads a byte of the species
/// records; `random` gives 15-bit numbers.
bool species_attacks(const attack_rule& rule, int species,
                     const std::function<int(int species, unsigned offset)>& standing,
                     const std::function<int()>& random);

/// For one step: the same with the choices the code had, beside which the rules are checked.
/// Whether the species attacks when met (and so pulls the ship out of the drive) or only offers the
/// ship the chance to attack it. `standing(address)` reads a byte of the species records; `random`
/// gives 15-bit numbers.
bool species_attacks(int cluster, int species, const std::function<int(int species, unsigned offset)>& standing,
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
