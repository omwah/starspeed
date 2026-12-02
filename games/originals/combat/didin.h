#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 4 (the Didin): one kind of ship, a beam ship. It closes on the player (or on
/// the player's nearest missile, kamikaze or fighter), stops when within 1500 and lined up, and
/// holds its beam on the target: the player's ship is stopped dead and its systems are hit now and
/// then; anything else is dragged about and destroyed once the ship is close enough. From level 2
/// the first ship also demands components be jettisoned, one more each minute or so.
class didin final : public enemy_species {
public:
    static constexpr int species = 4;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("didin", "ship");
    }
    explicit didin(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// The ship at (x, y, z), heading for the player.
    /// @return its index.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
