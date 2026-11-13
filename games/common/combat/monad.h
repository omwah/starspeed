#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The tenth enemy race (the Monad): small ships that dive at the player, then roll and turn
/// about to approach again, and fire at close range (hard at levels 0 and 1, lightly after). The
/// fights are always three ships, and a practice fight at level 0 or 1 is raised to level 2.
class monad final : public enemy_race {
public:
    static constexpr int race = 16;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
};

} // namespace starspeed::games::combat
