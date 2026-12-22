#pragma once
#include "games/common/module/builtin_module.h"

#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::games {

/// Every built-in module there is: the common one, then each game's.
std::span<const builtin_module> builtin_modules();

/// What makes the cockpits of the fights of both worlds: the wide one's where a fight's assets ask
/// for it (`combat::fight_world::kind::wide`), the original games' otherwise.
std::unique_ptr<screens::cockpit_maker> make_cockpit_maker();

/// The common module as the program loads it: drawn with the original games' presentation, which
/// a pack's display replaces, and with the cockpits of both worlds.
void load_common_module(hooks::mod_host& host);

/// The ids among `table` (the program's built-in modules, if none is given) that a game made of
/// files may name as the module it runs on, besides the common one.
std::vector<std::string_view>
pack_module_names(std::span<const builtin_module> table = builtin_modules());

} // namespace starspeed::games
