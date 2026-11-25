#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 15 (the Jot): small fighters that dart in, jink and fire
/// missiles; escorts that follow their carrier until it picks a target, then make attack runs on
/// that target; a slow gunship with two parts that stands off and lobs missiles; and (at levels 0
/// and 1) a spinning carrier with three parts that picks the nearest of the player's craft and
/// fires at it. Parts that are turrets shoot down the player's missiles.
class jot final : public enemy_race {
public:
    static constexpr int race = 15;
    enum role { fighter, escort, gunship, carrier, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0xF03, .model = 0x101, .hull = 200, .top_speed = 0x46, .starts_at_top_speed = true, .turn_rate = 0x2000, .radius = 0xD0},
        {.state = 0xF04, .model = 0x100, .hull = 200, .top_speed = 0x5A, .starts_at_top_speed = true, .turn_rate = 0x4000, .radius = 0xD0},
        {.state = 0xF05, .model = 0x102, .hull = 0x28A, .top_speed = 0x19, .starts_at_top_speed = true, .turn_rate = 0x800, .radius = 700, .light = 3},
        {.state = 0xF06, .model = 0x104, .hull = 1000, .radius = 0x44C, .light = 7},
    }};
    explicit jot(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_escort(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_escort(world& w, int index) const;
    void think_gunship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
