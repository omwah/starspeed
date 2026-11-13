#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The fifth enemy race (the Lutin): a carrier that fires heavy shots from far away, fast
/// fighters that dive and break away to one side (the larger of them with a stronger weapon and
/// able to dodge), and an escort that keeps beside its carrier and hunts the player's missiles.
class lutin final : public enemy_race {
public:
    static constexpr int race = 6;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// Kind 3 is the escort (aimed at the leader), 4 the small fighter and 5 the larger one.
    int spawn_ship(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_escort(world& w, int index) const;
    void think_fighter(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
