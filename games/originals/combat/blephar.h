#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 19 (Hyperspeed's Blephar): ships that fade out of sight, come back as they line up
/// on the player, fire once and fade again as they turn away. Each carries a part that does the
/// fading; without it the ship comes back into view for good (but for the moment of coming back).
///
/// How far a ship shows is its `timer`, 0 (gone) to 256 (whole); the low bit of its model says
/// which of the two stretches of 32 colours (from 192 and from 224) are faded with it.
class blephar final : public enemy_species {
public:
    static constexpr int species = 19;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("blephar", "ship");
    }
    explicit blephar(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A ship of `kind` (0 or 1) and its part at (x, y, z). @return the ship's index.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z, int kind) const;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
