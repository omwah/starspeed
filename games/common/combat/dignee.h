#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 13 (the Dignee): a huge, stationary ship (the leader) and smaller ships,
/// each with a part riding on it. The big ship fires a spread of three missiles at the player
/// from afar; the small ones keep to one side of the player, as close as their place in the fight
/// allows, and fire their spread sideways.
class dignee final : public enemy_race {
public:
    static constexpr int race = 13;
    enum role { leader, ship, leader_part, ship_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0xD06, .model = 0x101, .hull = 2000, .radius = 2000, .light = 1},
        {.state = 0xD04, .model = 0x100, .hull = 0x2EE, .top_speed = 0x1E, .starts_at_top_speed = true, .turn_rate = 0xC00, .radius = 0x2EE, .light = 1},
        {.state = 0xD07, .model = 0x184, .hull = 1, .radius = 0x365},
        {.state = 0xD07, .model = 0x183, .hull = 1, .radius = 0xC0},
    }};
    explicit dignee(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_leader(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_leader(world& w, int index) const;
    void think_ship(world& w, int index) const;
};

} // namespace starspeed::games::combat
