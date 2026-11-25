#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy race 7 (the Stentor): a single kind of ship that goes in chains. Two leaders
/// (one at level 2 and 3) each stop in turn to let a follower out beside them, up to four, which
/// all dive on the player, break away to one side, and shoot whatever of the other side comes
/// within reach. A ship that is destroyed takes the ones behind it in its chain down with it.
class stentor final : public enemy_race {
public:
    static constexpr int race = 7;
    enum role { leader, follower, roles };
    using stats_set = std::array<ship_stats, roles>;
    static constexpr stats_set standard_stats{{
        {.state = 0x703, .model = 0x100, .hull = 0x1E, .top_speed = 0x82, .turn_rate = 0x3000, .radius = 0x1E},
        {.state = 0x703, .model = 0x100, .hull = 0x23, .top_speed = 0x82, .starts_at_top_speed = true, .turn_rate = 0x3000, .radius = 0x23},
    }};
    explicit stentor(const stats_set& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    /// A leader of chain `k` (0 or 1; the second starts on the other side).
    int spawn_leader(world& w, int k) const;
    /// The follower in `slot` (1..4) of chain `k`, that has just left `leader`.
    int spawn_follower(world& w, int k, int slot, int leader) const;

private:
    stats_set stats_;
};

} // namespace starspeed::games::combat
