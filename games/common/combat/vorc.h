#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 24 (Hyperspeed's Vorc): fighters with bolt guns, a cruiser that closes and holds its
/// target in a beam, and a mothership that fires at the player's craft and holds the player's ship
/// in a beam when it comes near. The ships carry turrets.
class vorc final : public enemy_race {
public:
    static constexpr int race = 24;
    static constexpr ship_stats fighter_stats{.state = 0x1803, .hull = 75, .top_speed = 120, .starts_at_top_speed = true,
                                              .turn_rate = 0x1E00, .radius = 75};
    static constexpr ship_stats cruiser_stats{.state = 0x1805, .model = 0x101, .hull = 300, .top_speed = 60,
                                              .turn_rate = 0xA00, .radius = 300, .light = 1};
    static constexpr ship_stats mother_stats{.state = 0x1806, .model = 0x102, .hull = 1000, .radius = 1000, .light = 1};
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

private:
    void think_fighter(world& w, int index) const;
    void think_cruiser(world& w, int index, const senses& s) const;
    void think_mother(world& w, int index) const;
    void check_part(world& w, int index) const;
};

} // namespace starspeed::games::combat
