#pragma once
// What a game's `rules/ports.json` says of the docking ports of its bodies (see
// `games/wide/supply/ports_json.h`).

#include <map>
#include <optional>
#include <string>

namespace starspeed::games::supply {

/// What the file gives for one port; what it leaves out stays as the body's record has it.
struct port_rule {
    std::optional<int> tolerance, approach, speed, lined, hold, guide;
    std::optional<bool> clamp; ///< `capture`: "clamp" or "none"
    std::optional<int> settle_frames, release_speed, release_frames;
    std::optional<std::string> docked;
    /// The room the board action opens while the port holds the ship, and the entry it is entered
    /// by (each empty: none).
    std::string board_room, board_entry;
    std::string camera; ///< a view of `layouts/cinematic.json` (empty: none named)
};

/// What the file says.
struct port_rules {
    /// The ports it says something of, by name: `<system>.<port id>`, the system in lower case.
    std::map<std::string, port_rule, std::less<>> ports;
    /// The speed into the hull of a body with ports at which damage begins (speed units; 0: a
    /// hull never hurts).
    int bump_speed = 0;
    int bump_percent = 100; ///< the strength of that damage against the energy rule of a ram
};

} // namespace starspeed::games::supply
