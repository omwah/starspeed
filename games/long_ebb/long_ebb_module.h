#pragma once
// The module The Long Ebb runs on: a game made of files (games/long_ebb) that brings its own rules
// and screens in code where files cannot reach them.
#include "games/common/module/builtin_module.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::long_ebb {

/// The keys and buttons the game gives its fight actions where they are not the original games'
/// (the maneuvering thrusters' keys, the throttle's second pair, and the actions that were on those
/// keys moved to others), by action. Taken by the module as it loads; the table is here for the
/// tests and the docs.
const std::vector<std::pair<std::string, std::vector<std::string>>>& action_defaults();

/// The name `module` takes in the game's `game.toml`.
inline constexpr std::string_view module_id = "starspeed.long_ebb";

/// Registers what the game brings: the front end its files describe (title, menus, the screens its
/// content can make). The rules, the conversations' actions and the screens that need code are
/// added here as the game grows; until then the game is its files.
void load_module(hooks::mod_host& host);

} // namespace starspeed::games::long_ebb
