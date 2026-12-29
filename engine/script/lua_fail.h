#pragma once

#include "core/words.h"

#include <initializer_list>
#include <string_view>

struct lua_State;

namespace starspeed::script {

/// Raises the error of a script whose words are those of `key` with `values` put in, as
/// luaL_error does: the line of the script comes before them. It does not return (Lua leaves by a
/// long jump, which runs no destructor: give `values` that own nothing, such as `name.c_str()`).
int lua_fail(lua_State* l, std::string_view key,
             std::initializer_list<core::word_value> values = {});

} // namespace starspeed::script
