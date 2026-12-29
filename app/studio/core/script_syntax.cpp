#include "studio/core/script_syntax.h"

#include "studio/core/strings.h"

#include <lauxlib.h>
#include <lua.h>
#include <memory>

namespace starspeed::studio {

std::optional<std::string> script_fault(const std::string& path, std::string_view text) {
    const std::unique_ptr<lua_State, decltype(&lua_close)> state(luaL_newstate(), &lua_close);
    if (!state)
        return std::nullopt; // (there is no memory to look at it with)
    if (luaL_loadbufferx(state.get(), text.data(), text.size(), ("@" + path).c_str(), "t") ==
        LUA_OK)
        return std::nullopt;
    const char* const said = lua_tostring(state.get(), -1);
    return std::string(said ? said : tr("script_syntax.no_script"));
}

} // namespace starspeed::studio
