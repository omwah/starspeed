#pragma once
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/screen_catalog.h"

#include <memory>

namespace starspeed::games::hyperspeed {

/// Hyperspeed's start: its opening, then the menu the credits lead to.
std::unique_ptr<hooks::front_end> make_front_end();

/// Its screens: the opening, the menus and the ship viewer of its own, the rest the campaign's.
std::unique_ptr<hooks::screen_catalog> make_screen_catalog();

} // namespace starspeed::games::hyperspeed
