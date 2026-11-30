#pragma once
#include "games/common/hooks/species_handlers.h"

#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// Registers each species' own sheet of what a fight won against it does, under the species' name.
void add_aftermath_sheets(hooks::species_handlers& handlers);

/// What a fight won in the second, third and fourth clusters does to the species: the cluster's own
/// changes, and the sheet the species' data names. True when the ship's broken panels are to be
/// mended. `fourth_names` are the worlds the fourth cluster's fights are told apart by.
bool fight_aftermath(hooks::campaign_view& view, int species, int level,
                     const std::vector<std::string>& fourth_names,
                     const hooks::species_handlers& handlers);

} // namespace starspeed::games::hyperspeed
