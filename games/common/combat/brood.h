#pragma once

#include "games/common/combat/world.h"

namespace starspeed::games::combat {

/// The first enemy race's ships. There are four kinds, from a small fast fighter to a slow heavy
/// one with six guns; each is a ship with a part riding on its nose. This is the race's ship
/// statistics and gun layout as the game ships them, and its fighting rules.
class brood {
public:
    static constexpr int kinds = 4;
    static constexpr int race = 2;

    /// `stats` is the stretch of the program's data segment starting at 0x0.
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
    /// game variable that only level 0 reads: below 2 the escort starts
    /// 4000 units behind the player's side of the field, otherwise 2000.
    void spawn_encounter(world& w, int level, int stage = 0) const;

    /// What the ships notice about the player's missiles (the cannon does not alarm them): a
    /// missile was launched within the last few frames (`player_firing`), or this frame
    /// (`may_dodge`, which lets a ship in range swerve).
    struct senses {
        bool player_firing = false;
        bool may_dodge = false;
    };
    /// One frame's decision for one ship: turn toward the player, close in or hold and fire.
    void think(world& w, int index, const senses& s) const;

    /// A turret (a part riding on a ship or carrier) looks for the player's missiles and cannon
    /// shots in reach and wears one down at a time.
    void think_turret(world& w, int index) const;
    /// The carrier: turns toward the player and, when close, fires four shots at once.
    void think_carrier(world& w, int index) const;

private:
    std::int16_t table(std::uint16_t address, int i) const;
    std::vector<std::uint8_t> data_;
};

/// The player's own two records, as the flight set-up creates them.
void spawn_player(world& w);

} // namespace starspeed::games::combat
