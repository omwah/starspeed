#pragma once

#include "games/common/combat/enemy_species.h"

namespace starspeed::games::combat {

/// The first enemy species' ships. There are four kinds, from a small fast fighter to a slow heavy
/// one with six guns; each is a ship with a part riding on its nose. This is the species' ship
/// statistics and gun layout as the game ships them, and its fighting rules.
class brood final : public enemy_species {
public:
    static constexpr int kinds = 4;
    static constexpr int species = 2;
    int number() const override { return species; }

    /// `stats` is the fleet's block of tables, as the manifest locates it in the program.
    explicit brood(core::byte_view stats);

    /// A ship of the given kind at (x, y, z), heading for the player (object 0); its part goes with
    /// it.
    /// @return the ship's index, or -1 if the table is full.
    int spawn(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const;

    /// The fleet's carrier at (x, y, z) with its six turrets riding on it, heading for the player.
    /// @return the carrier's index, or -1 if the table is full.
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

    /// A set-up the way the game makes one for the practice fights (0..3 are its four difficulty
    /// levels): 0 and 1 a carrier with an escort, 2 and 3 one or two single ships. `stage` is a
    /// game variable (not decoded) that only level 0 reads: below 2 the escort starts
    /// 4000 units behind the player's side of the field, otherwise 2000.
    void spawn_encounter(world& w, int level, int stage = 0) const override;

    using senses = combat::senses;
    /// One frame's decision for one ship: turn toward the player, close in or hold and fire.
    void think(world& w, int index, const senses& s) const override;

    /// A turret (a part riding on a ship or carrier): see `combat::think_turret`.
    void think_turret(world& w, int index) const { combat::think_turret(w, index); }
    /// The carrier: turns toward the player and, when close, fires four shots at once.
    void think_carrier(world& w, int index) const;

private:
    std::int16_t table(std::uint16_t address, int i) const;
    std::vector<std::uint8_t> data_;
};

/// The player's own two records, as the flight set-up creates them.
void spawn_player(world& w);

} // namespace starspeed::games::combat
