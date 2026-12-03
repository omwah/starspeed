#pragma once
// The Sesh gauntlet: the one fight the game offers as a good idea. When the player has asked to
// run it and then breaks the Sesh's skiffs, the wake line is theirs.
#include "games/common/hooks/campaign_view.h"

namespace starspeed::games::long_ebb::gauntlet {

/// What a won fight does to the gauntlet. A fight won against the Sesh while the gauntlet waits (it
/// was asked for, `ebb.gauntlet`, and the skiffs were not yet broken, `ebb.skiffs_beaten`) puts one
/// wake line in the hold, notes the loan and sets `ebb.skiffs_beaten`, which the Orrow's bounty
/// reads too. Any other fight does nothing here.
void won(hooks::campaign_view& view, hooks::variable_map& vars, hooks::species_number species);

} // namespace starspeed::games::long_ebb::gauntlet
