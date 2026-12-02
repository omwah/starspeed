#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 29 (Hyperspeed's Zeveult): a fleet that is one of three kinds, picked at random
/// or, at the second level, by the system's number, when a mothership leads it: fighters that
/// weave, cruisers that fire homing shots at whatever of the player's is near, or a large ship that
/// fades from sight. The mothership sends back the damage done to it.
///
/// The fading ship's `timer` is how far it shows, 0 (gone) to 256 (whole), as for species 19; its
/// fleet has its own set of colours (`zevclk` among the palettes).
class zeveult final : public enemy_species {
public:
    static constexpr int species = 29;
    enum role { mother_ship, fighter_ship, cruiser_ship, fader_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("zeveult", "mother"), book.at("zeveult", "fighter"),
                 book.at("zeveult", "cruiser"), book.at("zeveult", "fader")}};
    }
    explicit zeveult(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    stats_set stats_;
    void think_fighter(world& w, int index, const senses& s) const;
    void think_cruiser(world& w, int index, const senses& s) const;
    void think_fader(world& w, int index) const;
    void think_mother(world& w, int index) const;
};

} // namespace starspeed::games::combat
