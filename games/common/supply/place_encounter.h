#pragma once
// An encounter met on arriving at a place, as a pack gives it (`encounters/<name>.json`), and
// whether it happens. Not to be confused with `encounters.json`, the chance of meeting a fleet on
// the way.

#include "games/common/combat/placed_ship.h"
#include "games/common/dialog/dialog.h"
#include "games/common/supply/encounter_numbers.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// What stays of an encounter once it is over (each true unless the pack turns it off).
struct encounter_keeps {
    bool damage = true; ///< hull and broken parts
    bool cargo = true;  ///< what was gained, given or mined: the hold and the fuel
    bool losses = true; ///< craft and stores used up; a lost ship is lost
};

/// One enemy ship of an encounter, of the species it names.
struct encounter_ship {
    std::string species;
    combat::placed_ship ship;
};

/// Where the player's ship is as an encounter's cockpit opens: whole units from the middle of the
/// space.
struct encounter_start {
    std::array<int, 3> at{};
    std::uint16_t heading = 0, pitch = 0;
};

struct place_encounter {
    std::string name;            ///< the file's name; an improved version's is its original's
    std::string file;            ///< the file's own name, where it differs from `name`
    std::string improves;        ///< the encounter this is an improved version of (may be empty)
    std::string base_print;      ///< which version of that one it was copied from (may be empty)
    std::vector<std::string> at; ///< the systems it can be met at, by name
    std::vector<dialog::condition> when;
    int chance = 100;    ///< percent, for each arrival
    int repeat = 1;      ///< how often it may happen (0: every time)
    int priority = 0;    ///< the higher goes first
    std::vector<encounter_ship> ships; ///< none: nobody is there
    std::string speaks; ///< the species that answers a hail (empty only where there are no ships)
    std::optional<encounter_start> player; ///< none: where every arrival puts the ship
    bool fight = false; ///< they open fire at once; else they wait and can be hailed
    std::string notice;  ///< what the cockpit says as the ship arrives (may be empty)
    encounter_keeps keeps;
    encounter_numbers numbers; ///< what it changes of the ship and the bodies while on

    /// The species of the ships, each once, in the order the file first names them.
    std::vector<std::string> species() const {
        std::vector<std::string> out;
        for (const auto& one : ships)
            if (std::ranges::find(out, one.species) == out.end())
                out.push_back(one.species);
        return out;
    }
};

/// The variables of an encounter: how often it has happened, and 1 while it is on.
inline std::string encounter_seen_variable(std::string_view name) {
    return "encounter." + std::string(name) + ".seen";
}
inline std::string encounter_on_variable(std::string_view name) {
    return "encounter." + std::string(name) + ".on";
}
/// The number a game's chances are worked out from, and how many arrivals it has counted.
inline constexpr std::string_view encounter_game_variable = "encounter.game";
inline constexpr std::string_view encounter_arrivals_variable = "encounter.arrivals";

/// Whether an encounter's chance passes at an arrival. It is worked out, not drawn, so that the
/// game's own random numbers are left as they are and a game loaded again meets the same.
inline bool encounter_chance_passes(std::int64_t game, std::int64_t arrival, std::string_view name,
                                    int percent) {
    std::uint64_t h = 1469598103934665603ULL;
    const auto add = [&h](std::uint64_t byte) { h = (h ^ (byte & 0xFF)) * 1099511628211ULL; };
    for (const char c : name)
        add(static_cast<unsigned char>(c));
    for (const auto number :
         {static_cast<std::uint64_t>(game), static_cast<std::uint64_t>(arrival)})
        for (int i = 0; i < 8; ++i)
            add(number >> (i * 8));
    // (Mixed once more: the low bits of the sum alone follow the last byte.)
    h ^= h >> 31;
    h *= 0x9E3779B97F4A7C15ULL;
    h ^= h >> 29;
    return static_cast<int>(h % 100) < percent;
}

} // namespace starspeed::games::supply
