#include "games/common/combat/fleet_ships.h"

#include "games/common/combat/fight_pace.h"
#include "games/common/combat/placed_ship.h"

#include <algorithm>

namespace starspeed::games::combat {

flown_engines engines_at(const fleet_ship_kind& ship, int ship_percent, int pace) {
    constexpr int fastest = 32767;
    long long top = at_pace(at_pace(ship.top_speed, ship_percent), pace),
              accel = at_pace(at_pace(ship.accel, ship_percent), pace);
    if (top > fastest) {
        accel = accel * fastest / top;
        top = fastest;
    }
    if (ship.accel > 0)
        accel = std::clamp<long long>(accel, 1, fastest);
    return {static_cast<int>(top), static_cast<int>(accel)};
}

std::vector<std::string> fleets_beyond(const fleet_people& people,
                                       std::span<const fleet_kind> kinds) {
    std::string known;
    for (const auto& kind : kinds)
        known += (known.empty() ? "" : ", ") + kind.name;
    std::vector<std::string> wrong;
    for (std::size_t f = 0; f < people.fleets.size(); ++f) {
        std::map<std::string, int> counts;
        for (const auto& ship : people.fleets[f])
            ++counts[ship.kind];
        for (const auto& [name, count] : counts) {
            const auto kind = std::ranges::find(kinds, name, &fleet_kind::name);
            const std::string fleet = "Fleet " + std::to_string(f + 1);
            if (kind == kinds.end())
                wrong.push_back(fleet + " has the ship " + name +
                                ", which the script of this people cannot set up. It can set up: " +
                                known + ".");
            else if (kind->most > 0 && count > kind->most)
                wrong.push_back(fleet + " has " + std::to_string(count) + " ships of the kind " +
                                name + ", and the script of this people takes at most " +
                                std::to_string(kind->most) + " of it.");
        }
    }
    return wrong;
}

} // namespace starspeed::games::combat
