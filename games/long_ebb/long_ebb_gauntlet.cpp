#include "games/long_ebb/long_ebb_gauntlet.h"

#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/game_data.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_story.h"

#include <algorithm>
#include <cstdint>

namespace starspeed::games::long_ebb::gauntlet {

namespace {

/// The value of a variable (0 if it is not there).
std::int64_t value_of(const hooks::variable_map& vars, const char* name) {
    const auto found = vars.find(name);
    return found == vars.end() ? 0 : found->second;
}

} // namespace

void won(hooks::campaign_view& view, hooks::variable_map& vars, hooks::species_number species) {
    const int sesh = view.species_of("sesh");
    if (sesh == hooks::no_species || species != sesh || value_of(vars, "ebb.gauntlet") != 1 ||
        value_of(vars, "ebb.skiffs_beaten") != 0)
        return;
    const int wake_line = view.data().items->find("wake_line");
    if (wake_line < 0)
        return;
    // (The line is lent once: a tug that holds one already is not given a second.)
    if (view.cargo().count(wake_line) < 1) {
        view.cargo().add(wake_line, 1);
        story::note_loan(view, "wake_line");
    }
    vars["ebb.skiffs_beaten"] = 1;
}

void wing_won(hooks::campaign_view& view, hooks::variable_map& vars, hooks::species_number species,
              int level) {
    const int sesh = view.species_of("sesh");
    if (sesh == hooks::no_species || species != sesh || level < 1 ||
        value_of(vars, "ebb.wing_wager") != 1)
        return;
    // (The wager's skiffs meet the tug on a leg of a journey: a fight picked at a system is not
    // the wager's.)
    for (const auto player : view.world().view<player_tag>())
        if (const auto* const at = view.world().try_get<location>(player);
            at && at->system != entt::null && view.world().valid(at->system))
            return;
    const int mind = view.data().items->find(std::string(story::wingman_item));
    if (mind < 0)
        return;
    view.cargo().add(mind, 1);
    // (The engine room's own count of its loose parts follows the hold's.)
    if (auto* const ship = view.player_model().declared();
        ship && static_cast<std::size_t>(mind) < ship->spares.size())
        ship->spares[static_cast<std::size_t>(mind)] =
            std::clamp(view.cargo().count(mind), 0, combat::ship_shape::most_count);
    vars["ebb.wing_wager"] = 0;
    vars["ebb.wing_skiffs"] = 1;
    // (Read and cleared as the fight ends: this fight wrongs no one.)
    vars["mod.long-ebb.wing_prize"] = 1;
    vars[std::string(story::wingman_won_variable)] = 1;
    vars.erase(std::string(story::wingman_told_variable));
}

} // namespace starspeed::games::long_ebb::gauntlet
