#pragma once
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"

#include <functional>
#include <memory>

namespace starspeed::games::common {

/// Registers the story events both games have: those of their first two clusters.
void add_story_events(hooks::species_handlers& handlers);

/// Provides the original's answer for every rule the campaign asks. The common module calls this.
/// `makers` is where a fight's rules are looked up by name, and `handlers` the behaviour the game's
/// data names; what is added to either later is found too.
void provide_default_rules(ext::context& context,
                           std::shared_ptr<const combat::species_makers> makers,
                           std::shared_ptr<const hooks::species_handlers> handlers);

/// A registry holding those answers, for a campaign that runs without modules; `more` registers
/// what a game adds over them, and `handlers` holds what that game registers by name (the common
/// story events are added). Without `handlers`, none are registered. `makers` is what builds the
/// species' rules (none without them: no species fights).
std::shared_ptr<ext::registry>
default_rules(const std::function<void(ext::context&)>& more = {},
              std::shared_ptr<hooks::species_handlers> handlers = {},
              std::shared_ptr<const combat::species_makers> makers = {});

} // namespace starspeed::games::common
