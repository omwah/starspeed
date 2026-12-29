#include "script/lua_fail.h"

#include <lauxlib.h>
#include <lua.h>
#include <string>

namespace starspeed::script {

int lua_fail(lua_State* l, std::string_view key, std::initializer_list<core::word_value> values) {
    luaL_where(l, 1);
    {
        const std::string words = core::tr(key, values);
        lua_pushlstring(l, words.data(), words.size());
    }
    lua_concat(l, 2);
    return lua_error(l);
}

} // namespace starspeed::script
