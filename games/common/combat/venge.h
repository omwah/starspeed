#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The seventeenth enemy race (the Venge): a ship that closes on the player, stops, and sends
/// three homing missiles at once, and (at levels 0 and 1) a slowly spinning carrier with five
/// parts that fires single missiles with a scatter. Two of the ship's parts and four of the
/// carrier's are turrets that shoot down the player's missiles; the rest are armour.
class venge final : public enemy_race {
public:
    static constexpr int race = 17;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
