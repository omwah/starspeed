#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 22 (Hyperspeed's Thoth): a turning carrier and a slow cruiser, each with a part that
/// keeps one of its lights going; the cruiser sends out up to four fighters, which fight with a
/// bolt gun and, once the fight is running, make for the cruiser again.
class thoth final : public enemy_race {
public:
    static constexpr int race = 22;
    static constexpr ship_stats carrier_stats{.state = 0x1606, .model = 0x102, .hull = 1500, .radius = 1300, .light = 1};
    static constexpr ship_stats cruiser_stats{.state = 0x1605, .model = 0x101, .hull = 800, .top_speed = 15,
                                              .starts_at_top_speed = true, .turn_rate = 0x600, .radius = 800, .light = 1};
    static constexpr ship_stats fighter_stats{.state = 0x1603, .hull = 50, .top_speed = 90, .starts_at_top_speed = true,
                                              .turn_rate = 0x1E00, .radius = 80};
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A fighter at (x, y, z) with `heading`; counts it among those sent out. @return its index.
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z, std::uint16_t heading) const;

private:
    void think_capital(world& w, int index) const;
    void think_fighter(world& w, int index) const;
};

} // namespace starspeed::games::combat
