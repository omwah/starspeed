#pragma once
// A colour as a script gives it.

#include "games/common/script/lua_store.h"
#include "games/common/sequence/front_json.h"

#include <cmath>
#include <lua.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::script {

/// The colour the value at `index` is, as a layout holds one (ui/colour_places.h): a palette entry,
/// {red, green, blue} or one of `names` (see `sequence::colour_of`). None if it is no colour: `why`
/// says, for the key `key`, what is.
inline std::optional<int> colour_at(lua_State* l, int index, std::string_view key,
                                    const ui::colour_names* names, std::string& why) {
    const int type = lua_type(l, index);
    int whole = 0;
    const lua_Integer entry = type == LUA_TNUMBER ? lua_tointegerx(l, index, &whole) : 0;
    nlohmann::json given;
    if (type == LUA_TSTRING)
        given = lua_tostring(l, index);
    else if (whole)
        given = entry;
    else if (type == LUA_TTABLE)
        given = store_to_json(l, index, false).value_or(nlohmann::json());
    // (A whole number a script worked out, as 480 / 2, is one however Lua holds it.)
    if (given.is_array())
        for (auto& part : given)
            if (part.is_number_float() && part.get<double>() >= 0 && part.get<double>() <= 255 &&
                std::floor(part.get<double>()) == part.get<double>())
                part = static_cast<int>(part.get<double>());
    return sequence::colour_of(given, key, 0, names, why);
}

} // namespace starspeed::games::script
