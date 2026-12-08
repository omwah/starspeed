#pragma once
// The Sesh's two wagers, each a fight asked for in their tents: the gauntlet, for the wake line,
// and the wager for the Wingman. A player who has asked and then breaks the skiffs that meet them
// has the prize.
#include "games/common/hooks/campaign_view.h"

namespace starspeed::games::long_ebb::gauntlet {

/// What a won fight does to the gauntlet. A fight won against the Sesh while the gauntlet waits (it
/// was asked for, `ebb.gauntlet`, and the skiffs were not yet broken, `ebb.skiffs_beaten`) puts one
/// wake line in the hold, notes the loan and sets `ebb.skiffs_beaten`, which the Orrow's bounty
/// reads too. Any other fight does nothing here.
void won(hooks::campaign_view& view, hooks::variable_map& vars, hooks::species_number species);

/// What a won fight does to the wager for the Wingman. While it waits (`ebb.wing_wager`), a fight
/// won on a journey (the tug at no system) against the Sesh's full fleet of three skiffs (`level`
/// 1 or more) puts one Wingman aboard, ends the wager and sets `ebb.wing_skiffs`, which the
/// Orrow's bounty counts as it counts the gauntlet's. Any other fight does nothing here.
void wing_won(hooks::campaign_view& view, hooks::variable_map& vars, hooks::species_number species,
              int level);

} // namespace starspeed::games::long_ebb::gauntlet
