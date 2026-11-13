#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The eleventh enemy race (the Dignee): a huge, stationary ship (the leader) and smaller ships,
/// each with a part riding on it. The big ship fires a spread of three missiles at the player
/// from afar; the small ones keep to one side of the player, as close as their place in the fight
/// allows, and fire their spread sideways.
class dignee final : public enemy_race {
public:
    static constexpr int race = 13;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_leader(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_leader(world& w, int index) const;
    void think_ship(world& w, int index) const;
};

} // namespace starspeed::games::combat
