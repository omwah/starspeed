#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 25 (Hyperspeed's Zor): very fast ships that close, stop, weave and turn about to let
/// go a pair of homing missiles before drawing off. From level 2 the one ship also demands
/// components be jettisoned.
class zor final : public enemy_race {
public:
    static constexpr int race = 25;
    static constexpr ship_stats standard_stats{.state = 0x1905, .hull = 1000, .top_speed = 400,
                                               .starts_at_top_speed = true, .turn_rate = 0x7FFF, .radius = 1000};
    explicit zor(const ship_stats& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
