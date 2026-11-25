#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 5 (the Fel). A fighter with a part riding on it, a plain ship and a carrier
/// with a part that takes the carrier's damage and spins. They keep their distance rather than
/// attack: alone, a ship backs away when something comes within 1000 and lays mines; with a
/// carrier in the fight (the first object) the ships close and fire homing missiles, as does the
/// carrier. A fighter hurt past its hull runs from the fight.
class fel final : public enemy_race {
public:
    static constexpr int race = 5;
    enum role { fighter, escort, carrier, fighter_part, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x503, .model = 0x100, .hull = 100, .top_speed = 0x3C, .turn_rate = 0x800, .radius = 200, .light = 1},
        {.state = 0x504, .model = 0x101, .hull = 0x7D, .top_speed = 0x5A, .turn_rate = 0x800, .radius = 0x78},
        {.state = 0x506, .model = 0x102, .hull = 500, .radius = 0x200},
        {.state = 0x507, .model = 0x186, .hull = 100, .radius = 0xA8},
        {.state = 0x505, .model = 0x187, .hull = 0x3FFF, .radius = 0x200},
    }};
    explicit fel(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_free(world& w, int index, const senses& s) const;
    void think_escort(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
    void fire_homing(world& w, int index, const aim& a) const;
};

} // namespace starspeed::games::combat
