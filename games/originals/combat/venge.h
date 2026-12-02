#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 17 (the Venge): a ship that closes on the player, stops, and sends
/// three homing missiles at once, and (at levels 0 and 1) a slowly spinning carrier with five
/// parts that fires single missiles with a scatter. Two of the ship's parts and four of the
/// carrier's are turrets that shoot down the player's missiles; the rest are armour.
class venge final : public enemy_species {
public:
    static constexpr int species = 17;
    enum role { ship, carrier, ship_part, carrier_armour, carrier_turret, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("venge", "ship"), book.at("venge", "carrier"),
                 book.at("venge", "ship_part"), book.at("venge", "carrier_armour"),
                 book.at("venge", "carrier_turret")}};
    }
    explicit venge(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_ship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
