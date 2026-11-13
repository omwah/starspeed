#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The eighth enemy race (the Athdal): one kind of ship that sweeps at the player, circling off to
/// one side when close, and fires a fan of three homing missiles at the player or, if something of
/// another side is nearer, at that. A ship hurt past its hull runs from the fight (from level 2).
class athdal final : public enemy_race {
public:
    static constexpr int race = 9;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
};

} // namespace starspeed::games::combat
