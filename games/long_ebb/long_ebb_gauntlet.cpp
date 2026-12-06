#include "games/long_ebb/long_ebb_gauntlet.h"

#include "games/common/hooks/game_data.h"
#include "games/common/trade/item_table.h"
#include "games/long_ebb/long_ebb_story.h"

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

} // namespace starspeed::games::long_ebb::gauntlet
