#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 30 (Hyperspeed's Archzeveult): a single huge craft that does not move. Whatever
/// damage it has taken since it last looked, it sends back at the player as one homing shot of that
/// strength.
class archzeveult final : public enemy_species {
public:
    static constexpr int species = 30;
    enum role { craft_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("archzeveult", "craft")}};
    }
    explicit archzeveult(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    stats_set stats_;
};

} // namespace starspeed::games::combat
