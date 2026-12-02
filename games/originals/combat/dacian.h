#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 12 (the Dacian): small fighters that dash at the player, break away and
/// fire homing missiles when close; a ship that bursts into five fighters when it is destroyed and
/// that fires bigger missiles; and (at levels 0 and 1) a spinning carrier with a part riding on it,
/// which picks the nearest of the player's craft and launches fighters at it, ten at a time at
/// most.
class dacian final : public enemy_species {
public:
    static constexpr int species = 12;
    enum role { ship, fighter, carrier, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("dacian", "ship"), book.at("dacian", "fighter"),
                 book.at("dacian", "carrier"), book.at("dacian", "carrier_part")}};
    }
    explicit dacian(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
