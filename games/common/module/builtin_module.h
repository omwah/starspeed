#pragma once
#include "games/common/campaign/side_makers.h"
#include "games/common/hooks/game_kind.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/present/presentation.h"

#include <memory>
#include <span>
#include <string_view>

namespace starspeed::games {

namespace script {
class lua_part;
struct lua_part_sources;
class lua_world;
} // namespace script
/// What makes a part of the scripts' API that a side of the program gives (script/lua_parts.h).
using script_part_maker = std::unique_ptr<script::lua_part> (*)(const script::lua_part_sources&);

/// What a side of the program gives the scripts: parts of their API (the wide side's 3D scenes and
/// rooms) and the worlds their species fly (script/lua_species_binding.h).
struct script_sides {
    std::span<const script_part_maker> parts;
    std::span<const script::lua_world* const> worlds;
};

/// A part of the program that registers what it brings through the same way a mod does. Built-in modules are always
/// loaded, before any mod, and are never listed in a saved game.
struct builtin_module {
    std::string_view id;
    void (*load)(hooks::mod_host& host);
    /// Whether a game made of files (a pack) may name it as the module it runs on, in its
    /// `game.toml`.
    bool for_packs = false;
    /// What of the scripts comes with it for a game of `kind` (the common module's: the wide side's
    /// 3D scenes and rooms and the wide world for a pack, the original games' flat world for one of
    /// theirs); none if null. The host gives the loader of the scripts the parts, then the worlds,
    /// of every module it is given, in the table's order.
    script_sides (*scripts)(hooks::game_kind kind) = nullptr;
};

/// The module of what both games share: every game runs it first.
inline constexpr std::string_view common_module_id = "starspeed.common";

/// The module a pack runs on when it names the common one (the wide side's: pack/pack_module.h).
inline constexpr std::string_view pack_module_id = "starspeed.pack";

/// The modules of the original games. A game that runs on one shows that game's own models, which
/// true colour does not, so it stays on its palette unless it asks. (games/builtin_modules.cpp
/// holds the names to the modules'.)
inline constexpr std::string_view original_module_ids[] = {"starspeed.lightspeed",
                                                           "starspeed.hyperspeed"};

namespace common {
/// The common module: the default rules, with `drawing` as the game's presentation and `makers` as
/// what makes the cockpits of its fights and the other parts each side of the program makes.
void load_module(hooks::mod_host& host, std::unique_ptr<present::presentation> drawing,
                 common::side_makers makers);
} // namespace common

} // namespace starspeed::games
