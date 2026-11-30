#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/game_data.h"
#include "games/common/world/species_vars.h"

namespace starspeed::games::common {

/// The species' variables by name, as this game's data numbers the species. (Not to outlive what it
/// is made from.)
inline species_vars species_vars_of(const hooks::game_data& data) {
    return species_vars([&data](std::string_view name) { return data.species_of(name); });
}
inline species_vars species_vars_of(const hooks::campaign_view& view) {
    return species_vars([&view](std::string_view name) { return view.species_of(name); });
}

} // namespace starspeed::games::common
