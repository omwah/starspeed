#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// The second enemy species. Three kinds of ship: a small fast fighter that dives at the player and
/// fires a bolt when lined up, a larger ship with two turrets that fires homing shots and circles,
/// and a mothership with two turrets that never moves. A ship hurt past its hull runs from the
/// fight (from level 2); when one runs, the fighters form up behind it. Their numbers are in the
/// original's code, not its data tables.
class second_species final : public enemy_species {
public:
    static constexpr int species = 3;
    enum role { mothership, ship, fighter, mothership_turret, ship_turret, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("second_species", "mothership"), book.at("second_species", "ship"),
                 book.at("second_species", "fighter"),
                 book.at("second_species", "mothership_turret"),
                 book.at("second_species", "ship_turret")}};
    }
    explicit second_species(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// Each makes the ship (with its parts) at (x, y, z) heading for the player.
    /// @return its index.
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_mothership(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_ship(world& w, int index, const senses& s) const;
    void think_mothership(world& w, int index) const;
};

} // namespace starspeed::games::combat
