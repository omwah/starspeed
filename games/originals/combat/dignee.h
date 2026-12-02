#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 13 (the Dignee): a huge, stationary ship (the leader) and smaller ships,
/// each with a part riding on it. The big ship fires a spread of three missiles at the player
/// from afar; the small ones keep to one side of the player, as close as their place in the fight
/// allows, and fire their spread sideways.
class dignee final : public enemy_species {
public:
    static constexpr int species = 13;
    enum role { leader, ship, leader_part, ship_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("dignee", "leader"), book.at("dignee", "ship"),
                 book.at("dignee", "leader_part"), book.at("dignee", "ship_part")}};
    }
    explicit dignee(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_leader(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_leader(world& w, int index) const;
    void think_ship(world& w, int index) const;
};

} // namespace starspeed::games::combat
