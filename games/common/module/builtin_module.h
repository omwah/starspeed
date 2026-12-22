#pragma once
#include "games/common/hooks/mod_host.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_maker.h"

#include <memory>
#include <string_view>

namespace starspeed::games {

/// A part of the program that registers what it brings through the same way a mod does. Built-in modules are always
/// loaded, before any mod, and are never listed in a saved game.
struct builtin_module {
    std::string_view id;
    void (*load)(hooks::mod_host& host);
    /// Whether a game made of files (a pack) may name it as the module it runs on, in its
    /// `game.toml`.
    bool for_packs = false;
};

/// The module of what both games share: every game runs it first.
inline constexpr std::string_view common_module_id = "starspeed.common";

namespace common {
/// The common module: the default rules, with `drawing` as the game's presentation and `cockpits`
/// as what makes the cockpits of its fights.
void load_module(hooks::mod_host& host, std::unique_ptr<present::presentation> drawing,
                 std::unique_ptr<screens::cockpit_maker> cockpits);
} // namespace common

} // namespace starspeed::games
