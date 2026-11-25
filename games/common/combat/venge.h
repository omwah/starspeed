#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 17 (the Venge): a ship that closes on the player, stops, and sends
/// three homing missiles at once, and (at levels 0 and 1) a slowly spinning carrier with five
/// parts that fires single missiles with a scatter. Two of the ship's parts and four of the
/// carrier's are turrets that shoot down the player's missiles; the rest are armour.
class venge final : public enemy_race {
public:
    static constexpr int race = 17;
    enum role { ship, carrier, ship_part, carrier_armour, carrier_turret, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x1105, .model = 0x100, .hull = 500, .top_speed = 0x28, .starts_at_top_speed = true, .turn_rate = 0x800, .radius = 600, .light = 7},
        {.state = 0x1106, .model = 0x101, .hull = 0x5DC, .radius = 0x540, .light = 0x1F},
        {.state = 0x1107, .model = 0x185, .hull = 1, .radius = 100},
        {.state = 0x1107, .model = 0x187, .hull = 1, .radius = 200},
        {.state = 0x1107, .model = 0x186, .hull = 1, .radius = 0x96},
    }};
    explicit venge(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
