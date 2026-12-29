#pragma once
/// The structs of hooks/hook_points.h as Lua values and back. Both ways go raw, so that no code of
/// a mod's runs.
#include "core/words.h"

#include <array>
#include <cstdint>
#include <lua.h>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace starspeed::games::script {

template <class T> void push_value(lua_State* l, const T& value);
/// Reads the value on the top of the stack into `out`, or says in `why` which part of it will not
/// do.
template <class T> bool read_value(lua_State* l, T& out, std::string& why);

/// How long a list a mod answers with may be.
inline constexpr lua_Unsigned longest_list = 4096;
/// And how long a string.
inline constexpr std::size_t longest_string = 4096;

namespace detail {
template <class T> struct is_list : std::false_type {};
template <class T> struct is_list<std::vector<T>> : std::true_type {};
template <class T> struct is_tuple_of : std::false_type {};
template <class T, std::size_t N> struct is_tuple_of<std::array<T, N>> : std::true_type {};
} // namespace detail

template <class T> void push_value(lua_State* l, const T& value) {
    if constexpr (std::is_same_v<T, bool>) {
        lua_pushboolean(l, value ? 1 : 0);
    } else if constexpr (std::is_integral_v<T>) {
        lua_pushinteger(l, static_cast<lua_Integer>(value));
    } else if constexpr (std::is_same_v<T, std::string>) {
        lua_pushlstring(l, value.data(), value.size());
    } else if constexpr (detail::is_list<T>::value || detail::is_tuple_of<T>::value) {
        lua_createtable(l, static_cast<int>(value.size()), 0);
        for (std::size_t i = 0; i < value.size(); ++i) {
            push_value(l, value[i]);
            lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
        }
    } else {
        lua_newtable(l);
        T::fields(value, [l](const char* name, const auto& field) {
            lua_pushstring(l, name);
            push_value(l, field);
            lua_rawset(l, -3);
        });
    }
}

template <class T> bool read_value(lua_State* l, T& out, std::string& why) {
    if constexpr (std::is_same_v<T, bool>) {
        if (!lua_isboolean(l, -1)) {
            why = core::tr("lua_values.not_true_false");
            return false;
        }
        out = lua_toboolean(l, -1) != 0;
    } else if constexpr (std::is_integral_v<T>) {
        int whole = 0;
        const lua_Integer n = lua_type(l, -1) == LUA_TNUMBER ? lua_tointegerx(l, -1, &whole) : 0;
        if (!whole || !std::in_range<T>(n)) {
            why = core::tr("lua_values.not_whole_number_range");
            return false;
        }
        out = static_cast<T>(n);
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (lua_type(l, -1) != LUA_TSTRING) {
            why = core::tr("lua_values.not_string");
            return false;
        }
        std::size_t size = 0;
        const char* const text = lua_tolstring(l, -1, &size);
        if (size > longest_string) {
            why = core::tr("lua_values.too_long_string");
            return false;
        }
        out.assign(text, size);
    } else {
        if (!lua_istable(l, -1)) {
            why = core::tr("lua_values.not_table");
            return false;
        }
        if (!lua_checkstack(l, 4)) {
            why = core::tr("lua_values.nested_too_deep");
            return false;
        }
        const auto element = [l, &why](lua_Integer i, auto& place) {
            lua_rawgeti(l, -1, i);
            const bool good = read_value(l, place, why);
            lua_pop(l, 1);
            if (!good)
                why = "[" + std::to_string(i) + "] " + why;
            return good;
        };
        if constexpr (detail::is_list<T>::value) {
            const lua_Unsigned size = lua_rawlen(l, -1);
            if (size > longest_list) {
                why = core::tr("lua_values.too_long_list");
                return false;
            }
            out.assign(static_cast<std::size_t>(size), {});
            for (std::size_t i = 0; i < out.size(); ++i)
                if (!element(static_cast<lua_Integer>(i) + 1, out[i]))
                    return false;
        } else if constexpr (detail::is_tuple_of<T>::value) {
            for (std::size_t i = 0; i < out.size(); ++i)
                if (!element(static_cast<lua_Integer>(i) + 1, out[i]))
                    return false;
        } else {
            bool good = true;
            T::fields(out, [l, &why, &good](const char* name, auto& field) {
                if (!good)
                    return;
                lua_pushstring(l, name);
                lua_rawget(l, -2);
                if constexpr (requires { T::may_lack(std::string_view()); })
                    if (lua_isnil(l, -1) && T::may_lack(name)) {
                        lua_pop(l, 1);
                        return;
                    }
                good = read_value(l, field, why);
                lua_pop(l, 1);
                if (!good)
                    why = "." + std::string(name) + " " + why;
            });
            return good;
        }
    }
    return true;
}

} // namespace starspeed::games::script
