#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

namespace starspeed::games::combat {

/// Enemy species 11 (the Balath): ships that ram. They fly flat out at the player and, when
/// they touch it, shake it, damage something in its cockpit and are gone.
class balath final : public enemy_species {
public:
    static constexpr int species = 11;
    /// The stats the species' ship is built with: those `book` names for it.
    static ship_stats standard_stats(const stats_book& book = original_stats_book()) {
        return book.at("balath", "ship");
    }
    explicit balath(const ship_stats& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A ship at (x, y, z) pointing along `heading`.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                   std::uint16_t heading) const;

private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
