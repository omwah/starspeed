#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// Enemy race 14 (the Halicot): fast, fragile fighters that dive, break away and shoot
/// bolts when close, and (at levels 0 and 1) a carrier with a part riding on it that stands still
/// and fires bolts at whatever of the player's craft is nearest. They go for the player's
/// missiles, kamikazes and fighters when those are closer.
class halicot final : public enemy_race {
public:
    static constexpr int race = 14;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
