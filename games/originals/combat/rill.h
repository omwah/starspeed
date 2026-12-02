#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 28 (Hyperspeed's Rill): small fast ships that fly straight at their target and,
/// when all but touching, ram the player and break away until they are far enough to come in again.
class rill final : public enemy_species {
public:
    static constexpr int species = 28;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("rill", "ship");
    }
    explicit rill(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// The ship at (x, y, z), heading for the player. @return its index.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
