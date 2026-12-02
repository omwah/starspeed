#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 26 (Hyperspeed's Collector): at the lower levels a great station that turns slowly
/// and fires in blinking spells; at the higher ones a heavy ship that comes in, fires and turns
/// away.
class collector final : public enemy_species {
public:
    static constexpr int species = 26;
    static constexpr ship_stats station_stats{
        .state = 0x1A06, .model = 0x101, .hull = 1500, .radius = 1800, .light = 1};
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("collector", "ship");
    }
    explicit collector(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    void think_ship(world& w, int index) const;
    void think_station(world& w, int index) const;
    void fire(world& w, int index, const aim& a, std::int16_t damage) const;
    ship_stats stats_;
};

} // namespace starspeed::games::combat
