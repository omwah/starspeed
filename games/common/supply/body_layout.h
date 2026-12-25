#pragma once
// Where a pack puts the bodies of a star system, in place of where its scenery would
// (`bodies/<name>.json`), and where an encounter puts them while it lasts (`bodies` of
// `encounters/<name>.json`).

#include <array>
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// Places of bodies by id (`sys.world`, `sys.second`, `sys.sun`): whole units from the middle of
/// the space, across, ahead and up, as an encounter places its ships.
using body_places = std::map<std::string, std::array<int, 3>, std::less<>>;

/// The farthest from the middle of the space a body is placed, in units, counted along the
/// straight line to it.
inline constexpr int farthest_body = 4000000;

/// Whether `id` names a body a system can have.
inline bool is_body_id(std::string_view id) {
    return id == "sys.world" || id == "sys.second" || id == "sys.sun";
}

/// One system's own layout.
struct system_body_layout {
    std::string system; ///< the system's name (the case of a name does not count)
    body_places places; ///< the bodies it moves; the others stand where the scenery puts them
};

} // namespace starspeed::games::supply
