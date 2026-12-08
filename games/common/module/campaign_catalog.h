#pragma once
#include "games/common/hooks/screen_catalog.h"

#include <memory>

namespace starspeed::games::common {

/// The screens of the campaign the host keeps, for a game whose screens are all the campaign's.
/// The practice engine room is listed only with `practice_room`: it is a screen of games with rules
/// of their own.
std::unique_ptr<hooks::screen_catalog> make_campaign_catalog(bool practice_room = false);

} // namespace starspeed::games::common
