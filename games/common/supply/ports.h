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
    std::string camera; ///< a view of `layouts/cinematic.json` (empty: none named)
};

/// The ports the file says something of, by name: `<system>.<port id>`, the system in lower case.
using port_rules = std::map<std::string, port_rule, std::less<>>;

} // namespace starspeed::games::supply
