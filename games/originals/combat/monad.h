#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 16 (the Monad): small ships that dive at the player, then roll and turn
/// about to approach again, and fire at close range (hard at levels 0 and 1, lightly after). The
/// fights are always three ships, and a practice fight at level 0 or 1 is raised to level 2.
class monad final : public enemy_species {
public:
    enum role { early_ship, late_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("monad", "early_ship"), book.at("monad", "late_ship")}};
    }
    explicit monad(const stats_set& stats = standard_stats()) : stats_(stats) {}
    static constexpr int species = 16;
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
};

} // namespace starspeed::games::combat
