#pragma once

#include "games/common/combat/enemy_species.h"

namespace starspeed::games::combat {

/// Enemy species 10 (the Automata): five kinds of machine. The smallest is a drone that dives
/// and fires bolts; the larger kinds (two of them lumbering gunboats, a heavy ship and a carrier)
/// carry parts that cannot be hurt but spin, and fire guided missiles alternately from either
/// side. The carrier launches drones, no more than two at once. Their numbers are in a table of
/// the game's data, one entry for each kind.
class automata final : public enemy_species {
public:
    static constexpr int species = 10;
    static constexpr int kinds = 5;
    int number() const override { return species; }

    /// `stats` is the species' block of tables, as the manifest locates it in the program.
    explicit automata(core::byte_view stats);

    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;
    void before_remove(world& w, int index) const override;

    /// A machine of the given kind (0 drone, 1 and 2 gunboats, 3 heavy ship, 4 carrier).
    int spawn(world& w, int kind, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    std::int16_t table(int which, int kind) const;
    void think_drone(world& w, int index, const senses& s) const;
    void think_gunboat(world& w, int index) const;
    void think_heavy(world& w, int index) const;
    void think_carrier(world& w, int index) const;
    void think_part(world& w, int index) const;
    void fire_missile(world& w, int index, const aim& a, int flip_slot, std::int16_t timer,
                      std::uint16_t model, std::int16_t radius, std::int16_t damage) const;

    std::vector<std::uint8_t> data_;
};

} // namespace starspeed::games::combat
