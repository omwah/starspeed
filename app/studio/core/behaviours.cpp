#include "studio/core/behaviours.h"

#include "games/common/script/builtin_scripts.h"
#include "games/common/script/fleet_ships_told.h"
#include "games/common/script/lua_store.h"
#include "script/lua_runtime.h"
#include "studio/core/command_table.h"
#include "studio/core/ship_facts.h"

#include <algorithm>
#include <lauxlib.h>
#include <lua.h>
#include <string_view>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// Asks the library about every people of `asked()` and gives what it says to `answer`.
constexpr std::string_view judge = R"lua(
local B = require("starspeed.behaviours")
local ss = starspeed

local function sorted(names)
  local out = {}
  for name in pairs(names) do out[#out + 1] = name end
  table.sort(out)
  return out
end

-- The ships with another behaviour for `kind`.
local function with(ships, kind, name, version, values)
  local out = {}
  for one, its in pairs(ships) do out[one] = its end
  out[kind] = {}
  for field, value in pairs(ships[kind]) do out[kind][field] = value end
  out[kind].behaviour = { name = name, version = version, values = values }
  return out
end

-- What must be said for the ship to have the behaviour, because there are several to choose from: the first that will do.
-- Else why it cannot have it.
local function could(people, ships, kind, def)
  local choices = { {} }
  for _, p in ipairs(def.params or {}) do
    local there = {}
    if p.type == "weapon" then
      there = sorted(ships[kind].weapons)
    elseif p.type == "ship" then
      for _, other in ipairs(sorted(ships)) do
        if other ~= kind then there[#there + 1] = other end
      end
    end
    if #there > 1 then
      local more = {}
      for _, one in ipairs(there) do
        for _, before in ipairs(choices) do
          if #more < 64 then
            local values = { [p.name] = one }
            for name, value in pairs(before) do values[name] = value end
            more[#more + 1] = values
          end
        end
      end
      choices = more
    end
  end
  local first, lack
  for _, values in ipairs(choices) do
    local _, wrong, lacks = B.fit_each(people, with(ships, kind, def.name, def.version, values))
    if not wrong[kind] then return values end
    if not first then first, lack = wrong[kind], lacks[kind] end
  end
  return nil, first, lack
end

B.build(ss.built())
local out = {}
for people, ships in pairs(ss.asked()) do
  local fitted, wrong = B.fit_each(people, ships)
  local told = { can = {}, ships = {}, wrong = wrong }
  for kind, its in pairs(fitted) do
    local values = {}
    for name, value in pairs(its.values) do values[name] = value end
    told.ships[kind] = { name = its.def.name, version = its.def.version, values = values,
      notes = B.notes(its.def, its.values, ships[kind], ss.player(people), ss.ship_speed()) }
  end
  for kind in pairs(ships) do
    local can = {}
    for k, def in ipairs(ss.registered_here()) do
      local one = B.registered[def.name .. "@" .. def.version]
      local values, no, lacks = could(people, ships, kind, one)
      can[k] = { name = one.name, version = one.version, values = values, why = no, lacks = lacks }
    end
    told.can[kind] = can
  end
  out[people] = told
end
ss.answer(out)
)lua";

/// Runs with the library: keeps what is told of each behaviour as it is registered.
constexpr std::string_view listener = R"lua(
local all, ss = {}, starspeed
function ss.tell_behaviour(def)
  local one = { name = def.name, version = def.version, title = def.title, about = def.about, needs = def.needs or {},
    params = {}, odd = def.odd }
  for k, p in ipairs(def.params or {}) do
    one.params[k] = { name = p.name, type = p.type, title = p.title, about = p.about, default = p.default, min = p.min,
      max = p.max, unit = p.unit, around = p.around, choices = p.choices }
  end
  all[#all + 1] = one
end
function ss.registered_here() return all end
)lua";

/// (A table with nothing in it is a list and an object to Lua.)
void made(json& holder, const char* name, json kind) {
    if (!holder.contains(name) || holder[name].empty())
        holder[name] = std::move(kind);
}

} // namespace

bool flown_by_behaviours(const games::combat::fleet_people& people) {
    return std::ranges::any_of(people.ships,
                               [](const auto& one) { return one.second.behaviour.has_value(); });
}

core::result<json> read_behaviours(const project& pack, const held_game& game,
                                   const games::combat::fleet_ships& ships) {
    auto asked = nlohmann::json::object();
    for (const auto& [name, people] : ships.peoples)
        if (flown_by_behaviours(people))
            asked[name] = games::script::fleet_ships_told(people);
    json out{{"behaviours", json::array()}, {"peoples", json::object()}, {"unread", json::array()}};
    const auto files = [&] {
        std::vector<std::string> found;
        for (const auto& path : pack.files()) {
            constexpr std::string_view folder = "scripts/behaviours/", ending = ".lua";
            if (path.starts_with(folder) && path.ends_with(ending) &&
                path.find('/', folder.size()) == std::string::npos)
                found.push_back(path.substr(0, path.size() - ending.size()));
        }
        return found;
    }();
    if (files.empty() && asked.empty() && ships.behaviours.empty())
        return out;

    starspeed::script::runtime_services services;
    services.read = [&pack](std::string_view, std::string_view path) -> core::result<std::string> {
        return text_of(pack, std::string(path));
    };
    services.log = [](std::string_view, std::string_view) {};
    services.carried = [](std::string_view path) -> core::result<std::string> {
        if (path == "starspeed/studio_listener.lua")
            return std::string(listener);
        if (path == "starspeed/studio_judge.lua")
            return std::string(judge);
        const auto carried = games::script::builtin_script(path);
        if (carried.empty())
            return core::fail(core::errc::not_found, "no such script of the program's");
        return std::string(carried);
    };
    starspeed::script::lua_runtime runtime(std::move(services));
    auto& mod = runtime.open("studio");
    mod.define("asked", [&asked](lua_State* l) {
        games::script::push_json(l, asked);
        return 1;
    });
    mod.define("built", [&](lua_State* l) {
        games::script::push_json(
            l, games::script::built_behaviours_told(ships.behaviours,
                                                    game.data().fight_numbers.damage_per_hull));
        return 1;
    });
    // (The player's ship by the numbers a people's are written in: at a pace of 100, where they
    // are flown at the fights'.)
    const auto& world = game.data().fight_world;
    const auto own = new_ship(game);
    const int top = own ? ship_comes_to(game, *own).value("top_speed", 0) : 0;
    mod.define("player", [&](lua_State* l) {
        const auto people = ships.peoples.find(luaL_checkstring(l, 1));
        const bool paced = people == ships.peoples.end() || people->second.paced;
        nlohmann::json told{{"radius", game.data().fight_numbers.player_radius}};
        if (top > 0)
            told["top_speed"] =
                paced && world.pace_percent > 0 ? top * 100 / world.pace_percent : top;
        games::script::push_json(l, told);
        return 1;
    });
    mod.define("ship_speed", [&world](lua_State* l) {
        lua_pushinteger(l, world.ship_speed_percent);
        return 1;
    });
    std::string untold;
    mod.define("answer", [&](lua_State* l) {
        for (const char* const what : {"behaviours", "peoples"}) {
            if (what == std::string_view("behaviours")) {
                mod.push_program_table();
                lua_getfield(l, -1, "registered_here");
                lua_call(l, 0, 1);
            } else {
                lua_pushvalue(l, 1);
            }
            const auto told = games::script::store_to_json(l, -1, false);
            if (told)
                out[what] = *told;
            else
                untold = told.error();
        }
        return 0;
    });
    const auto fail = [](const std::string& what, const starspeed::script::script_error& why) {
        return core::fail(core::errc::invalid, what + " Lua says: " + why.message);
    };
    for (const char* const own : {"starspeed.studio_listener", "starspeed.behaviours"})
        if (const auto ran = runtime.run_required(mod, own); !ran)
            return fail("The program's own library of behaviours cannot be read.", ran.error());
    for (const auto& file : files) {
        std::string name = file;
        std::ranges::replace(name, '/', '.');
        // (What the other files have is told all the same.)
        if (const auto ran = runtime.run_required(mod, name); !ran)
            out["unread"].push_back("The studio cannot read the behaviours of " + file +
                                    ".lua. A file there may only register behaviours with "
                                    "starspeed.register_behaviour. Lua says: " +
                                    ran.error().message);
    }
    if (const auto ran = runtime.run_required(mod, "starspeed.studio_judge"); !ran)
        return fail("The behaviours of the pack's ships cannot be judged.", ran.error());
    if (!untold.empty())
        return core::fail(core::errc::invalid,
                          "The behaviours of the pack's ships cannot be told, because " + untold);
    if (out["behaviours"].empty())
        out["behaviours"] = json::array();
    if (out["peoples"].empty())
        out["peoples"] = json::object();
    for (auto& one : out["behaviours"]) {
        made(one, "needs", json::array());
        made(one, "params", json::array());
        if (one["name"].get_ref<const std::string&>().starts_with(games::combat::built_prefix))
            made(one, "odd", json::array());
    }
    for (auto& [name, people] : out["peoples"].items()) {
        made(people, "ships", json::object());
        made(people, "wrong", json::object());
        for (auto& [kind, ship] : people["ships"].items()) {
            made(ship, "values", json::object());
            made(ship, "notes", json::array());
        }
        for (auto& [kind, all] : people["can"].items()) {
            if (all.empty())
                all = json::array();
            for (auto& one : all)
                if (!one.contains("why"))
                    made(one, "values", json::object());
        }
    }
    return out;
}

const json* behaviour_of(const json& behaviours, const std::string& name, int version) {
    const json* found = nullptr;
    for (const auto& one : behaviours)
        if (one["name"] == name && (version == 0 || one["version"] == version) &&
            (!found || one["version"].get<int>() > (*found)["version"].get<int>()))
            found = &one;
    return found;
}

std::string unread_words(const json& reading) {
    std::string out;
    for (const auto& one : reading["unread"])
        out += " " + one.get<std::string>();
    return out;
}

std::vector<std::string> needs_words(const json& behaviour) {
    std::vector<std::string> out;
    const auto needs = [&](const char* need) {
        return std::ranges::find(behaviour["needs"], need) != behaviour["needs"].end();
    };
    if (needs("thrust"))
        out.emplace_back("It needs a ship with engines: a top_speed and an accel above 0.");
    else if (needs("engines"))
        out.emplace_back("It needs a ship with engines: a top_speed above 0.");
    if (needs("turning"))
        out.emplace_back("It needs a ship that can turn: a turn_rate above 0.");
    for (const auto& param : behaviour["params"]) {
        if (param["type"] == "weapon")
            out.emplace_back("It needs a ship with a weapon.");
        else if (param["type"] == "ship")
            out.emplace_back("It needs another kind of ship of the same people, to go with.");
    }
    return out;
}

} // namespace starspeed::studio
