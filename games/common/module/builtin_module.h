#pragma once
#include "games/common/hooks/mod_host.h"
#include "games/common/present/presentation.h"
#include "games/common/campaign/side_makers.h"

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

/// A part of the program that registers what it brings through the same way a mod does. Built-in modules are always
/// loaded, before any mod, and are never listed in a saved game.
struct builtin_module {
    std::string_view id;
    void (*load)(hooks::mod_host& host);
    /// Whether a game made of files (a pack) may name it as the module it runs on, in its
    /// `game.toml`.
    bool for_packs = false;
    /// The parts of the scripts' API that come with it (the wide side's 3D scenes and rooms, with
    /// the common module): the host gives the loader of the scripts those of every module it is
    /// given, in the table's order.
    std::span<const script_part_maker> script_parts = {};
    /// The worlds the scripts' species fly that come with it (the flat and the wide one, with the
    /// common module): the host gives the loader of the scripts those of every module it is given,
    /// in the table's order.
    std::span<const script::lua_world* const> script_worlds = {};
};

/// The module of what both games share: every game runs it first.
inline constexpr std::string_view common_module_id = "starspeed.common";

/// The module a pack runs on when it names the common one (the wide side's: pack/pack_module.h).
inline constexpr std::string_view pack_module_id = "starspeed.pack";

namespace common {
/// The common module: the default rules, with `drawing` as the game's presentation and `makers` as
/// what makes the cockpits of its fights and the other parts each side of the program makes.
void load_module(hooks::mod_host& host, std::unique_ptr<present::presentation> drawing,
                 common::side_makers makers);
} // namespace common

} // namespace starspeed::games
