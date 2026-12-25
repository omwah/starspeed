#pragma once
// What an encounter changes of the ship and the bodies while it lasts (`player` and `bodies` of
// `encounters/<name>.json`). Nothing here is kept: the pack's own numbers and the ship's own parts
// are back once it is over.

#include "games/common/supply/body_layout.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

struct encounter_numbers {
    /// What bounds a file's counts and percents (it is untrusted input).
    static constexpr int least_percent = 10;
    static constexpr int most_percent = 1000;
    static constexpr int most_mass_percent = 100000;
    static constexpr std::size_t most_bays = 16;
    static constexpr std::size_t most_sockets = 64;

    /// For each bay named, by its name, the id of the item fitted in each socket in turn (empty:
    /// none). The whole bay is as said: a list shorter than the bay leaves the rest empty.
    std::map<std::string, std::vector<std::string>> fitted;
    int top_speed_percent = 100;
    int thrust_percent = 100;
    int turning_percent = 100;
    std::optional<int> hull;         ///< how whole the hull is as it begins (none: as it is)
    int hull_strength_percent = 100; ///< of the points a percent of hull takes
    /// How hard each body named pulls, by its id (`sys.world`, `sys.second`, `sys.sun`).
    std::map<std::string, int> body_mass_percent;
    /// Where each body named stands while it is on, over the pack's own layout of the system.
    body_places body_place;
};

} // namespace starspeed::games::supply
