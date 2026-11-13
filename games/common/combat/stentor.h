#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The sixth enemy race (the Stentor): a single kind of ship that goes in chains. Two leaders
/// (one at level 2 and 3) each stop in turn to let a follower out beside them, up to four, which
/// all dive on the player, break away to one side, and shoot whatever of the other side comes
/// within reach. A ship that is destroyed takes the ones behind it in its chain down with it.
class stentor final : public enemy_race {
public:
    static constexpr int race = 7;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    /// A leader of chain `k` (0 or 1; the second starts on the other side).
    int spawn_leader(world& w, int k) const;
    /// The follower in `slot` (1..4) of chain `k`, that has just left `leader`.
    int spawn_follower(world& w, int k, int slot, int leader) const;
};

} // namespace starspeed::games::combat
