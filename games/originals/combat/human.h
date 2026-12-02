#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 20 (Hyperspeed's Human): a station that sits still and one ship that circles it.
/// The ship steers for the station and, once close and not facing away, turns a quarter circle
/// aside.
class human final : public enemy_species {
public:
    static constexpr int species = 20;
    static constexpr ship_stats station_stats{
        .state = 0x1406, .model = 0x101, .hull = 1000, .radius = 1000};
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("human", "ship");
    }
    explicit human(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
