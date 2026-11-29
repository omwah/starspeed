#pragma once
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"

#include <memory>

namespace starspeed::games::common {

/// Provides the original's answer for every rule the campaign asks. The common module calls this.
void provide_default_rules(ext::context& context);

/// A registry holding those answers alone, for a campaign that runs without modules.
std::shared_ptr<ext::registry> default_rules();

} // namespace starspeed::games::common
