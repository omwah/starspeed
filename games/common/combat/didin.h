#pragma once

#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

namespace starspeed::games::combat {

/// Enemy race 4 (the Didin): one kind of ship, a beam ship. It closes on the player (or on
/// the player's nearest missile, kamikaze or fighter), stops when within 1500 and lined up, and holds its
/// beam on the target: the player's ship is stopped dead and its systems are hit now and then;
/// anything else is dragged about and destroyed once the ship is close enough. From level 2 the
/// first ship also demands components be jettisoned, one more each minute or so.
class didin final : public enemy_race {
public:
    static constexpr int race = 4;
    static constexpr ship_stats standard_stats{.state = 0x405, .hull = 300, .top_speed = 0x3C, .turn_rate = 0x1000, .radius = 300, .light = 1};
    explicit didin(const ship_stats& stats = standard_stats) : stats_(stats) {}
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// The ship at (x, y, z), heading for the player.
    /// @return its index.
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
private:
    ship_stats stats_;
};

} // namespace starspeed::games::combat
