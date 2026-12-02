#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 8 (the Acari): a small ship that fires homing missiles from beneath, a
/// fighter with a turret that makes passes at the player (swerving off at random and coming back)
/// and shoots homing missiles, and a carrier with two spinning parts that takes the parts'
/// damage and fires homing missiles. Turrets shoot the player's missiles down as usual.
class acari final : public enemy_species {
public:
    static constexpr int species = 8;
    enum role { fighter, ship, carrier, fighter_part, carrier_part_a, carrier_part_b, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("acari", "fighter"), book.at("acari", "ship"), book.at("acari", "carrier"),
                 book.at("acari", "fighter_part"), book.at("acari", "carrier_part_a"),
                 book.at("acari", "carrier_part_b")}};
    }
    explicit acari(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_ship(world& w, int index, const senses& s) const;
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
