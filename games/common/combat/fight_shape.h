#pragma once
/// The shape of a fight that the program used to fix: how many places the table of objects has and
/// what the craft the player launches are. A game gives it in `rules/fight_shape.json`; a game that
/// gives none has the original games' shape, which is what the members hold until a file changes
/// them.
#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::games::combat {

/// One kind of craft the player launches: what it does when it hits, what rides on it, whether it
/// homes and how fast it goes.
struct launch_type {
    int damage =
        0;         ///< damage when it hits (0: it does none by hitting, as a fighter's blasters do)
    int parts = 0; ///< the weapon count the object carries
    int guidance = 0; ///< 0 flies straight, anything else homes on a target
    int speed = 0;    ///< its speed and top speed
    /// The id of the item of the ship's list that is this craft: each launch spends one of it from
    /// the ship's spares, and with none the craft is not launched (empty: the ship's one store of
    /// craft serves it, as in the original games).
    std::string item;
    friend bool operator==(const launch_type&, const launch_type&) = default;
};

struct fight_shape {
    /// The original games' table of objects: 30, the first two the player's.
    static constexpr int original_objects = 30;
    /// The most and the fewest places a table may have (the fewest keeps the places the species'
    /// fights read.)
    static constexpr int least_objects = 3, most_objects = 64;
    /// The most kinds of launched craft: the ship's stores and the keys that choose them are three.
    static constexpr int most_launch_types = 3;

    int objects = original_objects; ///< places in the table of objects
    /// The kinds of craft the player launches, as the game gives them; empty means the table of the
    /// original games, which the program reads from the game's files.
    std::vector<launch_type> launch_types;
    /// The id of the item a hail buoy is: each launch of the probe spends one of it from the ship's
    /// spares, and with none no probe is launched (empty: the probe is not counted).
    std::string probe_item;
    /// Which parts of the shape the game gave in a file: bit 0 the table's size, bit 1 the craft.
    unsigned given = 0;
    bool complete() const { return given == 3; }

    friend bool operator==(const fight_shape&, const fight_shape&) = default;
};

} // namespace starspeed::games::combat
