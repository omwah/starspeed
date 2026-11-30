#pragma once

#include "engine/core/rng.h"

#include <array>
#include <cstdint>
#include <span>

namespace starspeed::games::combat {

/// What the player's ship is made of, and what a hit does to it.
///
/// The ship is a set of fitted items in five groups (of 10, 12, 13, 13 and 7 slots; a slot holds a
/// small number, 0 for empty). Each group keeps three byte arrays side by side: what is `fitted`,
/// what is `working` (a copy of the fitted slots with the ones that cannot work cleared: an item
/// needs the things it hangs on), and when each was last hit. Alongside are a count of items for
/// each of eleven kinds, three rows of spare parts in the hold, and a reserve of armour. The state
/// is kept as one block of bytes laid out as the original keeps it (`raw`), so that the routines
/// are the original's step for step.
///
/// A hit of `budget` points of damage (`damage`) knocks out items, one point each: first from one
/// of five groups picked at random, then the armour reserve, then the spares in the hold.
class ship_systems {
public:
    static constexpr int group_count = 5;
    static constexpr std::array<int, group_count> group_size{10, 12, 13, 13, 7};
    /// The length of the block.
    static constexpr std::size_t length = 0xA7;
    static constexpr std::size_t kinds = 11; ///< the kinds of item that are counted
    static constexpr std::size_t spare_cells =
        33; ///< three rows of eleven (the last of row 0 is the armour reserve)

    /// The five groups' fitted items as the data file holds them for a new ship (a run of 57 bytes:
    /// each group starts at the offset given), and the item counts a new ship starts with.
    static constexpr std::size_t fitting_bytes = 57;
    static constexpr std::array<std::size_t, group_count> fitting_offsets{0, 10, 22, 36, 50};
    static constexpr std::array<std::uint8_t, kinds> new_ship_kinds{6, 2, 6, 2, 2, 5,
                                                                    6, 6, 1, 1, 0};
    static constexpr int new_ship_armour = 15;
    /// Which group a hit goes to for each value of a four-bit random number (the original's table).
    static constexpr std::size_t pick_entries = 16;

    ship_systems() = default;
    /// A new ship: `fitting` (see `fitting_bytes`) is what is fitted, `picks` the table of
    /// which group a hit goes to.
    ship_systems(std::span<const std::uint8_t> fitting, std::span<const std::uint8_t> picks);

    std::array<std::uint8_t, length> raw{};
    std::array<std::uint8_t, kinds> kind_counts{};
    std::array<std::int16_t, spare_cells> spares{};
    /// The engine room's eight places that can be lit up (0: plain), as a saved game of the original keeps them.
    std::array<std::int16_t, 8> flash{};
    std::int16_t& armour() { return spares[10]; }
    std::int16_t armour() const { return spares[10]; }
    std::array<std::uint8_t, pick_entries> picks{};

    /// The ship the Stentors give: every slot fitted (a few with more than one of a kind), the counts and armour reserve
    /// at their gifted values, nothing in the hold. `table` is the hit table as for a new ship.
    static ship_systems gifted(std::span<const std::uint8_t> table);

    /// The three arrays of a group (0..4), slot by slot: what is fitted, what is working, and when it was last hit.
    std::uint8_t& fitted_at(int group, int slot);
    std::uint8_t& working_at(int group, int slot);
    std::uint8_t& stamp_at(int group, int slot);
    std::uint8_t fitted_at(int group, int slot) const;
    std::uint8_t working_at(int group, int slot) const;
    std::uint8_t stamp_at(int group, int slot) const;

    /// The byte at an offset in the block.
    std::uint8_t& at(std::uint16_t offset) { return raw[offset]; }
    std::uint8_t at(std::uint16_t offset) const { return raw[offset]; }

    /// Works out what is working from what is fitted (the original's pair of clean-up routines).
    void refresh();

    /// A hit of `budget` points: items are knocked out, and what damage is left over (when nothing
    /// is left to break) is returned. `last_hit` says what took it: the group (0..4) or 5 for the
    /// armour and spares.
    int damage(int budget, core::rng& rng);
    int last_hit = 0;

    /// Gives up `count` items on demand (a ship's demand for components, met): first the armour
    /// reserve and the spares, then fitted items, the group picked at random by a different spread
    /// from a hit's. Items given up are not marked as hit. Cleans up afterwards.
    /// @return how many of the count could not be found.
    int jettison(int count, core::rng& rng);

    /// The ship picked nearly clean (a Hyperspeed species, met in its own cluster): `stripping_budget` items are
    /// taken as `jettison` takes them, but from every group in turn, four times round, and one spare of
    /// `parting_spare`'s kind is left behind (the hold's count of it becomes 1).
    static constexpr int stripping_budget = 200, parting_spare = 9;
    void strip(core::rng& rng);

    /// Every slot of a group fitted again and none marked as hit, a few of them with the better fitting (what a
    /// talk's refit leaves).
    void restore(int group);
    /// A talk's price: the first `surrendered_slots` slots of the third group are taken out, marked as hit,
    /// the count of those items falls by as many, and the spares of two kinds are given up with them.
    static constexpr int surrendered_slots = 4, surrendered_group = 2, surrendered_kind = 3;
    static constexpr std::array<std::size_t, 2> surrendered_spares{3, 14};
    void surrender_set();
    /// A talk takes the item of one slot: nothing is fitted there and nothing marked as hit. (What
    /// is working follows at the next refresh.)
    void take(int group, int slot);
    /// A talk strips a group: every slot is taken so.
    void strip_group(int group);

    /// Eight places on the ship's panels (lit up on the engine room's board, `flash`) can be broken by a ramming ship (not by a hit): this
    /// breaks one the ramming has not broken yet, picked at random (a few tries), and takes the
    /// item fitted there out of the ship altogether (fitted and working both cleared; the counts of
    /// items are left as they are, as the original leaves them).
    /// @return the place broken (0..7), or -1 if the tries found none free.
    int break_panel(core::rng& rng);
    /// Puts the eight places right again (none lit up, none counted as broken).
    void mend_panels() {
        flash.fill(0);
        panels_broken = 0;
    }
    /// How many the ramming has broken (the original's count, kept apart from the places).
    int panels_broken = 0;

    /// The hit of the one species (`upsetting_species`, Hyperspeed's 21st) that does not break things but turns them over:
    /// `count` controls of one group (picked as a hit picks its group) are chosen at random, no two the same, and
    /// each is flipped: one that works is taken out and marked hit, one marked hit is put back. Cleans up after.
    static constexpr int upsetting_species = 21;
    void upset(int count, core::rng& rng);
    /// A hit of `amount` from a species' shot: the upsetting species turns controls over (`upset`), any other breaks
    /// them (`damage`). Returns what found nothing left to break.
    int hit(int species, int amount, core::rng& rng) {
        if (species != upsetting_species)
            return damage(amount, rng);
        upset(amount, rng);
        return amount;
    }

    /// An item picked up (salvage) joins the spares in the hold: `item` is one of the original's
    /// seventeen (0..16); anything else is ignored.
    void add_spare(int item, int count);

    /// How well the ship is shielded against a hit from the front and from behind (0..8), and how
    /// many of the six items in the fourth group are working.
    int shield_front() const;
    int shield_back() const;
    int working_in_fourth_group() const;
    /// What the fittings give: the delay between main-gun shots (in the original's timer ticks:
    /// shorter for each working item of the gun group), the damage of a main-gun shot, and the
    /// capacity of the power gauge (0 when nothing is left to supply it).
    int main_gun_delay() const;
    int main_gun_damage() const;
    int power_capacity() const;
    /// How many slots hold something.
    int fitted_count() const;

private:
    void lose(int kind);
    bool any_spare() const;
    int spend_spares(int budget, core::rng& rng);
    void group_a(int& budget);
    void group_b(int& budget);
    void group_c(int& budget);
    void group_d(int& budget, core::rng& rng);
    void group_e(int& budget);
    std::uint8_t stamp_ = 1;
};

} // namespace starspeed::games::combat
