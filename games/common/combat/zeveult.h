#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 29 (Hyperspeed's Zeveult): a fleet that is one of three kinds, picked at random or, at
/// the second level, by the system's number, when a mothership leads it: fighters that weave, cruisers
/// that fire homing shots at whatever of the player's is near, or a large ship that fades from sight.
/// The mothership sends back the damage done to it.
///
/// The fading ship's `timer` is how far it shows, 0 (gone) to 256 (whole), as for race 19; its fleet has its
/// own set of colours (`zevclk` among the palettes).
class zeveult final : public enemy_race {
public:
    static constexpr int race = 29;
    static constexpr ship_stats mother_stats{.state = 0x1D06, .model = 0x104, .hull = 1500, .radius = 1500, .light = 3};
    static constexpr ship_stats fighter_stats{.state = 0x1D03, .hull = 40, .top_speed = 150, .starts_at_top_speed = true,
                                              .turn_rate = 0x1400, .radius = 60};
    static constexpr ship_stats cruiser_stats{.state = 0x1D04, .model = 0x101, .hull = 300, .top_speed = 80,
                                              .starts_at_top_speed = true, .turn_rate = 0x1400, .radius = 300};
    static constexpr ship_stats fader_stats{.state = 0x1D05, .model = 0x102, .hull = 1000, .top_speed = 240,
                                            .turn_rate = 0x1400, .radius = 600};
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    void think_fighter(world& w, int index, const senses& s) const;
    void think_cruiser(world& w, int index, const senses& s) const;
    void think_fader(world& w, int index) const;
    void think_mother(world& w, int index) const;
};

} // namespace starspeed::games::combat
