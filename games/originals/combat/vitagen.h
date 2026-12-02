#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 21 (Hyperspeed's Vitagen): a station with blinking lights that fires homing shots
/// from far off, and a large ship that weaves about the player, breaks off when close and fires the
/// same.
class vitagen final : public enemy_species {
public:
    static constexpr int species = 21;
    static constexpr ship_stats station_stats{
        .state = 0x1506, .model = 0x101, .hull = 1250, .radius = 1026, .light = 3};
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("vitagen", "ship");
    }
    /// `lights`: the eight steps of the station's lights, from the player's program.
    explicit vitagen(core::byte_view lights, const ship_stats& stats = standard_stats());
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    void think_ship(world& w, int index) const;
    void think_station(world& w, int index) const;
    void fire(world& w, int index, const aim& a, int life) const;
    std::array<std::uint8_t, 8> lights_{};
    ship_stats stats_;
};

} // namespace starspeed::games::combat
