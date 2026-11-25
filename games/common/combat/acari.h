#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 8 (the Acari): a small ship that fires homing missiles from beneath, a
/// fighter with a turret that makes passes at the player (swerving off at random and coming back)
/// and shoots homing missiles, and a carrier with two spinning parts that takes the parts'
/// damage and fires homing missiles. Turrets shoot the player's missiles down as usual.
class acari final : public enemy_race {
public:
    static constexpr int race = 8;
    enum role { fighter, ship, carrier, fighter_part, carrier_part_a, carrier_part_b, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x803, .model = 0x101, .hull = 400, .top_speed = 0x78, .starts_at_top_speed = true, .turn_rate = 0x1000, .radius = 0x144},
        {.state = 0x805, .model = 0x100, .hull = 200, .top_speed = 0x3C, .starts_at_top_speed = true, .turn_rate = 0x1800, .radius = 0xC6},
        {.state = 0x806, .model = 0x104, .hull = 0x2EE, .radius = 0x4B0},
        {.state = 0x807, .model = 0x188, .hull = 1, .top_speed = 0x1E, .radius = 0xF},
        {.state = 0x804, .model = 0x189, .hull = 0x3FFF, .radius = 0x56C},
        {.state = 0x804, .model = 0x18A, .hull = 0x3FFF, .radius = 0x56C},
    }};
    explicit acari(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_ship(world& w, int index, const senses& s) const;
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
