#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The fourth enemy race (the Fel). A fighter with a part riding on it, a plain ship and a carrier
/// with a part that takes the carrier's damage and spins. They keep their distance rather than
/// attack: alone, a ship backs away when something comes within 1000 and lays mines; with a
/// carrier in the fight (the first object) the ships close and fire homing missiles, as does the
/// carrier. A fighter hurt past its hull runs from the fight.
class fel final : public enemy_race {
public:
    static constexpr int race = 5;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_ship(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_free(world& w, int index, const senses& s) const;
    void think_escort(world& w, int index, const senses& s) const;
    void think_carrier(world& w, int index) const;
    void fire_homing(world& w, int index, const aim& a) const;
};

} // namespace starspeed::games::combat
