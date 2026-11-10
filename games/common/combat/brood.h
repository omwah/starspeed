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

    /// A set-up the way the game makes one for the practice fights (0..3 are its four difficulty
    /// levels); only the single-ship levels (2 and 3) are done.
    void spawn_encounter(world& w, int level) const;

    /// What the ships notice about the player's missiles (the cannon does not alarm them): a
    /// missile was launched within the last few frames (`player_firing`), or this frame
    /// (`may_dodge`, which lets a ship in range swerve).
    struct senses {
        bool player_firing = false;
        bool may_dodge = false;
    };
    /// One frame's decision for one ship: turn toward the player, close in or hold and fire.
    void think(world& w, int index, const senses& s) const;

private:
    std::int16_t table(std::uint16_t address, int i) const;
    std::vector<std::uint8_t> data_;
};

/// The player's own two records, as the flight set-up creates them.
void spawn_player(world& w);

} // namespace starspeed::games::combat
