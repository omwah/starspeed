#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 30 (Hyperspeed's Archzeveult): a single huge craft that does not move. Whatever damage it has
/// taken since it last looked, it sends back at the player as one homing shot of that strength.
class archzeveult final : public enemy_race {
public:
    static constexpr int race = 30;
    static constexpr ship_stats craft_stats{.state = 0x1E06, .model = 0x103, .hull = 2100, .radius = 2000, .light = 3};
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
};

} // namespace starspeed::games::combat
