#pragma once
#include "games/common/hooks/front_end.h"

#include <memory>

namespace starspeed::games::hyperspeed {

/// Hyperspeed's start: its opening, then the menu the credits lead to.
std::unique_ptr<hooks::front_end> make_front_end();

} // namespace starspeed::games::hyperspeed
