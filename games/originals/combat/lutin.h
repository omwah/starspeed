#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 6 (the Lutin): a carrier that fires heavy shots from far away, fast
/// fighters that dive and break away to one side (the larger of them with a stronger weapon and
/// able to dodge), and an escort that keeps beside its carrier and hunts the player's missiles.
class lutin final : public enemy_species {
public:
    static constexpr int species = 6;
    enum role { escort, small_fighter, large_fighter, carrier, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("lutin", "escort"), book.at("lutin", "small_fighter"),
                 book.at("lutin", "large_fighter"), book.at("lutin", "carrier")}};
    }
    explicit lutin(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// Kind 3 is the escort (aimed at the leader), 4 the small fighter and 5 the larger one.
    int spawn_ship(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_escort(world& w, int index) const;
    void think_fighter(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
