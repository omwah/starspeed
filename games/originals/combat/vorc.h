#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 24 (Hyperspeed's Vorc): fighters with bolt guns, a cruiser that closes and holds
/// its target in a beam, and a mothership that fires at the player's craft and holds the player's
/// ship in a beam when it comes near. The ships carry turrets.
class vorc final : public enemy_species {
public:
    static constexpr int species = 24;
    enum role { fighter_ship, cruiser_ship, mother_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {
            {book.at("vorc", "fighter"), book.at("vorc", "cruiser"), book.at("vorc", "mother")}};
    }
    explicit vorc(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_cruiser(world& w, int index, const senses& s) const;
    void think_mother(world& w, int index) const;
    void check_part(world& w, int index) const;
};

} // namespace starspeed::games::combat
