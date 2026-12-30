#pragma once
/// Reading what a script gives a call of the program's: the keys of its table, and its fields as
/// whole numbers, words, true or false, or JSON; each raises an error in the script naming the
/// call where the value is wrong. (Shared by the calls of 3D scenes and of rooms.)
#include "core/words.h"
#include "games/common/script/lua_store.h"
#include "games/common/sequence/front_json.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <lauxlib.h>
#include <lua.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::script::args {

/// Raises an error where the table at `index` has a key not in `known`.
inline void only_keys(lua_State* l, int index, std::initializer_list<std::string_view> known,
                      const char* call) {
    index = lua_absindex(l, index);
    lua_pushnil(l);
    while (lua_next(l, index) != 0) {
        lua_pop(l, 1);
        if (lua_type(l, -1) != LUA_TSTRING ||
            std::ranges::find(known, std::string_view(lua_tostring(l, -1))) == known.end()) {
            if (lua_type(l, -1) == LUA_TSTRING)
                starspeed::script::lua_fail(l, "lua_args.there_nothing_called",
                                            {call, lua_tostring(l, -1)});
            starspeed::script::lua_fail(l, "lua_args.tables_keys_names", {call});
        }
    }
}

/// Pushes the field `name` of the table at `index`, read raw; its type.
inline int field(lua_State* l, int index, const char* name) {
    index = lua_absindex(l, index);
    lua_pushstring(l, name);
    return lua_rawget(l, index);
}

inline std::optional<std::int64_t> whole_field(lua_State* l, int index, const char* name,
                                               std::int64_t low, std::int64_t high,
                                               const char* call) {
    const int type = field(l, index, name);
    if (type == LUA_TNIL) {
        lua_pop(l, 1);
        return std::nullopt;
    }
    int whole = 0;
    const lua_Integer value = lua_tointegerx(l, -1, &whole);
    lua_pop(l, 1);
    if (type != LUA_TNUMBER || !whole || value < low || value > high)
        starspeed::script::lua_fail(l, "lua_args.must_whole_number_from", {call, name, low, high});
    return value;
}

inline std::optional<std::string> string_field(lua_State* l, int index, const char* name,
                                               const char* call) {
    const int type = field(l, index, name);
    if (type == LUA_TNIL) {
        lua_pop(l, 1);
        return std::nullopt;
    }
    if (type != LUA_TSTRING && type != LUA_TNUMBER)
        starspeed::script::lua_fail(l, "lua_args.must_words", {call, name});
    std::size_t size = 0;
    lua_pushvalue(l, -1);
    const char* const text = lua_tolstring(l, -1, &size);
    std::string out(text, size);
    lua_pop(l, 2);
    return out;
}

inline std::optional<bool> flag_field(lua_State* l, int index, const char* name, const char* call) {
    const int type = field(l, index, name);
    const bool value = lua_toboolean(l, -1) != 0;
    lua_pop(l, 1);
    if (type == LUA_TNIL)
        return std::nullopt;
    if (type != LUA_TBOOLEAN)
        starspeed::script::lua_fail(l, "lua_args.must_true_false", {call, name});
    return value;
}

/// A table at `index` as JSON, for the set file's own reader.
inline nlohmann::json json_at(lua_State* l, int index, const char* call) {
    auto copied = store_to_json(l, index, false);
    if (!copied)
        luaL_error(l, "%s: %s", call, copied.error().c_str());
    return std::move(*copied);
}

/// The colour of the table at `index` at `name`, as a layout holds one (ui/colour_places.h): a
/// palette entry, {red, green, blue} or one of `names` (see `sequence::colour_of`).
inline std::optional<int> colour_field(lua_State* l, int index, const char* name,
                                       const ui::colour_names* names, const char* call) {
    if (field(l, index, name) == LUA_TNIL) {
        lua_pop(l, 1);
        return std::nullopt;
    }
    std::optional<int> read;
    {
        std::string why;
        const int type = lua_type(l, -1);
        int whole = 0;
        const lua_Integer entry = type == LUA_TNUMBER ? lua_tointegerx(l, -1, &whole) : 0;
        auto given = type == LUA_TSTRING  ? nlohmann::json(lua_tostring(l, -1))
                     : whole              ? nlohmann::json(entry)
                     : type == LUA_TTABLE ? json_at(l, -1, call)
                                          : nlohmann::json();
        // (A whole number a script worked out, as 480 / 2, is one however Lua holds it.)
        if (given.is_array())
            for (auto& part : given)
                if (part.is_number_float() && part.get<double>() >= 0 &&
                    part.get<double>() <= 255 &&
                    std::floor(part.get<double>()) == part.get<double>())
                    part = static_cast<int>(part.get<double>());
        read = sequence::colour_of(given, name, 0, names, why);
        if (!read) {
            luaL_where(l, 1);
            lua_pushfstring(l, "%s: %s", call, why.c_str());
            lua_concat(l, 2);
        }
    }
    if (!read)
        lua_error(l);
    lua_pop(l, 1);
    return read;
}

} // namespace starspeed::games::script::args
