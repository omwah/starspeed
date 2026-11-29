#pragma once
#include "games/common/hooks/mod_host.h"

#include <string_view>

namespace starspeed::games {

/// A part of the program that registers what it brings through the same way a mod does. Built-in modules are always
/// loaded, before any mod, and are never listed in a saved game.
struct builtin_module {
    std::string_view id;
    void (*load)(hooks::mod_host& host);
};

/// The module of what both games share: every game runs it first.
inline constexpr std::string_view common_module_id = "starspeed.common";

namespace common {
void load_module(hooks::mod_host& host);
}

} // namespace starspeed::games
