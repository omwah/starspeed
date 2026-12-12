#include "games/common/script/lua_mod_loader.h"

#include "games/common/combat/species_makers.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/traits.h"
#include "games/common/old_names.h"
#include "games/common/script/lua_hooks.h"
#include "games/common/script/lua_pages.h"
#include "games/common/script/lua_species.h"
#include "games/common/script/lua_store.h"

// (Lua is built here as C++: its headers are included as they are.)
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <lauxlib.h>
#include <lua.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

namespace starspeed::games::script {

namespace {

using starspeed::script::lua_mod;

constexpr int most_actions = 32;  ///< a mod's
constexpr int most_ship_rules = 64;  ///< a mod's
constexpr int most_handlers = 16; ///< a mod's, for one event or one rule
constexpr int most_pages = 32;    ///< a mod's
constexpr int most_lines = 8;     ///< a mod's, in the menus

/// Whether `path` names a file inside a directory it is joined to.
bool stays_inside(std::string_view path) {
    const std::filesystem::path p(path);
    if (p.empty() || p.has_root_path())
        return false;
    for (const auto& part : p)
        if (part == "..")
            return false;
    return path.find('\\') == std::string_view::npos && path.find(':') == std::string_view::npos;
}

// Tables are made with raw access, so that no code of a mod's runs outside a call.
void set(lua_State* l, const char* name, lua_Integer value) {
    lua_pushstring(l, name);
    lua_pushinteger(l, value);
    lua_rawset(l, -3);
}
void set(lua_State* l, const char* name, std::string_view value) {
    lua_pushstring(l, name);
    lua_pushlstring(l, value.data(), value.size());
    lua_rawset(l, -3);
}
void set(lua_State* l, const char* name, bool value) {
    lua_pushstring(l, name);
    lua_pushboolean(l, value ? 1 : 0);
    lua_rawset(l, -3);
}
void set(lua_State* l, const char* name, const std::vector<int>& values) {
    lua_pushstring(l, name);
    lua_createtable(l, static_cast<int>(values.size()), 0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        lua_pushinteger(l, values[i]);
        lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_rawset(l, -3);
}

void set(lua_State* l, const char* name, const std::vector<std::string>& values) {
    lua_pushstring(l, name);
    lua_createtable(l, static_cast<int>(values.size()), 0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        lua_pushlstring(l, values[i].data(), values[i].size());
        lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_rawset(l, -3);
}

// An event as the table a handler is given.
void fill(lua_State* l, const hooks::game_started& e) {
    set(l, "cluster", lua_Integer{e.cluster});
}
void fill(lua_State*, const hooks::game_loaded&) {}
void fill(lua_State*, const hooks::before_save&) {}
void fill(lua_State* l, const hooks::leg_flown& e) {
    set(l, "time", lua_Integer{e.time});
}
void fill(lua_State* l, const hooks::system_reached& e) {
    set(l, "system", lua_Integer{e.system.value});
}
void fill(lua_State* l, const hooks::before_encounter& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "level", lua_Integer{e.level});
    set(l, "cancelled", e.cancelled);
}
void fill(lua_State* l, const hooks::talk_opened& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "cluster", lua_Integer{e.cluster});
    set(l, "system", lua_Integer{e.system.value});
    set(l, "graph", std::string_view(e.graph));
    set(l, "time", lua_Integer{e.time});
    set(l, "species_name", std::string_view(e.species_name));
    set(l, "system_name", std::string_view(e.system_name));
}
void fill(lua_State* l, const hooks::talk_said& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "graph", std::string_view(e.graph));
    set(l, "state", std::string_view(e.state));
    set(l, "node", lua_Integer{e.node});
    set(l, "text", std::string_view(e.text));
    set(l, "words", e.words);
}
void fill(lua_State* l, const hooks::talk_chose& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "graph", std::string_view(e.graph));
    set(l, "state", std::string_view(e.state));
    set(l, "option", lua_Integer{e.option});
    set(l, "text_id", lua_Integer{e.text_id});
    set(l, "text", std::string_view(e.text));
}
void fill(lua_State* l, const hooks::talk_action& e) {
    set(l, "name", std::string_view(e.name));
    set(l, "arg", std::string_view(e.arg));
}
void fill(lua_State* l, const hooks::talk_closed& e) {
    set(l, "species", lua_Integer{e.species});
}
void fill(lua_State* l, const hooks::fight_started& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "level", lua_Integer{e.level});
}
void fill(lua_State* l, const hooks::fight_ended& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "level", lua_Integer{e.level});
    set(l, "won", e.won);
}
void fill(lua_State* l, const hooks::trade_completed& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "given", e.given);
    set(l, "received", e.received);
}
void fill(lua_State* l, const hooks::trade_button& e) {
    set(l, "species", lua_Integer{e.species});
    set(l, "action", std::string_view(e.action));
}
void fill(lua_State* l, const hooks::deposit_mined& e) {
    set(l, "system", lua_Integer{e.system.value});
    set(l, "type", lua_Integer{e.type});
}

template <class Event>
void hear(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there, int function) {
    // (The events may outlive the loader, and its mods with it.)
    host.on<Event>([&mod, there = std::move(there), function](Event& e) {
        if (there.expired() || !mod.active())
            return;
        lua_State* const l = mod.state();
        lua_newtable(l);
        fill(l, e);
        lua_rawgeti(l, LUA_REGISTRYINDEX, function);
        lua_pushvalue(l, -2);
        if (const auto ran = mod.call(1, 0); !ran) {
            mod.switch_off(ran.error());
        } else if constexpr (requires { e.cancelled; }) {
            lua_pushliteral(l, "cancelled");
            lua_rawget(l, -2);
            e.cancelled = lua_toboolean(l, -1) != 0;
            lua_pop(l, 1);
        }
        lua_pop(l, 1); // (the table)
    });
}

struct event_name {
    std::string_view name;
    void (*hear)(hooks::mod_host&, lua_mod&, std::weak_ptr<const void>, int);
};
constexpr event_name events[] = {
    {"game_started", &hear<hooks::game_started>},
    {"game_loaded", &hear<hooks::game_loaded>},
    {"before_save", &hear<hooks::before_save>},
    {"leg_flown", &hear<hooks::leg_flown>},
    {"system_reached", &hear<hooks::system_reached>},
    {"before_encounter", &hear<hooks::before_encounter>},
    {"talk_opened", &hear<hooks::talk_opened>},
    {"talk_said", &hear<hooks::talk_said>},
    {"talk_chose", &hear<hooks::talk_chose>},
    {"talk_action", &hear<hooks::talk_action>},
    {"talk_closed", &hear<hooks::talk_closed>},
    {"fight_started", &hear<hooks::fight_started>},
    {"fight_ended", &hear<hooks::fight_ended>},
    {"trade_completed", &hear<hooks::trade_completed>},
    {"trade_button", &hear<hooks::trade_button>},
    {"deposit_mined", &hear<hooks::deposit_mined>},
};

/// The name of a variable as a mod writes it: its own.
std::string own_variable(lua_State* l, const std::string& mod, std::string_view name) {
    const std::string own = "mod." + mod + ".";
    if (name.starts_with(own))
        return std::string(name);
    if (name.starts_with("mod."))
        luaL_error(l, "'%s' is another mod's variable: this mod writes '%s...'",
                   std::string(name).c_str(), own.c_str());
    return own + std::string(name);
}

} // namespace

std::vector<std::string_view> event_names() {
    std::vector<std::string_view> names;
    for (const auto& event : events)
        names.push_back(event.name);
    return names;
}

lua_mod_loader::lua_mod_loader(lua_sources sources, const std::vector<ext::found_mod>& mods)
    : sources_(std::move(sources)),
      runtime_({sources_.stream,
                [this](std::string_view mod, std::string_view path) { return read(mod, path); },
                [this](std::string_view mod, std::string_view line) {
                    if (sources_.log)
                        sources_.log(mod, line);
                    else
                        std::fprintf(stderr, "mod %.*s: %.*s\n", static_cast<int>(mod.size()),
                                     mod.data(), static_cast<int>(line.size()), line.data());
                }}) {
    for (const auto& mod : mods)
        directories_[mod.manifest.id] = mod.dir;
}

core::result<std::string> lua_mod_loader::read(std::string_view mod, std::string_view path) const {
    const auto at = directories_.find(mod);
    if (at == directories_.end() || at->second.empty() || !stays_inside(path))
        return core::fail(core::errc::not_found, "no such file of the mod's");
    const auto file = at->second / std::filesystem::path(path);
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
        return core::fail(core::errc::not_found, "no such file of the mod's");
    // (A link in the mod's directory may not lead out of it.)
    const auto root = std::filesystem::canonical(at->second, error);
    if (error)
        return core::fail(core::errc::io, "the mod's directory cannot be read");
    const auto real = std::filesystem::canonical(file, error);
    if (error ||
        std::mismatch(root.begin(), root.end(), real.begin(), real.end()).first != root.end())
        return core::fail(core::errc::not_found, "no such file of the mod's");
    std::ifstream in(real, std::ios::binary);
    if (!in)
        return core::fail(core::errc::io, "the file cannot be read");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void lua_mod_loader::give_functions(lua_mod& mod, const std::shared_ptr<lua_pages>& pages,
                                    bool says_experimental) {
    // A mod that uses a part that is not settled, and does not say so, is told of it, once a part.
    const auto unsettled = [this, id = mod.id(), says_experimental,
                            told = std::make_shared<std::set<std::string, std::less<>>>()](
                               std::string_view part) {
        if (!says_experimental && told->emplace(part).second && sources_.log)
            sources_.log(
                id, "it uses " + std::string(part) +
                        ", which is experimental: its mod.toml should say 'experimental = true'");
    };
    // How many handlers (by event) and actions the mod has registered: each handler has a call's
    // whole count to itself, so their number is bounded too.
    const auto registered = std::make_shared<std::map<std::string, int, std::less<>>>();
    // The variables of the game being played, and the name the call is about.
    const auto variables = [this](lua_State* l) -> hooks::variable_map& {
        auto* const values = sources_.variables ? sources_.variables() : nullptr;
        if (!values)
            luaL_error(l, "no game is being played");
        return *values;
    };
    const auto name_of = [](lua_State* l) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string_view name(text, size);
        if (const auto now = old_names::variable_now(name))
            luaL_error(l, "'%s' is now '%s'", text, now->c_str());
        return name;
    };
    mod.define("vars.get", [variables, name_of](lua_State* l) {
        const std::string name(name_of(l));
        const auto& values = variables(l);
        const auto it = values.find(name);
        lua_pushinteger(l, it == values.end() ? 0 : it->second);
        return 1;
    });
    // Read-only views of the declared ship and the hold. A socket is named by its bay and its place
    // in the bay from 1: `ss.ship.socket("engine", 1)`; it answers a table of `part` (an item's id,
    // or nil), `working` and `hit`, or nil if there is no such socket.
    mod.define("ship.socket", [this](lua_State* l) {
        const char* const bay = luaL_checkstring(l, 1);
        const lua_Integer index = luaL_checkinteger(l, 2);
        const auto socket = sources_.ship_socket && index >= 1 && index <= 1024
                                ? sources_.ship_socket(bay, static_cast<int>(index) - 1)
                                : std::nullopt;
        if (!socket) {
            lua_pushnil(l);
            return 1;
        }
        lua_createtable(l, 0, 3);
        if (!socket->part.empty()) {
            lua_pushstring(l, socket->part.c_str());
            lua_setfield(l, -2, "part");
        }
        lua_pushboolean(l, socket->working);
        lua_setfield(l, -2, "working");
        lua_pushboolean(l, socket->hit);
        lua_setfield(l, -2, "hit");
        return 1;
    });
    mod.define("hold.count", [this](lua_State* l) {
        const char* const item = luaL_checkstring(l, 1);
        const auto count = sources_.hold_count ? sources_.hold_count(item) : std::nullopt;
        if (!count)
            luaL_error(l, "no game is being played, or the game has no item '%s'", item);
        lua_pushinteger(l, *count);
        return 1;
    });
    mod.define("vars.set", [id = mod.id(), variables, name_of](lua_State* l) {
        const std::string name = own_variable(l, id, name_of(l));
        const lua_Integer value = luaL_checkinteger(l, 2);
        variables(l)[name] = value;
        return 0;
    });
    mod.define("vars.add", [id = mod.id(), variables, name_of](lua_State* l) {
        const std::string name = own_variable(l, id, name_of(l));
        const lua_Integer amount = luaL_checkinteger(l, 2);
        auto& value = variables(l)[name];
        // (As Lua adds: around the ends.)
        value = static_cast<std::int64_t>(static_cast<std::uint64_t>(value) +
                                          static_cast<std::uint64_t>(amount));
        lua_pushinteger(l, value);
        return 1;
    });
    mod.define("register_action", [this, &mod, registered, pages](lua_State* l) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        ui::binding_entry action;
        action.action.assign(text, size);
        luaL_checktype(l, 2, LUA_TTABLE);
        const lua_Unsigned codes = lua_rawlen(l, 2);
        luaL_argcheck(l, codes <= 8, 2, "at most eight codes");
        for (lua_Unsigned i = 1; i <= codes; ++i) {
            luaL_argcheck(l, lua_rawgeti(l, 2, static_cast<lua_Integer>(i)) == LUA_TSTRING, 2,
                          "a code is a string such as \"key:z\"");
            action.codes.emplace_back(lua_tostring(l, -1));
            lua_pop(l, 1);
        }
        static constexpr const char* groups[] = {"fight", "menus", "both", "chart", nullptr};
        action.where = luaL_checkoption(l, 3, nullptr, groups) + 1;
        const std::string opens = lua_isnoneornil(l, 4) ? std::string() : own_page(l, mod.id(), 4);
        if (!opens.empty()) {
            // (A page opens over a cockpit and over the chart, whatever else the action is for.)
            action.opens_page = true;
            action.where = 1 | 4;
        }
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.register_action is for the mod's main chunk");
        const std::string own = "mod." + mod.id() + ".";
        if (!action.action.starts_with(own) || action.action.size() == own.size())
            return luaL_error(l, "'%s': a mod's action is named '%s...'", text, own.c_str());
        action.what = mod.id() + ": " + action.action.substr(own.size());
        int& actions = (*registered)["action"];
        if (actions >= most_actions)
            return luaL_error(l, "a mod has at most %d actions", most_actions);
        const std::string name = action.action;
        if (const auto added = registering_->register_action(std::move(action)); !added)
            return luaL_error(l, "%s", added.error().message.c_str());
        if (!opens.empty()) {
            pages->opened.push_back(opens);
            lay_page_key(*registering_, pages, name, opens);
        }
        ++actions;
        return 0;
    });
    mod.define("page", [this, &mod, pages, unsettled](lua_State* l) {
        unsettled("page");
        const std::string name = own_page(l, mod.id(), 1);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.page is for the mod's main chunk");
        if (pages->functions.contains(name))
            return luaL_error(l, "the page '%s' is registered already", name.c_str());
        if (pages->functions.size() >= most_pages)
            return luaL_error(l, "a mod has at most %d pages", most_pages);
        lua_pushvalue(l, 2);
        pages->functions[name] = luaL_ref(l, LUA_REGISTRYINDEX);
        return 0;
    });
    mod.define("menu_line", [this, &mod, registered, pages, unsettled](lua_State* l) {
        unsettled("menu_line");
        static constexpr const char* menus[] = {"main_menu", "pause_menu", nullptr};
        const std::string menu = menus[luaL_checkoption(l, 1, nullptr, menus)];
        luaL_checktype(l, 2, LUA_TTABLE);
        lua_pushliteral(l, "label");
        luaL_argcheck(l, lua_rawget(l, 2) == LUA_TSTRING, 2, "'label' is the line's words");
        const std::string label = lua_tostring(l, -1);
        luaL_argcheck(l, !label.empty() && label.size() <= 32, 2, "a label has 1 to 32 letters");
        lua_pushliteral(l, "opens");
        luaL_argcheck(l, lua_rawget(l, 2) == LUA_TSTRING, 2, "'opens' names a page of the mod's");
        const std::string opens = own_page(l, mod.id(), lua_gettop(l));
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.menu_line is for the mod's main chunk");
        int& lines = (*registered)["menu line"];
        if (lines >= most_lines)
            return luaL_error(l, "a mod has at most %d menu lines", most_lines);
        pages->opened.push_back(opens);
        lay_menu_line(*registering_, pages, menu, label, opens);
        ++lines;
        return 0;
    });
    // `species(number, functions)` and `species_maker(name, functions)`.
    const auto lay_ships = [this, &mod, registered](lua_State* l, lua_species_key key) {
        if (!mod.loading() || !registering_)
            return luaL_error(l, "species are registered in the mod's main chunk");
        int& flown = (*registered)["species"];
        if (flown >= most_ship_rules)
            return luaL_error(l, "a mod registers at most %d species", most_ship_rules);
        if (!key.maker.empty()) {
            // (A name of the mod's own is one a species' data may name from now on.)
            if (!registering_->species_maker_catalog()->has(key.maker) &&
                !registering_->species_maker_catalog()->built_from_files(key.maker))
                registering_->register_species_maker(
                    key.maker, [](const combat::stats_book&) { return nullptr; });
        }
        // (A name no sound has plays nothing, and is told of once.)
        const auto sounds = [this, id = mod.id(), told = std::make_shared<std::set<std::string>>()](
                                std::string_view name) -> std::optional<int> {
            if (const auto* cue = sources_.data ? sources_.data->cues.find(name) : nullptr)
                return cue->effect;
            if (told->insert(std::string(name)).second)
                runtime_.log(id, "the game has no sound called '" + std::string(name) + "'");
            return std::nullopt;
        };
        lay_species(*registering_, mod, there_, std::move(key), 2, sounds);
        ++flown;
        return 0;
    };
    mod.define("species", [lay_ships](lua_State* l) {
        const lua_Integer number = luaL_checkinteger(l, 1);
        luaL_argcheck(l, number >= 2 && number <= 255, 1, "an alien species' number");
        return lay_ships(l, {static_cast<int>(number), {}});
    });
    mod.define("species_maker", [lay_ships](lua_State* l) {
        std::size_t size = 0;
        const char* const name = luaL_checklstring(l, 1, &size);
        luaL_argcheck(l, size > 0 && size <= 64, 1, "a name of at most 64 letters");
        return lay_ships(l, {0, std::string(name, size)});
    });
    mod.define("species_traits", [data = sources_.data, unsettled](lua_State* l) {
        unsettled("species_traits");
        const lua_Integer number = luaL_checkinteger(l, 1);
        if (data)
            for (const auto& [species, entry] : data->species_entries)
                if (species == number) {
                    push_json(l, nlohmann::json::parse(entry));
                    return 1;
                }
        lua_pushnil(l);
        return 1;
    });
    mod.define("action", [this, &mod, registered](lua_State* l) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string_view given(text, size);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.action is for the mod's main chunk");
        const std::string own = "mod." + mod.id() + ".";
        if (!given.starts_with(own) || given.size() == own.size() ||
            given.find(':') != std::string_view::npos)
            return luaL_error(l, "'%s': a mod's action in a conversation is named '%s...'", text,
                              own.c_str());
        int& actions = (*registered)["talk action"];
        if (actions >= most_actions)
            return luaL_error(l, "a mod handles at most %d actions of conversations", most_actions);
        lay_action(*registering_, mod, there_, std::string(given), 2);
        ++actions;
        return 0;
    });
    mod.define("override", [this, &mod, registered](lua_State* l) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.override is for the mod's main chunk");
        const std::string_view hook(text, size);
        int& layers = (*registered)["override " + std::string(hook)];
        if (layers >= most_handlers)
            return luaL_error(l, "a mod overrides a rule at most %d times", most_handlers);
        if (!lay_override(*registering_, mod, there_, sources_.data, hook, 2))
            return luaL_error(l, "there is no rule '%s' to override", text);
        ++layers;
        return 0;
    });
    mod.define("on", [this, &mod, registered, unsettled](lua_State* l) {
        if (lua_type(l, 1) == LUA_TSTRING)
            if (const std::string_view event = lua_tostring(l, 1);
                event == "talk_said" || event == "talk_chose")
                unsettled(event);
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.on is for the mod's main chunk");
        for (const auto& event : events)
            if (event.name == std::string_view(text, size)) {
                int& handlers = (*registered)["on " + std::string(event.name)];
                if (handlers >= most_handlers)
                    return luaL_error(l, "a mod hears an event with at most %d functions",
                                      most_handlers);
                ++handlers;
                lua_pushvalue(l, 2);
                event.hear(*registering_, mod, there_, luaL_ref(l, LUA_REGISTRYINDEX));
                return 0;
            }
        return luaL_error(l, "there is no event '%s'", text);
    });
}

namespace {

/// Pushes the mod's `ss.store` (whatever it has made of it), read raw.
void push_store(lua_mod& mod) {
    lua_State* const l = mod.state();
    mod.push_program_table();
    lua_pushliteral(l, "store");
    lua_rawget(l, -2);
    lua_remove(l, -2);
}

/// Fills the mod's store from `value`: the table it has, or a new one where it has put something
/// else there.
void set_store(lua_mod& mod, const nlohmann::json& value) {
    lua_State* const l = mod.state();
    push_store(mod);
    if (!lua_istable(l, -1)) {
        lua_pop(l, 1);
        mod.push_program_table();
        lua_pushliteral(l, "store");
        lua_newtable(l);
        lua_rawset(l, -3);
        lua_pop(l, 1);
        push_store(mod);
    }
    store_from_json(l, -1, value);
    lua_pop(l, 1);
}

std::expected<nlohmann::json, std::string> read_store(lua_mod& mod) {
    push_store(mod);
    auto out = lua_istable(mod.state(), -1)
                   ? store_to_json(mod.state(), -1)
                   : std::unexpected(std::string("ss.store is not a table"));
    lua_pop(mod.state(), 1);
    return out;
}

} // namespace

void lua_mod_loader::new_game() {
    for (const auto& loaded : loaded_)
        if (lua_mod* const mod = runtime_.mod(loaded.id))
            set_store(*mod, loaded.first_store);
}

nlohmann::json lua_mod_loader::restore(const nlohmann::json& saved) {
    new_game();
    nlohmann::json others = nlohmann::json::object();
    if (!saved.is_object())
        return others;
    for (const auto& [id, record] : saved.items()) {
        const bool here =
            std::any_of(loaded_.begin(), loaded_.end(), [&](const auto& m) { return m.id == id; });
        if (!here)
            others[id] = record;
        else if (record.is_object() && record.contains("store"))
            set_store(*runtime_.mod(id), record["store"]);
    }
    return others;
}

bool lua_mod_loader::holds_state() {
    return std::any_of(loaded_.begin(), loaded_.end(), [this](const auto& loaded) {
        lua_mod* const mod = runtime_.mod(loaded.id);
        if (!mod)
            return false;
        const auto store = read_store(*mod);
        return !store || !store->empty();
    });
}

nlohmann::json lua_mod_loader::collect() {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& loaded : loaded_) {
        lua_mod* const mod = runtime_.mod(loaded.id);
        if (!mod)
            continue;
        auto store = read_store(*mod);
        if (!store) {
            mod->switch_off({loaded.id,
                             starspeed::script::script_error_kind::runtime,
                             "its store cannot be saved: " + store.error(),
                             {}});
            runtime_.log(loaded.id, "its store is left out of this saved game: " + store.error());
        } else if (!store->empty()) {
            out[loaded.id] = {{"version", loaded.version}, {"store", std::move(*store)}};
        }
    }
    return out;
}

void lua_mod_loader::give_game(lua_mod& mod) const {
    lua_State* const l = mod.state();
    mod.push_program_table();
    lua_pushliteral(l, "game");
    lua_newtable(l);
    set(l, "module", std::string_view(sources_.game_module));
    set(l, "api", lua_Integer{ext::api_version});
    std::vector<int> clusters;
    if (sources_.data)
        for (const auto& cluster : sources_.data->clusters)
            clusters.push_back(cluster.number);
    set(l, "clusters", clusters);
    lua_pushliteral(l, "species_list");
    lua_newtable(l);
    if (sources_.data) {
        lua_Integer at = 0;
        for (const auto& species : sources_.data->species_list) {
            lua_newtable(l);
            set(l, "number", lua_Integer{species.number});
            set(l, "name", std::string_view(species.name));
            lua_rawseti(l, -2, ++at);
        }
    }
    lua_rawset(l, -3); // species_list
    lua_rawset(l, -3); // game
    lua_pop(l, 1);
}

core::result<void> lua_mod_loader::load(const ext::mod_manifest& manifest, ext::context& ctx) {
    const std::string& id = manifest.id;
    const std::string entry = manifest.entry.empty() ? "main.lua" : manifest.entry;
    if (!stays_inside(entry))
        return core::fail(core::errc::invalid,
                          "mod '" + id + "': its entry '" + entry + "' is not a file of its own");
    const auto host = sources_.make_host ? sources_.make_host(ctx) : nullptr;
    lua_mod& mod = runtime_.open(id);
    const auto pages = std::make_shared<lua_pages>();
    pages->mod = &mod;
    pages->there = there_;
    give_functions(mod, pages, manifest.experimental);
    give_game(mod);
    mod.push_program_table();
    lua_pushliteral(mod.state(), "store");
    lua_newtable(mod.state());
    lua_rawset(mod.state(), -3);
    lua_pop(mod.state(), 1);
    registering_ = host.get();
    const auto ran = runtime_.run_main(mod, entry);
    registering_ = nullptr;
    if (!ran) {
        // (Nothing it registered before it failed is to run.)
        mod.switch_off(ran.error());
        return core::fail(core::errc::invalid, "mod '" + id + "': " + ran.error().message);
    }
    for (const auto& opened : pages->opened)
        if (!pages->functions.contains(opened)) {
            const std::string why = "it opens the page '" + opened + "', which it never registered";
            mod.switch_off({id, starspeed::script::script_error_kind::host, why, {}});
            return core::fail(core::errc::invalid, "mod '" + id + "': " + why);
        }
    auto first = read_store(mod);
    if (!first) {
        mod.switch_off({id,
                        starspeed::script::script_error_kind::runtime,
                        "its store cannot be saved: " + first.error(),
                        {}});
    }
    loaded_.push_back({id, ext::to_string(manifest.ver),
                       first ? std::move(*first) : nlohmann::json(nlohmann::json::object())});
    return {};
}

void lua_mod_loader::finish() {
    for (const auto& loaded : loaded_)
        if (lua_mod* const mod = runtime_.mod(loaded.id))
            give_game(*mod);
}

} // namespace starspeed::games::script
