#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 12 (the Dacian): small fighters that dash at the player, break away and
/// fire homing missiles when close; a ship that bursts into five fighters when it is destroyed and
/// that fires bigger missiles; and (at levels 0 and 1) a spinning carrier with a part riding on it,
/// which picks the nearest of the player's craft and launches fighters at it, ten at a time at
/// most.
class dacian final : public enemy_race {
public:
    static constexpr int race = 12;
    enum role { ship, fighter, carrier, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0xC05, .model = 0x100, .hull = 300, .top_speed = 100, .starts_at_top_speed = true, .turn_rate = 0xC00, .radius = 0x140},
        {.state = 0xC03, .model = 0x101, .hull = 0x32, .top_speed = 0x96, .starts_at_top_speed = true, .turn_rate = 0x1400, .radius = 0x78},
        {.state = 0xC06, .model = 0x102, .hull = 600, .radius = 0x226, .light = 1},
        {.state = 0xC07, .model = 0x183, .hull = 1, .radius = 200},
    }};
    explicit dacian(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
