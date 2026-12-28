#pragma once
// A look at an encounter as the window shows it, asked for by a command: the composed view (what
// the player will see) or one of the editing boxes.

#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace starspeed::studio {

/// How far from the middle a view may look from, or look at, each way: a scene holds a place up to
/// 4194304 units off, and the camera's own aim lies a little beyond its eye.
inline constexpr int farthest_look = 4000000;

struct encounter_look {
    std::string view; ///< behind, cockpit, free, composed_edit, grid, above, side or front
    std::string from = "behind"; ///< where the composed view looks from: behind, cockpit or free
    std::optional<std::array<double, 3>> eye; ///< the free view's (none: it shows all the ships)
    std::optional<std::array<double, 3>> aim; ///< and what it looks at (none: the player's ship)
    int chosen = -1; ///< the ship chosen in a box: 0 the player's, else its number
    /// What `encounter.show`, `encounter.options` and `body.list` answer of the encounter (the last
    /// null where the system's bodies are not known).
    nlohmann::ordered_json shown, options, bodies;
};

} // namespace starspeed::studio
