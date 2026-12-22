#pragma once
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/ship_rules.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"
#include "games/common/present/presentation.h"
#include "games/common/campaign/side_makers.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {

/// What stops the program when a game with its own rules reaches a rule of the original games,
/// given the name of the service (`travel_rules`, `trade_rules` ...). The first writes the error,
/// naming the service and saying the game has not replaced it, and aborts; a test may replace it by
/// one that throws.
using inherited_rule_stop = std::function<void(std::string_view service)>;
/// Replaces what stops the program; returns what stopped it before.
inherited_rule_stop set_inherited_rule_stop(inherited_rule_stop stop);

/// Provides the original's answer for every rule the campaign asks. The common module calls this.
/// `makers` is where a fight's rules are looked up by name, and `handlers` the behaviour the game's
/// data names; what is added to either later is found too. With `own_rules`, every rule provided
/// stops the program (see `inherited_rule_stop`) if it is reached: a game with its own rules must
/// replace each service, and a module that replaces one without calling what it replaces never
/// reaches it. `drawing` is provided first, as the game's presentation, and `sides` with it: what
/// makes the cockpits of the game's fights and the other parts each side of the program makes
/// (those it does not hold: none is).
void provide_default_rules(ext::context& context,
                           std::shared_ptr<const combat::species_makers> makers,
                           std::shared_ptr<const hooks::species_handlers> handlers,
                           bool own_rules = false,
                           std::unique_ptr<present::presentation> drawing = nullptr,
                           side_makers sides = {});

/// The names of the services `services` still has as the original games' rules (none replaced
/// them), in a fixed order. A service that a module wrapped is not named, whether or not the
/// wrapper calls the rule it wraps.
std::vector<std::string> inherited_rules(ext::registry& services);

/// A registry holding those answers, for a campaign that runs without modules; `more` registers
/// what a game adds over them, and `handlers` holds what that game registers by name (the common
/// story events are added). Without `handlers`, none are registered. `makers` is what builds the
/// species' rules (none without them: no species fights). `drawing` is the game's presentation
/// and `sides` what makes its fights' cockpits and the parts of each side (none without them).
std::shared_ptr<ext::registry>
default_rules(const std::function<void(ext::context&)>& more = {},
              std::shared_ptr<hooks::species_handlers> handlers = {},
              std::shared_ptr<const combat::species_makers> makers = {}, bool own_rules = false,
              std::unique_ptr<present::presentation> drawing = nullptr,
              side_makers sides = {});

} // namespace starspeed::games::common
