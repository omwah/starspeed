#pragma once
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"

#include <functional>
#include <memory>

namespace starspeed::games::common {

/// Provides the original's answer for every rule the campaign asks. The common module calls this. `makers` is
/// where a fight's rules are looked up by name; what is added to it later is found too.
void provide_default_rules(ext::context& context, std::shared_ptr<const combat::species_makers> makers);

/// A registry holding those answers, for a campaign that runs without modules; `more` registers
/// what a game adds over them.
std::shared_ptr<ext::registry> default_rules(const std::function<void(ext::context&)>& more = {});

} // namespace starspeed::games::common
