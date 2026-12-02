#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 23 (Hyperspeed's Trajan): a station, fighters that go for the player's craft, a
/// gunboat that holds off and fires, and a torpedo ship that swerves from the main gun.
class trajan final : public enemy_species {
public:
    static constexpr int species = 23;
    static constexpr ship_stats station_stats{
        .state = 0x1706, .model = 0x103, .hull = 1500, .radius = 1300, .light = 1};
    /// `data`: the program's table for the three kinds of ship: four top speeds, four turn rates
    /// (in 256ths) and three hull strengths (words).
    explicit trajan(core::byte_view data);
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A ship of `kind` (0 fighter, 1 gunboat, 2 torpedo ship) at (x, y, z). @return its index.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z, int kind) const;

private:
    void think_gunship(world& w, int index) const;
    void think_torpedo_ship(world& w, int index, const senses& s) const;
    void think_station(world& w, int index) const;
    void torpedo(world& w, int index, const aim& a, int target) const;
    std::array<ship_stats, 3> kinds_{};
};

} // namespace starspeed::games::combat
