#include "games/common/script/lua_mod_loader.h"

#include "games/common/combat/species_makers.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/traits.h"
#include "games/common/old_names.h"
#include "games/common/script/builtin_scripts.h"
#include "games/common/script/lua_hooks.h"
#include "games/common/script/lua_pages.h"
#include "games/common/script/lua_species.h"
#include "games/common/script/lua_store.h"
#include "games/common/ui/control_schemes.h"

// (Lua is built here as C++: its headers are included as they are.)
#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <system_error>
#include <tuple>
#include <utility>

namespace starspeed::games::script {

namespace {

using starspeed::script::lua_mod;

constexpr int most_actions = 32;  ///< a mod's
constexpr int most_ship_rules = 64;  ///< a mod's
constexpr int most_handlers = 16; ///< a mod's, for one event or one rule
constexpr int most_pages = 32;    ///< a mod's
constexpr int most_lines = 8;     ///< a mod's, in the menus
constexpr const char* species_wanted =
    "A species is given by its number in the game, a whole number from 0 to 2147483647, for "
    "example 5.";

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
void set(lua_State* l, const char* name, const std::vector<int>& values) {
    lua_pushstring(l, name);
    lua_createtable(l, static_cast<int>(values.size()), 0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        lua_pushinteger(l, values[i]);
        lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_rawset(l, -3);
}

// A field of an event as the value a handler is given.
void push_field(lua_State* l, int value) {
    lua_pushinteger(l, value);
}
void push_field(lua_State* l, std::int64_t value) {
    lua_pushinteger(l, value);
}
void push_field(lua_State* l, bool value) {
    lua_pushboolean(l, value ? 1 : 0);
}
void push_field(lua_State* l, std::string_view value) {
    lua_pushlstring(l, value.data(), value.size());
}
void push_field(lua_State* l, const std::string& value) {
    lua_pushlstring(l, value.data(), value.size());
}
void push_field(lua_State* l, hooks::system_index value) {
    lua_pushinteger(l, value.value);
}
void push_field(lua_State* l, const std::vector<int>& values) {
    lua_createtable(l, static_cast<int>(values.size()), 0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        lua_pushinteger(l, values[i]);
        lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
    }
}
void push_field(lua_State* l, const std::vector<std::string>& values) {
    lua_createtable(l, static_cast<int>(values.size()), 0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        lua_pushlstring(l, values[i].data(), values[i].size());
        lua_rawseti(l, -2, static_cast<lua_Integer>(i) + 1);
    }
}

/// An event as the table a handler is given: each field its description names.
template <class Event> void fill(lua_State* l, const Event& e) {
    std::apply(
        [&](const auto&... fields) {
            ((lua_pushlstring(l, fields.name.data(), fields.name.size()),
              push_field(l, e.*(fields.member)), lua_rawset(l, -3)),
             ...);
        },
        Event::description().fields);
}

constexpr const char* no_random_in_fight =
    "no random number is drawn in a handler of what is told while a fight is on";

} // namespace

/// The scripts' own events (`ss.emit`, heard as `named:<name>`): queued, and delivered after the
/// handlers of the event being told (or at the end of the tick), breadth first. Also whether the
/// handlers of what is told now may draw random numbers.
struct lua_named_events {
    lua_named_events(starspeed::script::lua_runtime& runtime,
                     std::shared_ptr<hooks::script_requests> requests)
        : runtime(runtime), requests(std::move(requests)) {}

    struct handler {
        starspeed::script::lua_mod* mod = nullptr;
        int function = 0;
    };
    struct pending {
        std::string name;
        nlohmann::json told;
        bool in_fight = false; ///< emitted by a handler of what is told while a fight is on
    };

    starspeed::script::lua_runtime& runtime;
    std::shared_ptr<hooks::script_requests> requests;
    std::map<std::string, std::vector<handler>, std::less<>>
        handlers; ///< by the name emitted, in load order
    std::deque<pending> queue;
    int queued_this_tick = 0;
    std::size_t copied_this_tick = 0; ///< (as `copy_budget` measures it)
    bool dropped_told = false; ///< the log has said, this tick, that events were dropped
    bool too_much_told = false; ///< the log has said, this tick, that copies were dropped
    bool delivering = false;
    int in_fight = 0; ///< how deep the handlers of what is told while a fight is on are
    std::set<std::string, std::less<>>
        drained_after; ///< the events after whose handlers the queue is delivered
    /// A function of each mod's that copies what is told into it and calls the handler, under the
    /// call's limits (so that a copy it has no room for is refused, not taken past its memory).
    std::map<starspeed::script::lua_mod*, int> deliverers;
    const nlohmann::json* told_now = nullptr;
    int handler_now = 0;
    bool copying = false;

    /// Whether what is told now is told while a fight is on.
    bool fight_on() const { return in_fight > 0 || (requests && requests->fight_on()); }

    /// Queues what the value at `index` of `from`'s stack tells under `name` (nil: an empty table).
    /// A table that cannot be copied raises an error in `from`.
    void emit(starspeed::script::lua_mod& from, lua_State* l, std::string name, int index) {
        const auto at = handlers.find(name);
        if (at == handlers.end())
            return; // (no one hears it)
        const auto dropped = [&](bool& told, const std::string& why) {
            if (!std::exchange(told, true))
                runtime.log(from.id(), why + ": 'named:" + name +
                                           "' and those after it in this tick are dropped");
        };
        if (queued_this_tick >= lua_mod_loader::most_queued_a_tick)
            return dropped(dropped_told, "more than " +
                                             std::to_string(lua_mod_loader::most_queued_a_tick) +
                                             " events were queued in one tick");
        nlohmann::json told = nlohmann::json::object();
        if (!lua_isnoneornil(l, index)) {
            // (Each handler is given a copy: the copies of the tick are counted together.)
            const std::size_t copies = at->second.size();
            copy_budget budget{(lua_mod_loader::most_copied_a_tick - copied_this_tick) / copies};
            const std::size_t had = budget.left;
            auto copied = store_to_json(l, index, false, &budget);
            if (!copied && budget.spent) {
                copied_this_tick = lua_mod_loader::most_copied_a_tick;
                return dropped(too_much_told,
                               "more than " +
                                   std::to_string(lua_mod_loader::most_copied_a_tick >> 20) +
                                   " MiB of what is emitted was copied in one tick");
            }
            if (!copied)
                luaL_error(l, "what an event tells cannot be copied: %s", copied.error().c_str());
            copied_this_tick += (had - budget.left) * copies;
            told = std::move(*copied);
        }
        ++queued_this_tick;
        queue.push_back({std::move(name), std::move(told), fight_on()});
    }

    /// The function of `mod`'s that delivers.
    int deliverer(starspeed::script::lua_mod& mod) {
        if (const auto at = deliverers.find(&mod); at != deliverers.end())
            return at->second;
        const int made = mod.make_function([this](lua_State* l) {
            copying = true;
            if (told_now->is_object() || told_now->is_array())
                push_json(l, *told_now);
            else
                lua_newtable(l);
            copying = false;
            lua_rawgeti(l, LUA_REGISTRYINDEX, handler_now);
            lua_insert(l, -2);
            lua_call(l, 1, 0);
            return 0;
        });
        deliverers.emplace(&mod, made);
        return made;
    }

    /// Delivers what is queued, and what that queues in turn, in order.
    void deliver() {
        if (std::exchange(delivering, true))
            return; // (the delivery under way takes what is queued now as well)
        while (!queue.empty()) {
            auto next = std::move(queue.front());
            queue.pop_front();
            const auto at = handlers.find(next.name);
            if (at == handlers.end())
                continue;
            const auto list = at->second;
            const bool fight = next.in_fight || fight_on();
            std::optional<starspeed::script::lua_runtime::random_refusal> refusal;
            if (fight) {
                refusal.emplace(runtime, no_random_in_fight);
                ++in_fight;
            }
            for (const auto& [mod, function] : list) {
                if (!mod->active())
                    continue;
                lua_State* const l = mod->state();
                lua_rawgeti(l, LUA_REGISTRYINDEX, deliverer(*mod));
                told_now = &next.told;
                handler_now = function;
                copying = false;
                const auto ran = mod->call(0, 0);
                if (!ran && copying) {
                    // (A copy the mod has no room for is not told to it; the mod goes on.)
                    copying = false;
                    runtime.log(mod->id(), "it has no room for what 'named:" + next.name +
                                               "' tells: it is not told of it");
                } else if (!ran) {
                    mod->switch_off(ran.error());
                }
            }
            if (fight)
                --in_fight;
        }
        delivering = false;
    }

    /// The end of a tick: what is left is delivered, and the counts of the tick start again.
    void end_tick() {
        deliver();
        queued_this_tick = 0;
        copied_this_tick = 0;
        dropped_told = too_much_told = false;
    }
};

namespace {

template <class Event>
void hear(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there, int function,
          const std::shared_ptr<lua_named_events>& named) {
    constexpr auto kind = Event::description().kind;
    static_assert((kind == hooks::event_kind::cancellable) == requires(Event e) { e.cancelled; },
                  "an event that can be called off is described as such, and only one");
    static_assert((kind == hooks::event_kind::moment) == requires(Event e) { e.placing; },
                  "a moment keeps where a scene was placed at it, and only a moment");
    // (The events may outlive the loader, and its mods with it.)
    host.on<Event>([&mod, there = std::move(there), function, named = named.get()](Event& e) {
        if (there.expired() || !mod.active())
            return;
        // (What is told while a fight is on draws no number from the game's one stream, which
        // the fight's ships draw from.)
        bool fight = kind == hooks::event_kind::in_fight || named->fight_on();
        if constexpr (requires { e.told_in_fight(); })
            fight = fight || e.told_in_fight(); // (a moment at which an attack is decided)
        std::optional<starspeed::script::lua_runtime::random_refusal> refusal;
        if (fight) {
            refusal.emplace(named->runtime, no_random_in_fight);
            ++named->in_fight;
        }
        // (In a moment's handler a 3D scene asked for may be placed at it.)
        std::optional<std::pair<hooks::scene_placing*, bool>> was;
        if constexpr (kind == hooks::event_kind::moment) {
            bool replaceable = false;
            if constexpr (requires { e.replaceable; })
                replaceable = e.replaceable;
            if (named->requests)
                was = named->requests->set_moment(&e.placing, replaceable);
        }
        lua_State* const l = mod.state();
        lua_newtable(l);
        fill(l, e);
        lua_rawgeti(l, LUA_REGISTRYINDEX, function);
        lua_pushvalue(l, -2);
        const auto ran = mod.call(1, 0);
        if (was)
            named->requests->set_moment(was->first, was->second);
        if (!ran) {
            mod.switch_off(ran.error());
        } else if constexpr (kind == hooks::event_kind::cancellable) {
            lua_pushliteral(l, "cancelled");
            lua_rawget(l, -2);
            e.cancelled = lua_toboolean(l, -1) != 0;
            lua_pop(l, 1);
        }
        lua_pop(l, 1); // (the table)
        if (fight)
            --named->in_fight;
    });
}

/// After every other handler of the event: what the scripts queued meanwhile is delivered.
template <class Event>
void deliver_after(hooks::mod_host& host, std::weak_ptr<const void> there,
                   const std::shared_ptr<lua_named_events>& named) {
    host.on<Event>(
        [there = std::move(there), named = named.get()](Event&) {
            if (!there.expired())
                named->deliver();
        },
        std::numeric_limits<int>::max());
}

struct event_entry {
    std::string_view name;
    hooks::event_kind kind;
    void (*hear)(hooks::mod_host&, lua_mod&, std::weak_ptr<const void>, int,
                 const std::shared_ptr<lua_named_events>&);
    void (*deliver_after)(hooks::mod_host&, std::weak_ptr<const void>,
                          const std::shared_ptr<lua_named_events>&);
};
template <class... Events> constexpr auto table_of(hooks::event_list<Events...>) {
    return std::array<event_entry, sizeof...(Events)>{
        event_entry{Events::description().name, Events::description().kind, &hear<Events>,
                    &deliver_after<Events>}...};
}
/// Every event a script hears, from the events' own descriptions.
constexpr auto events = table_of(hooks::all_events{});

/// The prefix of the scripts' own events' names, as `ss.on` takes them.
constexpr std::string_view named_prefix = "named:";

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

std::vector<event_shape> event_shapes() {
    std::vector<event_shape> shapes;
    [&]<class... Events>(hooks::event_list<Events...>) {
        (
            [&] {
                event_shape shape{Events::description().name, Events::description().kind, {}};
                std::apply(
                    [&](const auto&... fields) { (shape.fields.push_back(fields.name), ...); },
                    Events::description().fields);
                shapes.push_back(std::move(shape));
            }(),
            ...);
    }(hooks::all_events{});
    return shapes;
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
                },
                [](std::string_view path) -> core::result<std::string> {
                    const auto carried = builtin_script(path);
                    if (carried.empty())
                        return core::fail(core::errc::not_found, "no such script of the program's");
                    return std::string(carried);
                }}),
      named_() {
    for (const auto& mod : mods) {
        directories_[mod.manifest.id] = mod.dir;
        if (mod.own_script)
            own_scripts_.insert(mod.manifest.id);
    }
    if (!sources_.requests)
        sources_.requests = std::make_shared<hooks::script_requests>();
    named_ = std::make_shared<lua_named_events>(runtime_, sources_.requests);
    // (The parts the sides give, each made once: the 3D scenes, then the rooms.)
    const lua_part_sources shared{&runtime_, sources_.requests, sources_.data, sources_.variables,
                                  there_};
    for (const auto make : sources_.parts)
        parts_.push_back(make(shared));
    sources_.requests->on_end_tick([named = std::weak_ptr<lua_named_events>(named_)] {
        if (const auto events = named.lock())
            events->end_tick();
    });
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
            luaL_error(l, "The game's variables cannot be used, because no game is being played. "
                          "Use them from a handler of an event of a game, for example "
                          "ss.on(\"arrived\", ...), and not from the script's main chunk.");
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
    // The variables that hold text, beside the numbers (null where the program gives none: then
    // no variable holds text, and none can be set to one).
    const auto texts = [this]() -> text_map* {
        return sources_.texts ? sources_.texts() : nullptr;
    };
    const auto text_in = [texts](const hooks::variable_map& values,
                                 const std::string& name) -> const std::string* {
        const auto* const held = texts();
        return held ? text_of(values, *held, name) : nullptr;
    };
    // Sets a number, the text the name held going.
    const auto number_to = [texts](hooks::variable_map& values, const std::string& name,
                                   std::int64_t value) {
        if (auto* const held = texts())
            set_number(values, *held, name, value);
        else
            values[name] = value;
    };
    mod.define("vars.get", [variables, text_in, name_of](lua_State* l) {
        const std::string name(name_of(l));
        const auto& values = variables(l);
        if (const auto* const text = text_in(values, name)) {
            lua_pushlstring(l, text->data(), text->size());
            return 1;
        }
        const auto it = values.find(name);
        lua_pushinteger(l, it == values.end() ? 0 : it->second);
        return 1;
    });
    // A variable a call adds to holds a number: one that holds text is refused, as it stands.
    const auto adding_to = [variables, text_in](lua_State* l, const std::string& name,
                                                const char* call) -> std::int64_t& {
        auto& values = variables(l);
        if (text_in(values, name))
            luaL_error(l, "ss.%s: '%s' holds text, and text is not added to", call, name.c_str());
        return values[name];
    };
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
    mod.define("system", [this, unsettled](lua_State* l) {
        unsettled("system");
        std::size_t size = 0;
        // (A number would pass for a text: `ss.system(4)` is a mistake.)
        if (lua_type(l, 1) != LUA_TSTRING)
            return luaL_error(l, "ss.system takes a system's name, for example "
                                 "ss.system(\"harbour\"), and answers its number.");
        const char* const name = lua_tolstring(l, 1, &size);
        const auto found =
            sources_.system_called
                ? sources_.system_called({name, size})
                : core::result<std::optional<int>>(core::fail(
                      core::errc::invalid, "The number of a system cannot be asked for here, "
                                           "because no game's systems are at hand."));
        if (!found)
            return luaL_error(l, "ss.system: %s", found.error().message.c_str());
        if (*found)
            lua_pushinteger(l, **found);
        else
            lua_pushnil(l);
        return 1;
    });
    mod.define("system_name", [this, unsettled](lua_State* l) {
        unsettled("system_name");
        const lua_Integer index = luaL_checkinteger(l, 1);
        const auto name = sources_.system_name && index >= 0 && index <= 2147483647
                              ? sources_.system_name(static_cast<int>(index))
                              : std::nullopt;
        if (!name)
            lua_pushnil(l);
        else
            lua_pushlstring(l, name->data(), name->size());
        return 1;
    });
    mod.define("system_visited", [this, unsettled](lua_State* l) {
        unsettled("system_visited");
        const lua_Integer index = luaL_checkinteger(l, 1);
        const auto visited = sources_.system_visited && index >= 0 && index <= 2147483647
                                 ? sources_.system_visited(static_cast<int>(index))
                                 : std::nullopt;
        if (!visited)
            lua_pushnil(l);
        else
            lua_pushboolean(l, *visited);
        return 1;
    });
    mod.define("ship_system", [this, unsettled](lua_State* l) {
        unsettled("ship_system");
        const auto at = sources_.ship_system ? sources_.ship_system() : std::nullopt;
        if (!at)
            lua_pushnil(l);
        else
            lua_pushinteger(l, *at);
        return 1;
    });
    mod.define("dock_ship", [this, unsettled](lua_State* l) {
        unsettled("dock_ship");
        const char* const port = luaL_checkstring(l, 1);
        std::string why = "The ship was not docked, because no game is being played. Call "
                          "ss.dock_ship with a port's name while a game runs, for example "
                          "ss.dock_ship(\"harbour.dock\") in a handler of \"arrived\".";
        const bool docked = sources_.dock_ship && sources_.dock_ship(port, why);
        lua_pushboolean(l, docked);
        if (docked)
            return 1;
        lua_pushlstring(l, why.data(), why.size());
        return 2;
    });
    mod.define("offer_call", [this, unsettled](lua_State* l) {
        unsettled("offer_call");
        const lua_Integer species = luaL_checkinteger(l, 1);
        luaL_argcheck(l, species >= 0 && species <= 2147483647, 1, species_wanted);
        bool story = false;
        int system = -1, ring = 2100, again = 4200;
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            static constexpr const char* takes =
                "A call takes story (true or false), system (a system's place from 0), ring and "
                "again (ticks), for example {story = true, ring = 2100}.";
            // (Read raw: no code of the mod's runs here.)
            lua_pushnil(l);
            while (lua_next(l, 2) != 0) {
                if (lua_type(l, -2) != LUA_TSTRING)
                    return luaL_error(l, "%s", takes);
                const char* const key = lua_tostring(l, -2);
                const std::string_view name = key;
                const auto whole = [&](lua_Integer low, lua_Integer high) {
                    int is_whole = 0;
                    const lua_Integer value = lua_tointegerx(l, -1, &is_whole);
                    if (!lua_isinteger(l, -1) || !is_whole || value < low || value > high)
                        luaL_error(l, "'%s' is a whole number from %I to %I. %s", key, low, high,
                                   takes);
                    return static_cast<int>(value);
                };
                if (name == "story" && lua_isboolean(l, -1))
                    story = lua_toboolean(l, -1) != 0;
                else if (name == "system")
                    system = whole(0, 100000);
                else if (name == "ring")
                    ring = whole(70, 1000000);
                else if (name == "again")
                    again = whole(0, 1000000);
                else
                    return luaL_error(l, "%s", takes);
                lua_pop(l, 1);
            }
        }
        std::string why = "No call can be offered here.";
        const bool offered = sources_.offer_call &&
                             sources_.offer_call(static_cast<int>(species), story, system, ring,
                                                 again, why);
        lua_pushboolean(l, offered);
        if (offered)
            return 1;
        lua_pushlstring(l, why.data(), why.size());
        return 2;
    });
    mod.define("offered_call", [this, unsettled](lua_State* l) {
        unsettled("offered_call");
        if (const auto species = sources_.offered_call ? sources_.offered_call() : std::nullopt)
            lua_pushinteger(l, *species);
        else
            lua_pushnil(l);
        return 1;
    });
    mod.define("cancel_call", [this, unsettled](lua_State*) {
        unsettled("cancel_call");
        if (sources_.cancel_call)
            sources_.cancel_call();
        return 0;
    });
    mod.define("notice", [this, unsettled](lua_State* l) {
        unsettled("notice");
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        luaL_argcheck(l, size > 0 && size <= 200, 1,
                      "The notice was not left, because its text is empty or too long. A notice "
                      "is one line of 1 to 200 bytes, for example \"The line dropped.\". Give a "
                      "line of that length.");
        lua_pushboolean(l, sources_.notice && sources_.notice({text, size}));
        return 1;
    });
    mod.define("docked_port", [this, unsettled](lua_State* l) {
        unsettled("docked_port");
        const auto port = sources_.docked_port ? sources_.docked_port() : std::string();
        if (port.empty())
            lua_pushnil(l);
        else
            lua_pushlstring(l, port.data(), port.size());
        return 1;
    });
    mod.define("has_model", [this, unsettled](lua_State* l) {
        unsettled("has_model");
        const char* const model = luaL_checkstring(l, 1);
        lua_pushboolean(l, sources_.has_model && sources_.has_model(model));
        return 1;
    });
    mod.define("has_sound", [this, unsettled](lua_State* l) {
        unsettled("has_sound");
        const char* const cue = luaL_checkstring(l, 1);
        lua_pushboolean(l, sources_.data && sources_.data->cues.find(cue) != nullptr);
        return 1;
    });
    mod.define("hold.count", [this](lua_State* l) {
        const char* const item = luaL_checkstring(l, 1);
        const auto count = sources_.hold_count ? sources_.hold_count(item) : std::nullopt;
        if (!count)
            luaL_error(l,
                       "The hold cannot be counted for '%s', because no game is being played or "
                       "the game has no item of that name. Give the name of an item of the game "
                       "while a game runs, for example ss.hold.count(\"tide_chart\").",
                       item);
        lua_pushinteger(l, *count);
        return 1;
    });
    mod.define("vars.set", [id = mod.id(), variables, number_to, name_of](lua_State* l) {
        const std::string name = own_variable(l, id, name_of(l));
        const lua_Integer value = luaL_checkinteger(l, 2);
        number_to(variables(l), name, value);
        return 0;
    });
    mod.define("vars.add", [id = mod.id(), adding_to, name_of](lua_State* l) {
        const std::string name = own_variable(l, id, name_of(l));
        const lua_Integer amount = luaL_checkinteger(l, 2);
        auto& value = adding_to(l, name, "vars.add");
        // (As Lua adds: around the ends.)
        value = static_cast<std::int64_t>(static_cast<std::uint64_t>(value) +
                                          static_cast<std::uint64_t>(amount));
        lua_pushinteger(l, value);
        return 1;
    });
    // The game's own script writes any of the game's variables by its whole name, as a
    // conversation's effects do (`story.met`, `mod.other.x`): no other mod does.
    const bool writes_any = own_scripts_.contains(mod.id());
    const auto any_name = [writes_any, name_of, unsettled](lua_State* l, const char* call) {
        unsettled(call);
        if (!writes_any)
            luaL_error(l, "ss.%s is for the game's own script: a mod writes its own variables "
                          "with ss.vars.set and ss.vars.add",
                       call);
        const std::string_view name = name_of(l);
        if (name.empty() || name.size() > 200)
            luaL_error(l, "ss.%s: a variable's name has 1 to 200 letters", call);
        return std::string(name);
    };
    // What set_any and add_any take as a whole number: a Lua number with no fraction (a string is
    // text, never read as a number).
    const auto whole_number = [](lua_State* l, int arg, const char* expected) -> lua_Integer {
        if (lua_type(l, arg) != LUA_TNUMBER)
            luaL_typeerror(l, arg, expected);
        int whole = 0;
        const lua_Integer value = lua_tointegerx(l, arg, &whole);
        if (!whole)
            luaL_argerror(l, arg, "number has no integer representation");
        return value;
    };
    mod.define("vars.set_any", [variables, texts, number_to, any_name, whole_number](lua_State* l) {
        const std::string name = any_name(l, "vars.set_any");
        if (lua_type(l, 2) == LUA_TSTRING) {
            auto& values = variables(l);
            auto* const held = texts();
            if (!held)
                luaL_error(l, "ss.vars.set_any: this game keeps no text in its variables");
            std::size_t size = 0;
            const char* const text = lua_tolstring(l, 2, &size);
            if (const auto why = set_text(values, *held, name, std::string(text, size));
                !why.empty())
                luaL_error(l, "ss.vars.set_any: '%s': %s", name.c_str(), why.c_str());
            return 0;
        }
        const lua_Integer value = whole_number(l, 2, "number or string");
        number_to(variables(l), name, value);
        return 0;
    });
    mod.define("vars.add_any", [adding_to, any_name, whole_number](lua_State* l) {
        const std::string name = any_name(l, "vars.add_any");
        const lua_Integer amount = whole_number(l, 2, "number");
        auto& value = adding_to(l, name, "vars.add_any");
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
    // (The colour schemes a form may be drawn in.)
    mod.define("control_schemes", [unsettled](lua_State* l) {
        unsettled("control_schemes");
        lua_newtable(l);
        lua_Integer at = 0;
        for (const auto& scheme : ui::control_schemes()) {
            lua_createtable(l, 0, 2);
            lua_pushlstring(l, scheme.name.data(), scheme.name.size());
            lua_setfield(l, -2, "name");
            lua_pushlstring(l, scheme.label.data(), scheme.label.size());
            lua_setfield(l, -2, "label");
            lua_rawseti(l, -2, ++at);
        }
        return 1;
    });
    mod.define("menu_line", [this, &mod, registered, pages, unsettled](lua_State* l) {
        unsettled("menu_line");
        static constexpr const char* menus[] = {"main_menu", "pause_menu", "system_view", nullptr};
        const std::string menu = menus[luaL_checkoption(l, 1, nullptr, menus)];
        luaL_checktype(l, 2, LUA_TTABLE);
        lua_pushliteral(l, "label");
        luaL_argcheck(l, lua_rawget(l, 2) == LUA_TSTRING, 2, "'label' is the line's words");
        const std::string label = lua_tostring(l, -1);
        luaL_argcheck(l, !label.empty() && label.size() <= 32, 2, "a label has 1 to 32 letters");
        // (A system's page has lines that enter a room, in place of those that open a page.)
        const bool of_room = menu == "system_view";
        std::string room, entry;
        int system = -1;
        if (of_room) {
            const auto named = [l](const char* key) {
                lua_pushstring(l, key);
                const bool there = lua_rawget(l, 2) == LUA_TSTRING;
                std::string name = there ? lua_tostring(l, -1) : "";
                lua_pop(l, 1);
                return name;
            };
            room = named("room");
            entry = named("entry");
            if (room.empty() || room.size() > 24 || entry.size() > 24)
                return luaL_error(l, "ss.menu_line: a line of 'system_view' needs 'room', the "
                                     "name of a room of 1 to 24 letters, and may give 'entry', "
                                     "an entry of it, for example "
                                     "{label = \"Go aboard\", room = \"bridge\", "
                                     "entry = \"hatch\", system = 0}");
            lua_pushliteral(l, "system");
            if (lua_rawget(l, 2) != LUA_TNIL) {
                if (!lua_isinteger(l, -1) || lua_tointeger(l, -1) < 0 ||
                    lua_tointeger(l, -1) > 100000)
                    return luaL_error(l, "ss.menu_line: 'system' must be the number of a system, "
                                         "0 or more, for example system = 0");
                system = static_cast<int>(lua_tointeger(l, -1));
            }
            lua_pop(l, 1);
        }
        lua_pushliteral(l, "opens");
        const bool opens_given = lua_rawget(l, 2) == LUA_TSTRING;
        luaL_argcheck(l, of_room || opens_given, 2, "'opens' names a page of the mod's");
        const std::string opens = of_room ? std::string() : own_page(l, mod.id(), lua_gettop(l));
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.menu_line is for the mod's main chunk");
        int& lines = (*registered)["menu line"];
        if (lines >= most_lines)
            return luaL_error(l, "a mod has at most %d menu lines", most_lines);
        if (of_room) {
            lay_room_line(*registering_, pages, label, room, entry, system);
        } else {
            pages->opened.push_back(opens);
            lay_menu_line(*registering_, pages, menu, label, opens);
        }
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
        lay_species(*registering_, mod, there_, std::move(key), 2, sounds, sources_.worlds);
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
    // The ships the pack gives a people (`rules/fleet_ships.json`): the ships, the fleets and
    // whether the numbers are for the pace of the fights, as new tables with every value in them.
    mod.define("fleet_ships", [data = sources_.data, unsettled](lua_State* l) {
        unsettled("fleet_ships");
        if (lua_type(l, 1) != LUA_TSTRING)
            return luaL_error(l, "ss.fleet_ships takes the name of a people, as species.json gives "
                                 "it, for example ss.fleet_ships(\"raiders\").");
        bool found = false;
        {
            const std::string name = lua_tostring(l, 1);
            const combat::fleet_ships none;
            const auto& peoples = (data ? data->fleet_ships : none).peoples;
            const auto people = peoples.find(name);
            if (peoples.empty()) {
                lua_pushfstring(l,
                                "ss.fleet_ships(\"%s\"): the game has no rules/fleet_ships.json, "
                                "which gives the ships of its peoples.",
                                name.c_str());
            } else if (people == peoples.end()) {
                std::string known;
                for (const auto& [one, its] : peoples)
                    known += (known.empty() ? "" : ", ") + one;
                lua_pushfstring(l,
                                "ss.fleet_ships(\"%s\"): rules/fleet_ships.json gives no ships to "
                                "a people of that name. It has: %s.",
                                name.c_str(), known.c_str());
            } else {
                found = true;
                auto ships = nlohmann::json::object();
                for (const auto& [kind, ship] : people->second.ships) {
                    auto weapons = nlohmann::json::object();
                    for (const auto& [called, w] : ship.weapons)
                        weapons[called] = {{"damage", w.damage},     {"reach", w.reach},
                                           {"cooldown", w.cooldown}, {"speed", w.speed},
                                           {"life", w.life},         {"model", w.model}};
                    ships[kind] = {{"hull", ship.hull},
                                   {"radius", ship.radius},
                                   {"top_speed", ship.top_speed},
                                   {"accel", ship.accel},
                                   {"turn_rate", ship.turn_rate},
                                   {"model", ship.model},
                                   {"mass", ship.mass},
                                   {"hold_mass", ship.hold_mass},
                                   {"weapons", std::move(weapons)}};
                }
                auto fleets = nlohmann::json::array();
                for (const auto& fleet : people->second.fleets) {
                    auto starts = nlohmann::json::array();
                    for (const auto& one : fleet)
                        starts.push_back({{"kind", one.kind},
                                          {"place", one.place},
                                          {"heading", one.heading},
                                          {"pitch", one.pitch}});
                    fleets.push_back(std::move(starts));
                }
                push_json(l, ships);
                push_json(l, fleets);
                lua_pushboolean(l, people->second.paced);
            }
        }
        // (Raised out here, where nothing is left to take down.)
        return found ? 3 : lua_error(l);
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
        if (lua_type(l, 1) == LUA_TSTRING) {
            if (const std::string_view event = lua_tostring(l, 1); event.starts_with(named_prefix))
                unsettled("named events");
            else if (std::ranges::any_of(events, [&](const auto& e) { return e.name == event; }) &&
                     !hooks::settled_event(event))
                unsettled(event);
        }
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        const std::string_view wanted(text, size);
        luaL_checktype(l, 2, LUA_TFUNCTION);
        if (!mod.loading() || !registering_)
            return luaL_error(l, "ss.on is for the mod's main chunk");
        const auto count = [&](std::string_view name) {
            int& handlers = (*registered)["on " + std::string(name)];
            if (handlers >= most_handlers)
                luaL_error(l, "a mod hears an event with at most %d functions", most_handlers);
            ++handlers;
        };
        if (wanted.starts_with(named_prefix)) {
            const std::string_view name = wanted.substr(named_prefix.size());
            if (name.empty())
                return luaL_error(l, "'%s': a script's own event is named 'named:<name>'", text);
            count(wanted);
            lua_pushvalue(l, 2);
            named_->handlers[std::string(name)].push_back({&mod, luaL_ref(l, LUA_REGISTRYINDEX)});
            return 0;
        }
        for (const auto& event : events)
            if (event.name == wanted) {
                count(event.name);
                lua_pushvalue(l, 2);
                event.hear(*registering_, mod, there_, luaL_ref(l, LUA_REGISTRYINDEX), named_);
                if (named_->drained_after.emplace(event.name).second)
                    event.deliver_after(*registering_, there_, named_);
                return 0;
            }
        return luaL_error(l, "there is no event '%s'", text);
    });
    mod.define("emit", [this, &mod, unsettled](lua_State* l) {
        unsettled("emit");
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, 1, &size);
        luaL_argcheck(l, size > 0, 1, "the name of an event of the script's own");
        if (!lua_isnoneornil(l, 2))
            luaL_checktype(l, 2, LUA_TTABLE);
        if (mod.loading())
            return luaL_error(l, "ss.emit is not for the mod's main chunk");
        named_->emit(mod, l, std::string(text, size), 2);
        return 0;
    });
    give_requests(mod, unsettled);
    for (const auto& part : parts_)
        part->give(mod, unsettled);
}

void lua_mod_loader::give_requests(lua_mod& mod,
                                   const std::function<void(std::string_view)>& unsettled) {
    // Each is queued, and done later (hooks/script_requests.h); none while the mod loads.
    const auto ask = [this, &mod, unsettled](lua_State* l, hooks::script_request request) {
        unsettled(request.what == hooks::script_request::kind::screen  ? "screen.open"
                  : request.what == hooks::script_request::kind::talk  ? "talk.open"
                  : request.what == hooks::script_request::kind::flow  ? "flow.raise"
                  : request.what == hooks::script_request::kind::sound ? "sound"
                                                                       : "music");
        if (mod.loading())
            return luaL_error(l, "a request is not for the mod's main chunk");
        request.mod = mod.id();
        sources_.requests->ask(std::move(request));
        return 0;
    };
    const auto name_at = [](lua_State* l, int index, const char* what) {
        std::size_t size = 0;
        const char* const text = luaL_checklstring(l, index, &size);
        luaL_argcheck(l, size > 0, index, what);
        return std::string(text, size);
    };
    mod.define("screen.open", [ask, name_at](lua_State* l) {
        hooks::script_request request;
        request.what = hooks::script_request::kind::screen;
        request.name = name_at(l, 1, "a screen's name");
        if (!lua_isnoneornil(l, 2)) {
            luaL_checktype(l, 2, LUA_TTABLE);
            // (Read raw: no code of the mod's runs here.)
            lua_pushnil(l);
            while (lua_next(l, 2) != 0) {
                luaL_argcheck(l, lua_type(l, -2) == LUA_TSTRING, 2,
                              "what a screen is opened with is named");
                const std::string key = lua_tostring(l, -2);
                if (lua_isinteger(l, -1)) {
                    const lua_Integer value = lua_tointeger(l, -1);
                    luaL_argcheck(l,
                                  value >= std::numeric_limits<int>::min() &&
                                      value <= std::numeric_limits<int>::max(),
                                  2, "a number of what a screen is opened with is out of range");
                    if (key == "system")
                        request.system = static_cast<int>(value);
                    else
                        request.numbers[key] = static_cast<int>(value);
                } else if (lua_type(l, -1) == LUA_TSTRING && key != "system") {
                    request.texts[key] = lua_tostring(l, -1);
                } else {
                    luaL_argerror(l, 2,
                                  "what a screen is opened with is whole numbers and words "
                                  "(system: a number)");
                }
                lua_pop(l, 1);
            }
        }
        return ask(l, std::move(request));
    });
    mod.define("talk.open", [ask](lua_State* l) {
        hooks::script_request request;
        request.what = hooks::script_request::kind::talk;
        const lua_Integer species = luaL_checkinteger(l, 1);
        luaL_argcheck(l, species >= 0 && species <= std::numeric_limits<int>::max(), 1,
                      species_wanted);
        request.species = static_cast<int>(species);
        return ask(l, std::move(request));
    });
    mod.define("flow.raise", [ask, name_at](lua_State* l) {
        hooks::script_request request;
        request.what = hooks::script_request::kind::flow;
        request.name = name_at(l, 1, "the name of an event of the game's flow");
        return ask(l, std::move(request));
    });
    // (A name no sound has plays nothing, and is told of once.)
    const auto cue_known =
        [this, id = mod.id(),
         told = std::make_shared<std::set<std::string, std::less<>>>()](std::string_view name) {
            if (!sources_.data || sources_.data->cues.find(name))
                return true;
            if (told->emplace(name).second)
                runtime_.log(id, "the game has no sound called '" + std::string(name) + "'");
            return false;
        };
    mod.define("sound", [ask, name_at, cue_known](lua_State* l) {
        hooks::script_request request;
        request.what = hooks::script_request::kind::sound;
        request.name = name_at(l, 1, "a sound's name");
        return cue_known(request.name) ? ask(l, std::move(request)) : 0;
    });
    mod.define("music", [ask, name_at, cue_known](lua_State* l) {
        hooks::script_request request;
        request.what = hooks::script_request::kind::music;
        request.name = name_at(l, 1, "a tune's name, or \"stop\"");
        return request.name == "stop" || cue_known(request.name) ? ask(l, std::move(request)) : 0;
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
    // (Called as a game is begun, and as one is loaded: no thread of the game left goes on.)
    runtime_.drop_all_threads();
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
    // (Whether a game is in hand, whose variables `vars` reads and writes: none in a menu before
    // one is begun, as for a 3D scene a menu line plays.)
    lua_pushliteral(l, "playing");
    lua_rawgeti(l, LUA_REGISTRYINDEX,
                mod.make_function([variables = sources_.variables](lua_State* state) {
                    lua_pushboolean(state, variables && variables() != nullptr);
                    return 1;
                }));
    lua_rawset(l, -3);
    lua_rawset(l, -3); // game
    lua_pop(l, 1);
}

core::result<void> lua_mod_loader::load(const ext::mod_manifest& manifest, ext::context& ctx) {
    const std::string& id = manifest.id;
    // (A mod with no entry has `main.lua`, unless it is only modules to require.)
    const std::string entry = !manifest.entry.empty()          ? manifest.entry
                              : manifest.then_required.empty() ? "main.lua"
                                                               : "";
    if (!entry.empty() && !stays_inside(entry))
        return core::fail(core::errc::invalid,
                          "mod '" + id + "': its entry '" + entry + "' is not a file of its own");
    const auto host = sources_.make_host ? sources_.make_host(ctx) : nullptr;
    lua_mod& mod = runtime_.open(id);
    const auto pages = std::make_shared<lua_pages>();
    pages->mod = &mod;
    pages->there = there_;
    pages->runtime = &runtime_;
    give_functions(mod, pages, manifest.experimental);
    give_game(mod);
    mod.push_program_table();
    lua_pushliteral(mod.state(), "store");
    lua_newtable(mod.state());
    lua_rawset(mod.state(), -3);
    lua_pop(mod.state(), 1);
    registering_ = host.get();
    std::expected<void, starspeed::script::script_error> ran;
    if (!entry.empty())
        ran = runtime_.run_main(mod, entry);
    for (const auto& name : manifest.then_required)
        if (ran)
            ran = runtime_.run_required(mod, name);
    registering_ = nullptr;
    if (!ran) {
        // (Nothing it registered before it failed is to run, and its scenes' and rooms' names are
        // free.)
        mod.switch_off(ran.error());
        for (const auto& part : parts_)
            part->forget(mod);
        return core::fail(core::errc::invalid, "mod '" + id + "': " + ran.error().message);
    }
    for (const auto& opened : pages->opened)
        if (!pages->functions.contains(opened)) {
            const std::string why = "it opens the page '" + opened + "', which it never registered";
            mod.switch_off({id, starspeed::script::script_error_kind::host, why, {}});
            for (const auto& part : parts_)
                part->forget(mod);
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

std::unique_ptr<hooks::scene3d_scripts> lua_mod_loader::scenes3d() const {
    for (const auto& part : parts_)
        if (auto scenes = part->scenes3d())
            return scenes;
    return nullptr;
}

std::unique_ptr<hooks::room_scripts> lua_mod_loader::rooms() const {
    for (const auto& part : parts_)
        if (auto rooms = part->rooms())
            return rooms;
    return nullptr;
}

void lua_mod_loader::finish() {
    for (const auto& loaded : loaded_)
        if (lua_mod* const mod = runtime_.mod(loaded.id))
            give_game(*mod);
}

} // namespace starspeed::games::script
