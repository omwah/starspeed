#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 16 (the Monad): small ships that dive at the player, then roll and turn
/// about to approach again, and fire at close range (hard at levels 0 and 1, lightly after). The
/// fights are always three ships, and a practice fight at level 0 or 1 is raised to level 2.
class monad final : public enemy_race {
public:
    enum role { early_ship, late_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x1003, .model = 0x100, .hull = 0x65, .top_speed = 0x96, .starts_at_top_speed = true, .turn_rate = 0x7FFF, .radius = 0x50},
        {.state = 0x1003, .model = 0x100, .hull = 0x28, .top_speed = 100, .starts_at_top_speed = true, .turn_rate = 0x7FFF, .radius = 0x50},
    }};
    explicit monad(const stats_set& stats = standard_stats) : stats_(stats) {}
    static constexpr int race = 16;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
};

} // namespace starspeed::games::combat
