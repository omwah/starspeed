#pragma once
// What the original games' first two clusters' species do as time passes (each stretch of a
// journey), registered as the story events `first_cluster` and `second_cluster`.
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/species_handlers.h"

namespace starspeed::games::originals {

/// The first cluster's: the Broodmasters come back to a system that has been taken (some time
/// after any has been), and the Cicis, once their standing is high, send a ship to find the
/// player; then the species take stock. `time` is what the stretch added.
void first_cluster_events(hooks::campaign_view& view, int time);

/// The second cluster's: the Athdalde's homeworld moves to a new system now and then (the old one
/// is left a husk), the Broodmasters or the Dacians (whichever has more worlds) settle a taken
/// system again, and a species wiped out lets the other settle at once.
void second_cluster_events(hooks::campaign_view& view);

/// As above, for a campaign itself (for the tests that run a cluster's events by hand).
void first_cluster_events(common::campaign& game, int time);
void second_cluster_events(common::campaign& game);

/// Registers the two as story events by the names the games' cluster data gives them.
void add_story_events(hooks::species_handlers& handlers);

} // namespace starspeed::games::originals
