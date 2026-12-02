#pragma once
/// The numbers a game's rules are made of that the program used to fix: the size of the fuel tank,
/// the store of launched craft, the places each side has on the trade table and the mining pods a
/// ship starts with. A game gives them in `rules/numbers.json`; without it they are the original
/// games'.
#include <cstdint>

namespace starspeed::games::trade {

struct rule_numbers {
    /// The original games' numbers, which a game that gives none has.
    static constexpr int original_tank = 500;
    static constexpr int original_craft_store = 10;
    static constexpr int original_component_places = 12;
    static constexpr int original_resource_places = 8;
    static constexpr int original_starting_pods = 3;
    /// The largest a number may be where it is kept in a word of a saved game.
    static constexpr int largest = 32767;

    int tank = original_tank;               ///< fuel in a full tank
    int craft_store = original_craft_store; ///< launched craft (missiles) a refitted ship carries
    int component_places =
        original_component_places; ///< places a side has on the table for ship components
    int resource_places =
        original_resource_places;               ///< places a side has on the table for resources
    int starting_pods = original_starting_pods; ///< mining pods a new game's ship has

    /// Which numbers the game gave in a file, one bit each in the order above (as opposed to those
    /// it is left with).
    std::uint32_t given = 0;
    static constexpr std::uint32_t all_given = 0x1F;
    /// Whether the game gave every one of its numbers.
    bool complete() const { return given == all_given; }

    friend bool operator==(const rule_numbers&, const rule_numbers&) = default;
};

} // namespace starspeed::games::trade
