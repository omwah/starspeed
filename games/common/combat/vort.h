#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 18 (the Vort): small fighters that dive at the player, break away to
/// one side and shoot bolts at anything of another side that comes close, and slow gunships that
/// stop in front of the player and fire heavy unguided missiles.
class vort final : public enemy_race {
public:
    static constexpr int race = 18;
    enum role { fighter, gunship, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x1203, .model = 0x100, .hull = 0x19, .top_speed = 0x78, .turn_rate = 0x2400, .radius = 0x40},
        {.state = 0x1205, .model = 0x102, .hull = 400, .top_speed = 0x1E, .turn_rate = 0xC00, .radius = 400},
    }};
    explicit vort(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_gunship(world& w, int index, const senses& s) const;
};

} // namespace starspeed::games::combat
