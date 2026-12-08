#pragma once
#include "games/common/hooks/screen_catalog.h"

#include <memory>

namespace starspeed::games::common {

/// The screens of the campaign the host keeps, for a game whose screens are all the campaign's.
std::unique_ptr<hooks::screen_catalog> make_campaign_catalog();

} // namespace starspeed::games::common
