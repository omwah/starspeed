#include "games/common/script/lua_species.h"

#include "core/words.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/traits.h"
#include "games/common/script/lua_species_binding.h"
#include "script/lua_fail.h"
#include "script/lua_runtime.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <functional>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <starspeed_config.h>
#include <string_view>
#include <utility>

namespace starspeed::games::script {

namespace {

using starspeed::script::lua_mod;

/// Pushes a userdata whose reads and writes are the two functions.
void push_proxy(lua_State* l, int read, int write) {
    lua_newuserdatauv(l, 1, 0);
    lua_createtable(l, 0, 3);
    lua_rawgeti(l, LUA_REGISTRYINDEX, read);
    lua_setfield(l, -2, "__index");
    lua_rawgeti(l, LUA_REGISTRYINDEX, write);
    lua_setfield(l, -2, "__newindex");
    lua_pushboolean(l, 0);
    lua_setfield(l, -2, "__metatable");
    lua_setmetatable(l, -2);
}

/// One registration: the mod's functions, and the `fight` they are given.
class binding final : public lua_species_functions {
public:
    binding(lua_mod& mod, std::weak_ptr<const void> there, lua_species_key key,
            sound_numbers sounds, std::span<const lua_world* const> worlds)
        : mod(mod), there(std::move(there)), key(std::move(key)), sounds(std::move(sounds)),
          worlds(worlds.begin(), worlds.end()) {}

    lua_mod& mod;
    std::weak_ptr<const void> there;
    lua_species_key key;
    sound_numbers sounds;                 ///< what `fight.sound` finds a name's effect with
    std::vector<const lua_world*> worlds; ///< those its functions fly
    int think = LUA_NOREF, spawn = LUA_NOREF, placed = LUA_NOREF;
    std::vector<combat::fleet_kind> named_kinds;       ///< what `kinds` names, by name
    int base = 0;                                      ///< the `base` of the call now running
    int fight = 0;                                     ///< the userdata `fight` names during a call
    lua_fight* now = nullptr;                          ///< the fight of the call now running
    std::function<int(lua_State*)>* serving = nullptr; ///< what `base` does in it
    /// For each world, the table of the functions only its `fight` has.
    std::vector<int> own_functions;

    bool usable() const override { return !there.expired() && mod.active(); }
    bool has_think() const override { return think != LUA_NOREF; }
    bool has_spawn() const override { return spawn != LUA_NOREF; }
    bool has_placed() const override { return placed != LUA_NOREF; }
    std::span<const combat::fleet_kind> kinds() const override { return named_kinds; }
    void run_placed(lua_fight& in, const std::function<int(lua_State*)>& push,
                    const std::function<void()>& below) override;
    void run(lua_fight& in, bool thinking, const std::function<int(lua_State*)>& push,
             const std::function<std::function<void()>(lua_State*)>& asked,
             const std::function<void()>& below) override;

    static void make(const std::shared_ptr<binding>& self);
};

/// The fight of the call now running.
lua_fight& fight_of(lua_State* l, const std::weak_ptr<binding>& weak) {
    const auto self = weak.lock();
    if (!self || !self->now)
        starspeed::script::lua_fail(l, "lua_species.fight_call_given");
    return *self->now;
}

/// The names of `fight`'s values and functions in both worlds, in the order of their enums.
constexpr const char* fight_value_names[] = {"count", "phase", "level", "size"};
constexpr const char* fight_function_names[] = {
    "object", "aim_at",    "gap_to_player", "paths_cross", "flee", "retarget_nearest",
    "bumped", "fire_bolt", "allocate",      "remove",      "sound"};

void binding::make(const std::shared_ptr<binding>& self) {
    lua_mod& mod = self->mod;
    lua_State* const l = mod.state();
    luaL_checkstack(l, 12, nullptr);
    const std::weak_ptr<binding> weak = self;

    self->base = mod.make_function([weak](lua_State* s) {
        const auto b = weak.lock();
        if (!b || !b->serving)
            return starspeed::script::lua_fail(s, "lua_species.base_call_given");
        return (*b->serving)(s);
    });

    // The objects: one userdata each, kept in a table.
    lua_createtable(l, combat::fight_shape::most_objects, 0);
    const int objects = lua_gettop(l);
    for (int i = 0; i < combat::fight_shape::most_objects; ++i) {
        const int read = mod.make_function([weak, i](lua_State* s) {
            const auto& f = fight_of(s, weak);
            if (i >= f.capacity())
                return starspeed::script::lua_fail(s, "lua_species.fight_has_no_object", {i});
            f.read_object(s, i, 2);
            return 1;
        });
        const int write = mod.make_function([weak, i](lua_State* s) {
            auto& f = fight_of(s, weak);
            if (i >= f.capacity())
                return starspeed::script::lua_fail(s, "lua_species.fight_has_no_object", {i});
            f.write_object(s, i, 2, 3);
            return 0;
        });
        push_proxy(l, read, write);
        lua_rawseti(l, objects, i + 1);
        luaL_unref(l, LUA_REGISTRYINDEX, read);
        luaL_unref(l, LUA_REGISTRYINDEX, write);
    }
    const int objects_ref = luaL_ref(l, LUA_REGISTRYINDEX);

    // (Each function does what it does in the world of the call it is called in.)
    lua_createtable(l, 0, static_cast<int>(std::size(fight_function_names)));
    const int functions = lua_gettop(l);
    for (std::size_t f = 0; f < std::size(fight_function_names); ++f) {
        const int ref = mod.make_function(
            [weak, which = static_cast<fight_function>(f), objects_ref](lua_State* s) {
                auto& in = fight_of(s, weak);
                return in.call(s, which, objects_ref, weak.lock()->sounds);
            });
        lua_rawgeti(l, LUA_REGISTRYINDEX, ref);
        lua_setfield(l, functions, fight_function_names[f]);
        luaL_unref(l, LUA_REGISTRYINDEX, ref);
    }
    const int functions_ref = luaL_ref(l, LUA_REGISTRYINDEX);

    // The functions only one world has (the other worlds' `fight` has no such names).
    for (const lua_world* const world : self->worlds) {
        const auto own = world->own_functions();
        lua_createtable(l, 0, static_cast<int>(own.size()));
        const int world_functions = lua_gettop(l);
        for (const auto& function : own) {
            const int ref =
                mod.make_function([weak, world, call = function.call, objects_ref](lua_State* s) {
                    const auto self = weak.lock();
                    if (self && self->now && &self->now->world() != world)
                        return luaL_error(s, "%s", world->only_here());
                    return call(s, fight_of(s, weak), objects_ref);
                });
            lua_rawgeti(l, LUA_REGISTRYINDEX, ref);
            lua_setfield(l, world_functions, function.name);
            luaL_unref(l, LUA_REGISTRYINDEX, ref);
        }
        self->own_functions.push_back(luaL_ref(l, LUA_REGISTRYINDEX));
    }

    const int read = mod.make_function([weak, functions_ref](lua_State* s) {
        const auto& f = fight_of(s, weak);
        const char* const name = luaL_checkstring(s, 2);
        if (f.push_own_value(s, name))
            return 1;
        for (std::size_t v = 0; v < std::size(fight_value_names); ++v)
            if (std::strcmp(name, fight_value_names[v]) == 0) {
                lua_pushinteger(s, f.value(static_cast<fight_value>(v)));
                return 1;
            }
        lua_rawgeti(s, LUA_REGISTRYINDEX, functions_ref);
        lua_pushvalue(s, 2);
        if (lua_rawget(s, -2) != LUA_TNIL)
            return 1;
        const auto self = weak.lock();
        for (std::size_t w = 0; w < self->worlds.size(); ++w)
            if (self->worlds[w] == &f.world()) {
                lua_rawgeti(s, LUA_REGISTRYINDEX, self->own_functions[w]);
                lua_pushvalue(s, 2);
                if (lua_rawget(s, -2) != LUA_TNIL)
                    return 1;
            }
        return starspeed::script::lua_fail(s, "lua_species.fight_has_no", {name});
    });
    const int write = mod.make_function([](lua_State* s) {
        return starspeed::script::lua_fail(s, "lua_species.nothing_fight_itself_can_set");
    });
    push_proxy(l, read, write);
    self->fight = luaL_ref(l, LUA_REGISTRYINDEX);
    luaL_unref(l, LUA_REGISTRYINDEX, read);
    luaL_unref(l, LUA_REGISTRYINDEX, write);
}

/// Sets the mod's global `fight` to the value on the top of the stack (taking it), past any
/// metatable.
void set_fight(lua_State* l) {
    lua_rawgeti(l, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
    lua_pushstring(l, "fight");
    lua_pushvalue(l, -3);
    lua_rawset(l, -3);
    lua_pop(l, 2);
}

void binding::run(lua_fight& in, bool thinking, const std::function<int(lua_State*)>& push,
                  const std::function<std::function<void()>(lua_State*)>& asked,
                  const std::function<void()>& below) {
    const int function = thinking ? think : spawn;
    bool ran = false;
    std::exception_ptr failed_below;
    std::function<int(lua_State*)> serve = [&](lua_State* s) {
        if (ran)
            return starspeed::script::lua_fail(s, "lua_species.base_called_once");
        const auto beneath = asked(s); // (what will not do is the mod's error, and nothing has run)
        ran = true;
        try {
            const lua_mod::program_work at_work(mod);
            beneath();
        } catch (const starspeed_lua_unwind&) {
            throw; // (a Lua error from a call into this mod made below: only Lua may catch it)
        } catch (...) {
            failed_below = std::current_exception();
            throw;
        }
        return 0;
    };
    lua_State* const l = mod.state();
    luaL_checkstack(l, 16, nullptr);
    // (Put back however the call ends: a mod's species may be asked from inside another of its
    // own.)
    lua_rawgeti(l, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
    lua_pushstring(l, "fight");
    lua_rawget(l, -2);
    const int before = luaL_ref(l, LUA_REGISTRYINDEX);
    lua_pop(l, 1);
    struct running {
        binding& of;
        lua_fight* now;
        std::function<int(lua_State*)>* serving;
        int before;
        ~running() {
            of.now = now;
            of.serving = serving;
            lua_State* const s = of.mod.state();
            lua_rawgeti(s, LUA_REGISTRYINDEX, before); // (nil where there was none)
            set_fight(s);
            luaL_unref(s, LUA_REGISTRYINDEX, before);
        }
    } running_now{*this, std::exchange(now, &in), std::exchange(serving, &serve), before};
    lua_rawgeti(l, LUA_REGISTRYINDEX, fight);
    set_fight(l);
    lua_rawgeti(l, LUA_REGISTRYINDEX, function);
    lua_rawgeti(l, LUA_REGISTRYINDEX, base);
    const int arguments = push(l);
    const auto called = mod.call(1 + arguments, 0);
    // (A failure of the program's own below is not the mod's to answer for.)
    if (failed_below)
        std::rethrow_exception(failed_below);
    if (called)
        return;
    mod.switch_off(called.error());
    if (!ran)
        below();
}

// (`placed` is called as `think` and `spawn` are, but with no `base` to call: the program's own
// species place no ships.)
void binding::run_placed(lua_fight& in, const std::function<int(lua_State*)>& push,
                         const std::function<void()>& below) {
    lua_State* const l = mod.state();
    luaL_checkstack(l, 16, nullptr);
    lua_rawgeti(l, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
    lua_pushstring(l, "fight");
    lua_rawget(l, -2);
    const int before = luaL_ref(l, LUA_REGISTRYINDEX);
    lua_pop(l, 1);
    struct running {
        binding& of;
        lua_fight* now;
        int before;
        ~running() {
            of.now = now;
            lua_State* const s = of.mod.state();
            lua_rawgeti(s, LUA_REGISTRYINDEX, before);
            set_fight(s);
            luaL_unref(s, LUA_REGISTRYINDEX, before);
        }
    } running_now{*this, std::exchange(now, &in), before};
    lua_rawgeti(l, LUA_REGISTRYINDEX, fight);
    set_fight(l);
    lua_rawgeti(l, LUA_REGISTRYINDEX, placed);
    const int arguments = push(l);
    if (const auto called = mod.call(arguments, 0); !called) {
        mod.switch_off(called.error());
        below();
    }
}

/// The kinds a species names: `kinds = {name = {most = 1, size = 1812}, other = {}}`.
void read_kinds(lua_State* l, int table, std::vector<combat::fleet_kind>& out) {
    constexpr const char* wrong = "lua_species.wrong";
    if (lua_type(l, table) != LUA_TTABLE)
        starspeed::script::lua_fail(l, wrong);
    for (lua_pushnil(l); lua_next(l, table) != 0; lua_pop(l, 1)) {
        if (lua_type(l, -2) != LUA_TSTRING || !lua_istable(l, -1))
            starspeed::script::lua_fail(l, wrong);
        combat::fleet_kind kind;
        kind.name = lua_tostring(l, -2);
        const int entry = lua_absindex(l, -1);
        for (lua_pushnil(l); lua_next(l, entry) != 0; lua_pop(l, 1)) {
            const std::string_view name =
                lua_type(l, -2) == LUA_TSTRING ? lua_tostring(l, -2) : "?";
            if ((name != "most" && name != "size") || !lua_isinteger(l, -1) ||
                lua_tointeger(l, -1) < 0 || lua_tointeger(l, -1) > 1000000)
                starspeed::script::lua_fail(l, "lua_species.kind_ship_gives_most_size");
            (name == "most" ? kind.most : kind.size) = static_cast<int>(lua_tointeger(l, -1));
        }
        out.push_back(std::move(kind));
    }
    std::ranges::sort(out, {}, &combat::fleet_kind::name);
}

/// A species whose ships a mod's functions fly, over the one underneath (which may be none: a name
/// of the mod's own): in each world whose side gives the mod's functions rules there.
class lua_enemy_species final : public combat::enemy_species {
public:
    lua_enemy_species(const std::shared_ptr<binding>& mine,
                      std::shared_ptr<const combat::enemy_species> below, int number)
        : mine_(mine), below_(std::move(below)), number_(number) {
        for (const lua_world* const world : mine->worlds) {
            if (!flat_)
                flat_ = world->flat_rules(mine, below_, number);
            if (!wide_)
                wide_ = world->wide_rules(mine, below_, number);
        }
    }

    int number() const override { return below_ ? below_->number() : number_; }
    /// The mod's functions fly either world (what they leave to the species underneath, that one
    /// flies where it has rules).
    const combat::dos_species* dos() const override { return flat_.get(); }
    const combat::wide_species* wide() const override { return wide_.get(); }

    /// The mod's functions fly a wide fight as well; the species underneath must too, if there is
    /// one (what the mod leaves to it, or all of it once the mod is switched off).
    bool flies_wide() const override {
        if (!mine_->usable())
            return below_ && below_->flies_wide();
        return wide_ && (!below_ || below_->flies_wide());
    }

private:
    std::shared_ptr<binding> mine_;
    std::shared_ptr<const combat::enemy_species> below_;
    int number_;
    std::shared_ptr<const combat::dos_species> flat_;
    std::shared_ptr<const combat::wide_species> wide_;
};

class species_override final : public hooks::fight_rules_forward {
public:
    species_override(std::unique_ptr<fight_rules> next, std::shared_ptr<binding> mine)
        : fight_rules_forward(std::move(next)), mine_(std::move(mine)) {}

    std::shared_ptr<const combat::enemy_species>
    species(hooks::species_number number, const hooks::fight_data& data) const override {
        auto below = base().species(number, data);
        if (!mine_->usable())
            return below;
        const auto& key = mine_->key;
        if (key.maker.empty()) {
            if (key.number != static_cast<int>(number))
                return below;
        } else {
            const auto* const traits = data.traits ? data.traits(number) : nullptr;
            if (!traits || traits->fight != key.maker)
                return below;
        }
        return std::make_shared<lua_enemy_species>(mine_, std::move(below),
                                                   static_cast<int>(number));
    }

private:
    std::shared_ptr<binding> mine_;
};

} // namespace

int number_in(lua_State* l, int at, int low, int high, const char* what) {
    const lua_Integer n = luaL_checkinteger(l, at);
    if (n < low || n > high)
        starspeed::script::lua_fail(l, "lua_species.not", {what, low, high});
    return static_cast<int>(n);
}

int index_at(lua_State* l, const lua_fight& fight, int at, int lowest) {
    return number_in(l, at, lowest, fight.capacity() - 1,
                     core::tr("lua_species.objects_number").c_str());
}

std::int16_t word_at(lua_State* l, int at, const char* what) {
    return static_cast<std::int16_t>(number_in(l, at, -0x8000, 0x7FFF, what));
}

void push_aim(lua_State* l, std::int64_t dx, std::int64_t dy, std::int64_t dz,
              std::int64_t yaw_error, std::int64_t pitch_error, std::int64_t gap) {
    lua_createtable(l, 0, 6);
    const std::pair<const char*, std::int64_t> values[] = {
        {"dx", dx},  {"dy", dy}, {"dz", dz}, {"yaw_error", yaw_error}, {"pitch_error", pitch_error},
        {"gap", gap}};
    for (const auto& [name, value] : values) {
        lua_pushinteger(l, value);
        lua_setfield(l, -2, name);
    }
}

std::optional<int> sound_asked(lua_State* l, const sound_numbers& sounds) {
    if (lua_type(l, 1) != LUA_TSTRING)
        return number_in(l, 1, 0, 255, "a sound");
    std::size_t size = 0;
    const char* const name = lua_tolstring(l, 1, &size);
    return sounds({name, size});
}

std::vector<std::string_view> fight_names() {
    std::vector<std::string_view> names;
    for (const char* const value : fight_value_names)
        names.push_back(value);
    for (const char* const function : fight_function_names)
        names.push_back(function);
    return names;
}

void lay_species(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                 lua_species_key key, int table, sound_numbers sounds,
                 std::span<const lua_world* const> worlds) {
    lua_State* const l = mod.state();
    luaL_checktype(l, table, LUA_TTABLE);
    for (lua_pushnil(l); lua_next(l, table) != 0; lua_pop(l, 1)) {
        const char* const name = lua_type(l, -2) == LUA_TSTRING ? lua_tostring(l, -2) : "?";
        if (std::strcmp(name, "kinds") == 0)
            continue;
        if (std::strcmp(name, "think") != 0 && std::strcmp(name, "spawn") != 0 &&
            std::strcmp(name, "placed") != 0)
            starspeed::script::lua_fail(l, "lua_species.species_has_think_spawn_placed", {name});
        if (!lua_isfunction(l, -1))
            starspeed::script::lua_fail(l, "lua_species.not_function", {name});
    }
    auto made =
        std::make_shared<binding>(mod, std::move(there), std::move(key), std::move(sounds), worlds);
    const auto keep = [&](const char* name) {
        lua_pushstring(l, name);
        if (lua_rawget(l, table) == LUA_TNIL) {
            lua_pop(l, 1);
            return LUA_NOREF;
        }
        return luaL_ref(l, LUA_REGISTRYINDEX);
    };
    made->think = keep("think");
    made->spawn = keep("spawn");
    made->placed = keep("placed");
    lua_pushstring(l, "kinds");
    if (lua_rawget(l, table) != LUA_TNIL)
        read_kinds(l, lua_gettop(l), made->named_kinds);
    lua_pop(l, 1);
    if ((made->placed != LUA_NOREF) != !made->named_kinds.empty())
        starspeed::script::lua_fail(l, "lua_species.species_places_ships_gives_both");
    if (made->think == LUA_NOREF && made->spawn == LUA_NOREF && made->placed == LUA_NOREF)
        starspeed::script::lua_fail(l, "lua_species.species_has_think_spawn_placed_several");
    binding::make(made);
    host.decorate<species_override, hooks::fight_rules>(std::move(made));
}

} // namespace starspeed::games::script
