#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 5 (the Fel). A fighter with a part riding on it, a plain ship and a carrier
/// with a part that takes the carrier's damage and spins. They keep their distance rather than
/// attack: alone, a ship backs away when something comes within 1000 and lays mines; with a
/// carrier in the fight (the first object) the ships close and fire homing missiles, as does the
/// carrier. A fighter hurt past its hull runs from the fight.
class fel final : public enemy_species {
public:
    static constexpr int species = 5;
    enum role { fighter, escort, carrier, fighter_part, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("fel", "fighter"), book.at("fel", "escort"), book.at("fel", "carrier"),
                 book.at("fel", "fighter_part"), book.at("fel", "carrier_part")}};
    }
    explicit fel(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_free(world& w, int index, const senses& s) const;
    void think_escort(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
    void fire_homing(world& w, int index, const aim& a) const;
};

} // namespace starspeed::games::combat
