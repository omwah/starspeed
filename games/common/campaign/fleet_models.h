#pragma once
// Whether the models that `rules/fleet_ships.json` names are in the game's lists of models.

#include "games/common/combat/fleet_ships.h"
#include "games/common/hooks/traits.h"
#include "games/common/supply/content_source.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// What is wrong with the models of the ships and weapons of `people`, one sentence each: a number
/// past the end of the list it is drawn from. A people whose fleets have a list each is held to
/// those of the fleets a ship comes in (a ship of no fleet: the first). Empty: nothing, or the
/// game has no list of its own to tell by.
inline std::vector<std::string> models_beyond(const combat::fleet_people& people,
                                              const hooks::species_traits& traits,
                                              const supply::content_source& content) {
    constexpr int first = 256, levels = 4;
    std::vector<std::string> wrong;
    const auto judge = [&](const std::string& what, int model, int least, const std::string& set) {
        const auto count = static_cast<int>(content.mesh_names(set).size());
        if (count == 0 || (model >= least && model < least + count))
            return true;
        wrong.push_back("The model of " + what + " is " + std::to_string(model) + ", and models/" +
                        set + ".json has no such model. It has " + std::to_string(count) +
                        (count == 1
                             ? " model, so the number must be " + std::to_string(least)
                             : " models, so the number must be from " + std::to_string(least) +
                                   " to " + std::to_string(least + count - 1)) +
                        ".");
        return false;
    };
    const auto& shown = traits.presentation;
    const auto set_of = [&](std::size_t level) -> std::string {
        if (!shown.models_file.empty())
            return "fleet." + shown.models_file;
        return shown.fleet_files.empty()
                   ? std::string()
                   : "fleet." + shown.fleet_files[std::min(level, shown.fleet_files.size() - 1)];
    };
    for (const auto& [kind, ship] : people.ships) {
        std::set<std::string> sets;
        for (std::size_t level = 0; level < levels && !people.fleets.empty(); ++level)
            if (std::ranges::contains(people.fleets[std::min(level, people.fleets.size() - 1)],
                                      kind, &combat::fleet_start::kind))
                sets.insert(set_of(level));
        if (sets.empty())
            sets.insert(set_of(0));
        for (const auto& set : sets)
            if (!set.empty() && !judge("the ship " + kind, ship.model, first, set))
                break;
        for (const auto& [called, weapon] : ship.weapons)
            judge("the weapon " + called + " of the ship " + kind, weapon.model, 0, "ships");
    }
    return wrong;
}

} // namespace starspeed::games::common
