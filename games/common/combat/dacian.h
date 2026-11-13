#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The fifteenth enemy race (the Dacian): small fighters that dash at the player, break away and
/// fire homing missiles when close; a ship that bursts into five fighters when it is destroyed and
/// that fires bigger missiles; and (at levels 0 and 1) a spinning carrier with a part riding on it,
/// which picks the nearest of the player's craft and launches fighters at it, ten at a time at
/// most.
class dacian final : public enemy_race {
public:
    static constexpr int race = 12;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) const;

private:
    void think_fighter(world& w, int index) const;
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
