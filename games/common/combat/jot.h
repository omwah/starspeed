#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The fifteenth enemy race by number (the Jot): small fighters that dart in, jink and fire
/// missiles; escorts that follow their carrier until it picks a target, then make attack runs on
/// that target; a slow gunship with two parts that stands off and lobs missiles; and (at levels 0
/// and 1) a spinning carrier with three parts that picks the nearest of the player's craft and
/// fires at it. Parts that are turrets shoot down the player's missiles.
class jot final : public enemy_race {
public:
    static constexpr int race = 15;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_escort(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_fighter(world& w, int index) const;
    void think_escort(world& w, int index) const;
    void think_gunship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
