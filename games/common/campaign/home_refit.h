#pragma once
/// What a visit to the home base does to the ship, as plain numbers (the base refuels it, restocks its missiles and pods and
/// turns the days since the last visit into armour, up to fifteen).
#include <algorithm>

#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"

namespace starspeed::games::common {

struct home_refit_state {
    int fuel = 0, missiles = 0, pods = 0, armour = 0, since_home = 0;
};

/// `numbers` are the game's: the tank, the craft store and the pods a refit fills.
inline home_refit_state home_refit(home_refit_state s, const trade::rule_numbers& numbers = {}) {
    s.fuel = numbers.tank;
    s.missiles = numbers.craft_store;
    s.pods = numbers.starting_pods;
    s.armour += std::min(s.since_home / 50, 15);
    s.since_home = 0;
    return s;
}

}  // namespace starspeed::games::common
