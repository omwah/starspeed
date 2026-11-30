#pragma once
#include "games/common/hooks/campaign_view.h"

#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// What a fight won in the second, third and fourth clusters does to the species. True when the
/// ship's broken panels are to be mended. `fourth_names` are the worlds the fourth cluster's fights
/// are told apart by.
bool fight_aftermath(hooks::campaign_view& view, int species, int level,
                     const std::vector<std::string>& fourth_names);

} // namespace starspeed::games::hyperspeed
