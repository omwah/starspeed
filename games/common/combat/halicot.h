#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 14 (the Halicot): fast, fragile fighters that dive, break away and shoot
/// bolts when close, and (at levels 0 and 1) a carrier with a part riding on it that stands still
/// and fires bolts at whatever of the player's craft is nearest. They go for the player's
/// missiles, kamikazes and fighters when those are closer.
class halicot final : public enemy_race {
public:
    static constexpr int race = 14;
    enum role { fighter, carrier, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0xE03, .model = 0x100, .hull = 0x14, .top_speed = 0x96, .starts_at_top_speed = true, .turn_rate = 0x3200, .radius = 0x14},
        {.state = 0xE06, .model = 0x101, .hull = 700, .radius = 0x2A0, .light = 0x1F},
        {.state = 0xE07, .model = 0x184, .hull = 1, .radius = 0x70},
    }};
    explicit halicot(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
