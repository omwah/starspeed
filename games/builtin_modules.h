#pragma once
#include "core/error.h"
#include "games/common/host/run_policy.h"
#include "games/common/module/builtin_module.h"
#include "vfs/vfs.h"

#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::games {

/// Every built-in module there is: the common one, then each game's.
std::span<const builtin_module> builtin_modules();

/// Every part of the scripts' API the program's sides give (the wide side's 3D scenes and rooms),
/// whatever the game: for a test or tool that runs scripts without a host. (A host gives a game the
/// parts of its kind, which come with the common module.) None where the program runs no scripts.
std::span<const script_part_maker> builtin_script_parts();

/// Every world the scripts' species fly, the original games' flat world and the wide one, whatever
/// the game: for a test or tool that runs scripts without a host. (A host gives a game the world of
/// its kind.) None where the program runs no scripts.
std::span<const script::lua_world* const> builtin_script_worlds();

/// What makes the cockpits of the fights of both worlds: the wide one's where a fight's assets ask
/// for it (`combat::fight_world::kind::wide`), the original games' otherwise. For a test or tool
/// that flies either world; a game is given the cockpits of its kind's world only
/// (`make_side_makers(kind)`).
std::unique_ptr<screens::cockpit_maker> make_cockpit_maker();

/// What both sides of the program make (`make_cockpit_maker`, the original games' opening movie
/// and saved games, the wide world's fights' dressing, the packs' 3D scenes and rooms), for a test
/// or tool that runs a campaign of either kind without a host.
common::side_makers make_side_makers();

/// What the program makes for a game of `kind`: for one of the original games, the cockpits of
/// their world, their opening movie and their saved games; for a pack, the cockpits of the wide
/// world, the opening movie of its title models, the wide world's fights' dressing and the 3D
/// scenes and rooms.
common::side_makers make_side_makers(hooks::game_kind kind);

/// The common module as the program loads it: drawn with the original games' presentation, which
/// a pack's display replaces, and with what the program makes for the kind of game the host was
/// opened for (`make_side_makers(kind)`).
void load_common_module(hooks::mod_host& host);

/// The ids among `table` (the program's built-in modules, if none is given) that a game made of
/// files may name as the module it runs on, besides the common one.
std::vector<std::string_view>
pack_module_names(std::span<const builtin_module> table = builtin_modules());

/// How the run of the game in `files` goes: a pack's (a directory with a game.toml: its manifest
/// read, naming one of `pack_module_names()` or the common module to run on, or why it cannot be)
/// where they hold one, else an original game's.
core::result<std::unique_ptr<host::run_policy>> run_policy_for(const vfs::vfs& files);

} // namespace starspeed::games
