#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 15 (the Jot): small fighters that dart in, jink and fire
/// missiles; escorts that follow their carrier until it picks a target, then make attack runs on
/// that target; a slow gunship with two parts that stands off and lobs missiles; and (at levels 0
/// and 1) a spinning carrier with three parts that picks the nearest of the player's craft and
/// fires at it. Parts that are turrets shoot down the player's missiles.
class jot final : public enemy_species {
public:
    static constexpr int species = 15;
    enum role { fighter, escort, gunship, carrier, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("jot", "fighter"), book.at("jot", "escort"), book.at("jot", "gunship"),
                 book.at("jot", "carrier")}};
    }
    explicit jot(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_escort(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_escort(world& w, int index) const;
    void think_gunship(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
