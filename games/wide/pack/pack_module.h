#pragma once
// The module a pack runs on when it names the common one: it brings the pack's front end.

#include "games/common/hooks/mod_host.h"
#include "games/common/module/builtin_module.h"

#include <string_view>

namespace starspeed::games::pack {

using games::pack_module_id;

/// Gives the game the front end its files describe (see `pack_front_end.h`): its title, its menus,
/// the title a game goes back to, and a catalogue of screens without those it cannot make.
void load_module(hooks::mod_host& host);

} // namespace starspeed::games::pack
