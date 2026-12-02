#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 9 (the Athdal): one kind of ship that sweeps at the player, circling off to
/// one side when close, and fires a fan of three homing missiles at the player or, if something of
/// another side is nearer, at that. A ship hurt past its hull runs from the fight (from level 2).
class athdal final : public enemy_species {
public:
    static constexpr int species = 9;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("athdal", "ship");
    }
    explicit athdal(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
