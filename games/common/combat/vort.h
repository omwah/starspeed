#pragma once

#include "games/common/combat/enemy_race.h"

namespace starspeed::games::combat {

/// The thirteenth enemy race (the Vort): small fighters that dive at the player, break away to
/// one side and shoot bolts at anything of another side that comes close, and slow gunships that
/// stop in front of the player and fire heavy unguided missiles.
class vort final : public enemy_race {
public:
    static constexpr int race = 18;
    int number() const override { return race; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading) const;

private:
    void think_fighter(world& w, int index) const;
    void think_gunship(world& w, int index, const senses& s) const;
};

} // namespace starspeed::games::combat
