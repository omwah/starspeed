#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 11 (the Balath): ships that ram. They fly flat out at the player and, when
/// they touch it, shake it, damage something in its cockpit and are gone.
class balath final : public enemy_race {
public:
    static constexpr int race = 11;
    static constexpr ship_stats standard_stats{.state = 0xB05, .hull = 100, .top_speed = 0x96, .turn_rate = 0x1400, .radius = 100};
    explicit balath(const ship_stats& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A ship at (x, y, z) pointing along `heading`.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                   std::uint16_t heading) const;
private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
