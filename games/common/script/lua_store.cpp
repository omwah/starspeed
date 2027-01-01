#include "games/common/script/lua_store.h"

#include "core/words.h"
#include "games/common/supply/pack_data.h"

// (Lua is built here as C++: its headers are included as they are.)
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <lauxlib.h>
#include <lua.h>
#include <map>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::script {

namespace {

using json = nlohmann::json;

constexpr int deepest = 64;                           ///< tables inside tables
static_assert(supply::deepest_data <= deepest, "a data file is given whole");
constexpr std::size_t most_values = 200'000;          ///< in a whole store
constexpr std::size_t most_text = 8u * 1024u * 1024u; ///< bytes of strings in a whole store

/// Whether `text` is UTF-8, which is what a saved game can hold.
bool is_text(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        const int more = first < 0x80                     ? 0
                         : first >= 0xC2 && first <= 0xDF ? 1
                         : first >= 0xE0 && first <= 0xEF ? 2
                         : first >= 0xF0 && first <= 0xF4 ? 3
                                                          : -1;
        if (more < 0 || i + static_cast<std::size_t>(more) >= text.size())
            return false;
        std::uint32_t code = more == 0 ? first : first & (0x3Fu >> more);
        for (int k = 1; k <= more; ++k) {
            const auto next = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if ((next & 0xC0) != 0x80)
                return false;
            code = (code << 6) | (next & 0x3Fu);
        }
        if ((more == 2 && (code < 0x800 || (code >= 0xD800 && code <= 0xDFFF))) ||
            (more == 3 && (code < 0x10000 || code > 0x10FFFF)))
            return false;
        i += static_cast<std::size_t>(more) + 1;
    }
    return true;
}

struct reader {
    lua_State* l;
    std::set<const void*> open; ///< the tables being read, to find one inside itself
    std::size_t values = 0, text = 0;
    bool as_store = true; ///< what a saved game can hold; else a copy from one script to another
    copy_budget* budget = nullptr;
    std::vector<int>* functions = nullptr; ///< those met, by their references

    bool charge(std::size_t bytes) {
        if (!budget)
            return true;
        if (bytes > budget->left) {
            budget->spent = true;
            return false;
        }
        budget->left -= bytes;
        return true;
    }

    std::expected<std::string, std::string> string(int index) {
        std::size_t size = 0;
        const char* const bytes = lua_tolstring(l, index, &size);
        text += size;
        if (!charge(size))
            return std::unexpected(core::tr("lua_store.more_than_may_copied"));
        if (as_store && text > most_text)
            return std::unexpected(core::tr("lua_store.holds_too_much_text"));
        if (as_store && !is_text({bytes, size}))
            return std::unexpected(core::tr("lua_store.holds_string_not_utf_8"));
        return std::string(bytes, size);
    }

    std::expected<json, std::string> value(int index, int depth) {
        if (++values > most_values && as_store)
            return std::unexpected(core::tr("lua_store.holds_too_many_values"));
        if (!charge(16))
            return std::unexpected(core::tr("lua_store.more_than_may_copied"));
        switch (lua_type(l, index)) {
        case LUA_TBOOLEAN:
            return json(lua_toboolean(l, index) != 0);
        case LUA_TNUMBER: {
            if (lua_isinteger(l, index))
                return json(static_cast<std::int64_t>(lua_tointeger(l, index)));
            const double number = lua_tonumber(l, index);
            if (!std::isfinite(number))
                return std::unexpected(core::tr("lua_store.holds_number_not_finite"));
            return json(number);
        }
        case LUA_TSTRING: {
            auto read = string(index);
            if (!read)
                return std::unexpected(read.error());
            return json(std::move(*read));
        }
        case LUA_TTABLE:
            return table(lua_absindex(l, index), depth);
        case LUA_TFUNCTION:
            if (functions) {
                lua_pushvalue(l, index);
                functions->push_back(luaL_ref(l, LUA_REGISTRYINDEX));
                return json{{"#function", functions->size() - 1}};
            }
            [[fallthrough]];
        default:
            return std::unexpected(core::tr("lua_store.holds", {luaL_typename(l, index)}));
        }
    }

    std::expected<json, std::string> table(int index, int depth) {
        if (depth >= deepest || !lua_checkstack(l, 8))
            return std::unexpected(core::tr("lua_store.tables_go_too_deep"));
        const void* const self = lua_topointer(l, index);
        if (!open.insert(self).second)
            return std::unexpected(core::tr("lua_store.holds_table_inside_itself"));
        // By key, so that what is written does not follow the order the table is walked in.
        std::map<lua_Integer, json> numbered;
        std::map<std::string, json> named;
        lua_pushnil(l);
        while (lua_next(l, index) != 0) {
            auto held = value(-1, depth + 1);
            if (!held)
                return std::unexpected(held.error());
            if (lua_type(l, -2) == LUA_TNUMBER && lua_isinteger(l, -2)) {
                numbered.emplace(lua_tointeger(l, -2), std::move(*held));
            } else if (lua_type(l, -2) == LUA_TSTRING) {
                auto key = string(-2);
                if (!key)
                    return std::unexpected(key.error());
                if (key->starts_with('#'))
                    key->insert(0, 1, '#');
                named.emplace(std::move(*key), std::move(*held));
            } else {
                return std::unexpected(core::tr("lua_store.holds_key_neither_string_nor"));
            }
            lua_pop(l, 1);
        }
        open.erase(self);
        if (named.empty() && !numbered.empty() && numbered.begin()->first == 1 &&
            numbered.rbegin()->first == static_cast<lua_Integer>(numbered.size())) {
            json out = json::array();
            for (auto& [key, held] : numbered)
                out.push_back(std::move(held));
            return out;
        }
        json out = json::object();
        for (auto& [key, held] : named)
            out[key] = std::move(held);
        for (auto& [key, held] : numbered)
            out["#" + std::to_string(key)] = std::move(held);
        return out;
    }
};

void push(lua_State* l, const json& value, int depth, bool as_store);

/// Puts what `value` holds into the table at the top of the stack.
void fill(lua_State* l, const json& value, int depth, bool as_store) {
    if (value.is_array()) {
        lua_Integer at = 0;
        for (const auto& held : value) {
            push(l, held, depth + 1, as_store);
            lua_rawseti(l, -2, ++at);
        }
    } else if (value.is_object()) {
        for (const auto& [name, held] : value.items()) {
            std::string_view key = name;
            lua_Integer number = 0;
            bool numbered = false;
            if (!as_store) {
                // (the text it is)
            } else if (key.starts_with("##")) {
                key.remove_prefix(1);
            } else if (key.starts_with('#')) {
                const auto read = std::from_chars(key.data() + 1, key.data() + key.size(), number);
                numbered = read.ec == std::errc() && read.ptr == key.data() + key.size();
            }
            if (numbered)
                lua_pushinteger(l, number);
            else
                lua_pushlstring(l, key.data(), key.size());
            push(l, held, depth + 1, as_store);
            lua_rawset(l, -3);
        }
    }
}

void push(lua_State* l, const json& value, int depth, bool as_store) {
    if (value.is_boolean()) {
        lua_pushboolean(l, value.get<bool>() ? 1 : 0);
    } else if (value.is_number_integer() &&
               !(value.is_number_unsigned() && value.get<std::uint64_t>() > INT64_MAX)) {
        lua_pushinteger(l, value.get<std::int64_t>());
    } else if (value.is_number()) {
        lua_pushnumber(l, value.get<double>());
    } else if (value.is_string()) {
        const auto& text = value.get_ref<const std::string&>();
        lua_pushlstring(l, text.data(), text.size());
    } else if ((value.is_array() || value.is_object()) && depth < deepest && lua_checkstack(l, 8)) {
        lua_newtable(l);
        fill(l, value, depth, as_store);
    } else {
        lua_pushnil(l);
    }
}

} // namespace

std::expected<json, std::string> store_to_json(lua_State* l, int index, bool as_store,
                                               copy_budget* budget, std::vector<int>* functions) {
    const int top = lua_gettop(l);
    reader read{l, {}, 0, 0, as_store, budget, functions};
    auto out = read.value(index, 0);
    lua_settop(l, top);
    return out;
}

void push_json(lua_State* l, const json& value, bool as_store) {
    luaL_checkstack(l, 8, nullptr);
    push(l, value, 0, as_store);
}

void store_from_json(lua_State* l, int index, const json& value) {
    index = lua_absindex(l, index);
    // (A field that is there may be cleared while the table is walked.)
    lua_pushnil(l);
    while (lua_next(l, index) != 0) {
        lua_pop(l, 1);
        lua_pushvalue(l, -1);
        lua_pushnil(l);
        lua_rawset(l, index);
    }
    lua_pushvalue(l, index);
    fill(l, value, 0, true);
    lua_pop(l, 1);
}

} // namespace starspeed::games::script
