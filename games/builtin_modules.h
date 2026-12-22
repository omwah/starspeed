#pragma once
#include "games/common/module/builtin_module.h"

#include <span>
#include <string_view>
#include <vector>

namespace starspeed::games {

/// Every built-in module there is: the common one, then each game's.
std::span<const builtin_module> builtin_modules();

/// The common module as the program loads it: drawn with the original games' presentation, which
/// a pack's display replaces.
void load_common_module(hooks::mod_host& host);

/// The ids among `table` (the program's built-in modules, if none is given) that a game made of
/// files may name as the module it runs on, besides the common one.
std::vector<std::string_view>
pack_module_names(std::span<const builtin_module> table = builtin_modules());

} // namespace starspeed::games
