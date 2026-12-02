#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 7 (the Stentor): a single kind of ship that goes in chains. Two leaders
/// (one at level 2 and 3) each stop in turn to let a follower out beside them, up to four, which
/// all dive on the player, break away to one side, and shoot whatever of the other side comes
/// within reach. A ship that is destroyed takes the ones behind it in its chain down with it.
class stentor final : public enemy_species {
public:
    static constexpr int species = 7;
    enum role { leader, follower, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("stentor", "leader"), book.at("stentor", "follower")}};
    }
    explicit stentor(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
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
