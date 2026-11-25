#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 6 (the Lutin): a carrier that fires heavy shots from far away, fast
/// fighters that dive and break away to one side (the larger of them with a stronger weapon and
/// able to dodge), and an escort that keeps beside its carrier and hunts the player's missiles.
class lutin final : public enemy_race {
public:
    static constexpr int race = 6;
    enum role { escort, small_fighter, large_fighter, carrier, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x603, .model = 0x101, .hull = 0x14, .top_speed = 200, .starts_at_top_speed = true, .turn_rate = 0x1E00, .radius = 0x18},
        {.state = 0x604, .model = 0x100, .hull = 0xF, .top_speed = 0xDC, .starts_at_top_speed = true, .turn_rate = 0x1E00, .radius = 0x18},
        {.state = 0x605, .model = 0x102, .hull = 0x4B, .top_speed = 0x96, .starts_at_top_speed = true, .turn_rate = 0x1E00, .radius = 0x6C},
        {.state = 0x606, .model = 0x103, .hull = 1000, .turn_rate = 0x400, .radius = 0x420},
    }};
    explicit lutin(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// Kind 3 is the escort (aimed at the leader), 4 the small fighter and 5 the larger one.
    int spawn_ship(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_escort(world& w, int index) const;
    void think_fighter(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
