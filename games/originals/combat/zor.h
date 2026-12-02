#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 25 (Hyperspeed's Zor): very fast ships that close, stop, weave and turn about to
/// let go a pair of homing missiles before drawing off. From level 2 the one ship also demands
/// components be jettisoned.
class zor final : public enemy_species {
public:
    static constexpr int species = 25;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("zor", "ship");
    }
    explicit zor(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
