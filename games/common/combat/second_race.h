#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// The second enemy race. Three kinds of ship: a small fast fighter that dives at the player and
/// fires a bolt when lined up, a larger ship with two turrets that fires homing shots and circles,
/// and a mothership with two turrets that never moves. A ship hurt past its hull runs from the
/// fight (from level 2); when one runs, the fighters form up behind it. Their numbers are in the
/// original's code, not its data tables.
class second_race final : public enemy_race {
public:
    static constexpr int race = 3;
    enum role { mothership, ship, fighter, mothership_turret, ship_turret, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x306, .model = 0x102, .hull = 750, .radius = 0x300, .light = 7},
        {.state = 0x304, .model = 0x101, .hull = 200, .top_speed = 0x28, .starts_at_top_speed = true, .turn_rate = 0xC00, .radius = 0xA8, .light = 3},
        {.state = 0x303, .model = 0x100, .hull = 0x32, .top_speed = 0x5A, .starts_at_top_speed = true, .turn_rate = 0x2000, .radius = 0x34},
        {.state = 0x307, .model = 0x18B, .hull = 1, .top_speed = 100, .turn_rate = 0xB398, .radius = 0x14},
        {.state = 0x307, .model = 0x18A, .hull = 1, .top_speed = 0x1E, .turn_rate = 0xF5CD, .radius = 0x14},
    }};
    explicit second_race(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// Each makes the ship (with its parts) at (x, y, z) heading for the player.
    /// @return its index.
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_mothership(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_ship(world& w, int index, const senses& s) const;
    void think_mothership(world& w, int index) const;
};

} // namespace starspeed::games::combat
