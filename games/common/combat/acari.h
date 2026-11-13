#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The seventh enemy race (the Acari): a small ship that fires homing missiles from beneath, a
/// fighter with a turret that makes passes at the player (swerving off at random and coming back)
/// and shoots homing missiles, and a carrier with two spinning parts that takes the parts'
/// damage and fires homing missiles. Turrets shoot the player's missiles down as usual.
class acari final : public enemy_race {
public:
    static constexpr int race = 8;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_ship(world& w, int index, const senses& s) const;
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
