#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 27 (Hyperspeed's Moonchi): a column of small fighters. The first leads: it comes at the
/// player and breaks off firing, weaving up and down. Each of the others follows the one before it,
/// firing back at the player as it passes, and leads in turn once the one before it is gone.
class moonchi final : public enemy_race {
public:
    static constexpr int race = 27;
    static constexpr ship_stats standard_stats{.state = 0x1B03, .hull = 100, .top_speed = 130,
                                               .starts_at_top_speed = true, .turn_rate = 0x2800, .radius = 100};
    /// `counts`: how many ships each of the four set-ups has, from the player's program (four words).
    explicit moonchi(core::byte_view counts, const ship_stats& stats = standard_stats);
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    void lead(world& w, int index) const;
    void fire(world& w, int index, const aim& a) const;
    std::array<std::int16_t, 4> counts_{};
    ship_stats stats_;
};

} // namespace starspeed::games::combat
