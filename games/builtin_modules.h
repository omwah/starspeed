#pragma once
#include "games/common/module/builtin_module.h"

#include <span>

namespace starspeed::games {

/// Every built-in module there is: the common one, then each game's.
std::span<const builtin_module> builtin_modules();

} // namespace starspeed::games
