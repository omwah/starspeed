#pragma once
// The module a pack runs on when it names the common one: it brings the pack's front end.

#include "games/common/hooks/mod_host.h"

#include <string_view>

namespace starspeed::games::pack {

inline constexpr std::string_view pack_module_id = "starspeed.pack";

/// Gives the game its front end: a new game, at its chart. (Replaced by one a pack describes in
/// data.)
void load_module(hooks::mod_host& host);

} // namespace starspeed::games::pack
