#include "studio/core/movements.h"

#include "core/script_watch.h"
#include "games/common/script/builtin_scripts.h"
#include "script/lua_runtime.h"
#include "studio/core/command_table.h"
#include "studio/core/strings.h"

#include <cstdint>
#include <lauxlib.h>
#include <lua.h>
#include <string>
#include <string_view>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// The field `name` of the table at `index` as a value of JSON (null: not there).
json field_of(lua_State* l, int index, const char* name) {
    index = lua_absindex(l, index);
    lua_pushstring(l, name);
    lua_rawget(l, index);
    json out;
    if (lua_type(l, -1) == LUA_TSTRING)
        out = lua_tostring(l, -1);
    else if (lua_isinteger(l, -1))
        out = static_cast<std::int64_t>(lua_tointeger(l, -1));
    else if (lua_type(l, -1) == LUA_TNUMBER)
        out = lua_tonumber(l, -1);
    else if (lua_type(l, -1) == LUA_TBOOLEAN)
        out = lua_toboolean(l, -1) != 0;
    lua_pop(l, 1);
    return out;
}

/// The movement of the table given, without what it runs.
json movement_at(lua_State* l, int index) {
    json out{{"name", field_of(l, index, "name")},
             {"version", field_of(l, index, "version")},
             {"title", field_of(l, index, "title")},
             {"moves", field_of(l, index, "moves")},
             {"params", json::array()}};
    if (!out["moves"].is_string())
        out["moves"] = "body";
    if (!out["title"].is_string())
        out["title"] = out["name"];
    lua_pushliteral(l, "params");
    lua_rawget(l, index);
    if (lua_istable(l, -1)) {
        const auto count = static_cast<lua_Integer>(lua_rawlen(l, -1));
        for (lua_Integer i = 1; i <= count; ++i) {
            lua_rawgeti(l, -1, i);
            if (lua_istable(l, -1)) {
                json param;
                for (const char* key : {"name", "type", "default", "min", "max", "optional"})
                    if (auto held = field_of(l, -1, key); !held.is_null())
                        param[key] = std::move(held);
                // (A point's or a place's default may be three numbers.)
                lua_pushliteral(l, "default");
                lua_rawget(l, -2);
                if (lua_istable(l, -1) && lua_rawlen(l, -1) == 3) {
                    json three = json::array();
                    for (lua_Integer k = 1; k <= 3; ++k) {
                        lua_rawgeti(l, -1, k);
                        three.push_back(static_cast<std::int64_t>(lua_tointeger(l, -1)));
                        lua_pop(l, 1);
                    }
                    param["default"] = std::move(three);
                }
                lua_pop(l, 1);
                lua_pushliteral(l, "choices");
                lua_rawget(l, -2);
                if (lua_istable(l, -1)) {
                    const auto choices = static_cast<lua_Integer>(lua_rawlen(l, -1));
                    for (lua_Integer k = 1; k <= choices; ++k) {
                        lua_rawgeti(l, -1, k);
                        if (lua_type(l, -1) == LUA_TSTRING)
                            param["choices"].push_back(lua_tostring(l, -1));
                        lua_pop(l, 1);
                    }
                }
                lua_pop(l, 1);
                out["params"].push_back(std::move(param));
            }
            lua_pop(l, 1);
        }
    }
    lua_pop(l, 1);
    return out;
}

} // namespace

core::result<json> movement_list(const project& pack) {
    json out = json::array();
    std::string logged;
    starspeed::script::runtime_services services;
    services.read = [&pack](std::string_view, std::string_view path) -> core::result<std::string> {
        return text_of(pack, std::string(path));
    };
    services.log = [&logged](std::string_view, std::string_view line) {
        logged += std::string(line) + "\n";
    };
    services.carried = [](std::string_view path) -> core::result<std::string> {
        const auto carried = games::script::builtin_script(path);
        if (carried.empty())
            return core::fail(core::errc::not_found, tr("movements.no_such_script_programs"));
        return std::string(carried);
    };
    // (A movement's file that never ends is a fault to tell of, and holds up nothing.)
    starspeed::script::lua_runtime runtime(std::move(services),
                                           {.instructions_for_tool = core::tool_script_limit()});
    auto& mod = runtime.open("studio");
    mod.define("tell_movement", [&out](lua_State* l) {
        luaL_checktype(l, 1, LUA_TTABLE);
        out.push_back(movement_at(l, 1));
        return 0;
    });
    if (const auto ran = runtime.run_required(mod, "starspeed.movements"); !ran)
        return core::fail(core::errc::invalid, tr("movements.programs_own_movements_cannot_read",
                                                  {ran.error().message}));
    for (const auto& path : pack.files()) {
        constexpr std::string_view folder = "scripts/movements/", ending = ".lua";
        if (!path.starts_with(folder) || !path.ends_with(ending) ||
            path.find('/', folder.size()) != std::string::npos)
            continue;
        const std::string name =
            "scripts.movements." +
            path.substr(folder.size(), path.size() - folder.size() - ending.size());
        if (const auto ran = runtime.run_required(mod, name); !ran)
            return core::fail(core::errc::invalid, tr("movements.studio_cannot_read_movements_file",
                                                      {path, ran.error().message}));
    }
    return out;
}

json first_values(const json& movement, const json& set, const std::string& body) {
    std::int64_t at[3] = {0, 0, 0};
    std::string other = body;
    for (const auto& one : set.value("bodies", json::array())) {
        const auto id = one.value("id", std::string());
        if (id != body && other == body)
            other = id;
        if (id == body && one.contains("at") && one["at"].is_array() && one["at"].size() == 3)
            for (std::size_t k = 0; k < 3; ++k)
                at[k] = one["at"][k].get<std::int64_t>();
    }
    json out = json::object();
    for (const auto& param : movement["params"]) {
        if (param.contains("default") || param.value("optional", false))
            continue;
        const std::string name = param["name"], kind = param["type"];
        if (kind == "body")
            out[name] = other;
        else if (kind == "flag")
            out[name] = false;
        else if (kind == "number")
            out[name] = param.value("min", json(std::int64_t{0}));
        else if (name == "offset")
            out[name] = json::array({300, 0, 0});
        else if (name == "past")
            out[name] = json::array({at[0] + 400, at[1] + 1200, at[2]});
        else
            out[name] = json::array({at[0], at[1] + 2400, at[2]});
    }
    return out;
}

} // namespace starspeed::studio
