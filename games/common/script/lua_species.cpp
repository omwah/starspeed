#include "games/common/script/lua_species.h"

#include "games/common/combat/combat.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/species_kit.h"
#include "games/common/combat/world.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/traits.h"
#include "games/common/script/lua_values.h"
#include "script/lua_runtime.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <functional>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <optional>
#include <starspeed_config.h>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace starspeed::games::script {

namespace {

using combat::object;
using starspeed::script::lua_mod;

/// The fields of an object a mod can read and write.
using object_field = std::variant<std::uint16_t object::*, std::int16_t object::*,
                                  std::uint8_t object::*, std::array<std::int16_t, 3> object::*>;
struct named_field {
    const char* name;
    object_field at;
    bool angle = false; ///< wraps round
};
const named_field object_fields[] = {
    {"model", &object::model},
    {"x", &object::x},
    {"y", &object::y},
    {"z", &object::z},
    {"previous_x", &object::previous_x},
    {"previous_y", &object::previous_y},
    {"previous_z", &object::previous_z},
    {"step", &object::step},
    {"heading", &object::heading, true},
    {"pitch", &object::pitch, true},
    {"roll", &object::roll, true},
    {"speed", &object::speed},
    {"want_yaw", &object::want_yaw},
    {"want_pitch", &object::want_pitch},
    {"turn_rate", &object::turn_rate},
    {"top_speed", &object::top_speed},
    {"timer", &object::timer},
    {"cooldown", &object::cooldown},
    {"radius", &object::radius},
    {"damage_taken", &object::damage_taken},
    {"damage_dealt", &object::damage_dealt},
    {"hull", &object::hull},
    {"target", &object::target},
    {"category", &object::category},
    {"owner", &object::owner},
    {"flag_36", &object::flag_36},
    {"mode", &object::mode},
    {"light", &object::light},
    {"flash", &object::flash},
    {"weapons", &object::weapons},
    {"kind", &object::kind},
    {"part_offset", &object::part_offset},
};

/// One registration: the mod's functions, and the `fight` they are given.
class binding {
public:
    binding(lua_mod& mod, std::weak_ptr<const void> there, lua_species_key key,
            sound_numbers sounds)
        : mod(mod), there(std::move(there)), key(std::move(key)), sounds(std::move(sounds)) {}

    lua_mod& mod;
    std::weak_ptr<const void> there;
    lua_species_key key;
    sound_numbers sounds; ///< what `fight.sound` finds a name's effect with
    int think = LUA_NOREF, spawn = LUA_NOREF;
    int base = 0;                                      ///< the `base` of the call now running
    int fight = 0;                                     ///< the userdata `fight` names during a call
    combat::world* world = nullptr;                    ///< of the call now running
    std::function<int(lua_State*)>* serving = nullptr; ///< what `base` does in it

    bool usable() const { return !there.expired() && mod.active(); }

    /// Calls the function `function` with `base` and what `push` pushes. `asked` reads what `base`
    /// was given and says what the species underneath is then to do; `below` is what it does of
    /// itself, which runs once where the function does not ask for it and fails.
    void run(combat::world& w, int function, const std::function<int(lua_State*)>& push,
             const std::function<std::function<void()>(lua_State*)>& asked,
             const std::function<void()>& below);

    static void make(const std::shared_ptr<binding>& self);
};

/// The world of the call now running.
combat::world& world_of(lua_State* l, const std::weak_ptr<binding>& weak) {
    const auto self = weak.lock();
    if (!self || !self->world)
        luaL_error(l, "'fight' is for the call it was given to");
    return *self->world;
}

/// The argument at `at` as a whole number from `low` to `high`.
int number_in(lua_State* l, int at, int low, int high, const char* what) {
    const lua_Integer n = luaL_checkinteger(l, at);
    if (n < low || n > high)
        luaL_error(l, "%s is not %d to %d", what, low, high);
    return static_cast<int>(n);
}
int index_at(lua_State* l, const combat::world& w, int at, int lowest = 0) {
    return number_in(l, at, lowest, w.capacity() - 1, "an object's number");
}
std::int16_t word_at(lua_State* l, int at, const char* what) {
    return static_cast<std::int16_t>(number_in(l, at, -0x8000, 0x7FFF, what));
}

void read_field(lua_State* l, const object& o, const named_field& field) {
    std::visit(
        [&](auto member) {
            using value = std::remove_cvref_t<decltype(o.*member)>;
            if constexpr (std::is_integral_v<value>) {
                lua_pushinteger(l, static_cast<lua_Integer>(o.*member));
            } else {
                lua_createtable(l, 3, 0);
                for (int i = 0; i < 3; ++i) {
                    lua_pushinteger(l, (o.*member)[static_cast<std::size_t>(i)]);
                    lua_rawseti(l, -2, i + 1);
                }
            }
        },
        field.at);
}

/// Sets a field from the value at `at`.
void write_field(lua_State* l, int at, object& o, const named_field& field, int table_size) {
    std::visit(
        [&](auto member) {
            using value = std::remove_cvref_t<decltype(o.*member)>;
            if constexpr (std::is_integral_v<value>) {
                if (field.angle) {
                    o.*member =
                        static_cast<value>(static_cast<lua_Unsigned>(luaL_checkinteger(l, at)));
                    return;
                }
                // (A target names an object, or nothing.)
                const bool is_target = std::string_view(field.name) == "target";
                const int low =
                    is_target ? -1 : static_cast<int>(std::numeric_limits<value>::min());
                const int high = is_target ? table_size - 1
                                           : static_cast<int>(std::numeric_limits<value>::max());
                o.*member = static_cast<value>(number_in(l, at, low, high, field.name));
            } else {
                luaL_checktype(l, at, LUA_TTABLE);
                std::array<std::int16_t, 3> given{};
                for (int i = 0; i < 3; ++i) {
                    lua_rawgeti(l, at, i + 1);
                    given[static_cast<std::size_t>(i)] = word_at(l, -1, field.name);
                    lua_pop(l, 1);
                }
                o.*member = given;
            }
        },
        field.at);
}

const named_field& field_named(lua_State* l, int at) {
    const char* const name = luaL_checkstring(l, at);
    for (const auto& field : object_fields)
        if (std::strcmp(field.name, name) == 0)
            return field;
    luaL_error(l, "an object has no field '%s'", name);
    return object_fields[0]; // (not reached)
}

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

/// A value of `fight`'s.
struct fight_value {
    const char* name;
    int (*of)(const combat::world& w);
};
const fight_value fight_values[] = {
    {"count", [](const combat::world& w) -> int { return w.count; }},
    {"phase", [](const combat::world& w) -> int { return w.phase; }},
    {"level", [](const combat::world& w) -> int { return w.level; }},
    {"size", [](const combat::world& w) -> int { return w.capacity(); }},
};

/// A function of `fight`'s. `objects` is where the table of the objects' proxies is.
struct fight_function {
    const char* name;
    int (*call)(lua_State* s, const std::weak_ptr<binding>& weak, int objects);
};
const fight_function fight_functions[] = {
    {"object",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         const auto& w = world_of(s, weak);
         const int i = index_at(s, w, 1);
         lua_rawgeti(s, LUA_REGISTRYINDEX, objects);
         lua_rawgeti(s, -1, i + 1);
         return 1;
     }},
    {"aim_at",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         const auto& w = world_of(s, weak);
         const auto a = combat::aim_at(w.objects[static_cast<std::size_t>(index_at(s, w, 1))],
                                       w.objects[static_cast<std::size_t>(index_at(s, w, 2))]);
         lua_createtable(s, 0, 6);
         const std::pair<const char*, int> values[] = {{"dx", a.dx},
                                                       {"dy", a.dy},
                                                       {"dz", a.dz},
                                                       {"yaw_error", a.yaw_error},
                                                       {"pitch_error", a.pitch_error},
                                                       {"gap", a.gap}};
         for (const auto& [name, value] : values) {
             lua_pushinteger(s, value);
             lua_setfield(s, -2, name);
         }
         return 1;
     }},
    {"gap_to_player",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         const auto& w = world_of(s, weak);
         lua_pushinteger(s,
                         combat::gap_between(w.objects[static_cast<std::size_t>(index_at(s, w, 1))],
                                             w.objects[0]));
         return 1;
     }},
    {"paths_cross",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         const auto& w = world_of(s, weak);
         lua_pushboolean(
             s, combat::paths_cross(w.objects[static_cast<std::size_t>(index_at(s, w, 1))],
                                    w.objects[static_cast<std::size_t>(index_at(s, w, 2))]));
         return 1;
     }},
    // (The player's two objects are not taken from the fight by a species.)
    {"flee",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         const int i = index_at(s, w, 1, 2);
         w.flee(i, word_at(s, 2, "the gap"));
         return 0;
     }},
    {"retarget_nearest",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         const int i = index_at(s, w, 1);
         w.retarget_nearest(i, word_at(s, 2, "the gap"));
         return 0;
     }},
    {"bumped",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         const int i = index_at(s, w, 1);
         lua_pushboolean(s, w.bumped_by == i && w.bumped_frames <= 2);
         return 1;
     }},
    {"fire_bolt",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         if (!w.env().math)
             return luaL_error(s, "nothing can be fired here");
         const int i = index_at(s, w, 1);
         const int side = number_in(s, 2, 0, 3, "the side");
         const int range = number_in(s, 3, 0, 0x7FFF, "the range");
         const auto damage = word_at(s, 4, "the damage");
         const auto life = word_at(s, 5, "the life");
         lua_pushinteger(s, w.fire_bolt(i, side, range, damage, life));
         return 1;
     }},
    {"allocate",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         lua_pushinteger(s, world_of(s, weak).allocate());
         return 1;
     }},
    {"remove",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         w.remove(index_at(s, w, 1, 2));
         return 0;
     }},
    {"sound",
     []([[maybe_unused]] lua_State* s, const std::weak_ptr<binding>& weak,
        [[maybe_unused]] int objects) -> int {
         auto& w = world_of(s, weak);
         if (lua_type(s, 1) != LUA_TSTRING) {
             w.emit(combat::event::kind::sound, number_in(s, 1, 0, 255, "a sound"));
             return 0;
         }
         std::size_t size = 0;
         const char* const name = lua_tolstring(s, 1, &size);
         if (const auto effect = weak.lock()->sounds({name, size}))
             w.emit(combat::event::kind::sound, *effect);
         return 0;
     }},
};

void binding::make(const std::shared_ptr<binding>& self) {
    lua_mod& mod = self->mod;
    lua_State* const l = mod.state();
    luaL_checkstack(l, 12, nullptr);
    const std::weak_ptr<binding> weak = self;

    self->base = mod.make_function([weak](lua_State* s) {
        const auto b = weak.lock();
        if (!b || !b->serving)
            return luaL_error(s, "base is for the call it was given to");
        return (*b->serving)(s);
    });

    // The objects: one userdata each, kept in a table.
    lua_createtable(l, combat::fight_shape::most_objects, 0);
    const int objects = lua_gettop(l);
    for (int i = 0; i < combat::fight_shape::most_objects; ++i) {
        const int read = mod.make_function([weak, i](lua_State* s) {
            const auto& w = world_of(s, weak);
            if (i >= w.capacity())
                return luaL_error(s, "the fight has no object %d", i);
            read_field(s, w.objects[static_cast<std::size_t>(i)], field_named(s, 2));
            return 1;
        });
        const int write = mod.make_function([weak, i](lua_State* s) {
            auto& w = world_of(s, weak);
            if (i >= w.capacity())
                return luaL_error(s, "the fight has no object %d", i);
            write_field(s, 3, w.objects[static_cast<std::size_t>(i)], field_named(s, 2),
                        w.capacity());
            return 0;
        });
        push_proxy(l, read, write);
        lua_rawseti(l, objects, i + 1);
        luaL_unref(l, LUA_REGISTRYINDEX, read);
        luaL_unref(l, LUA_REGISTRYINDEX, write);
    }
    const int objects_ref = luaL_ref(l, LUA_REGISTRYINDEX);

    lua_createtable(l, 0, static_cast<int>(std::size(fight_functions)));
    const int functions = lua_gettop(l);
    for (const auto& function : fight_functions) {
        const int ref = mod.make_function([weak, call = function.call, objects_ref](lua_State* s) {
            return call(s, weak, objects_ref);
        });
        lua_rawgeti(l, LUA_REGISTRYINDEX, ref);
        lua_setfield(l, functions, function.name);
        luaL_unref(l, LUA_REGISTRYINDEX, ref);
    }
    const int functions_ref = luaL_ref(l, LUA_REGISTRYINDEX);

    const int read = mod.make_function([weak, functions_ref](lua_State* s) {
        const auto& w = world_of(s, weak);
        const char* const name = luaL_checkstring(s, 2);
        for (const auto& value : fight_values)
            if (std::strcmp(name, value.name) == 0) {
                lua_pushinteger(s, value.of(w));
                return 1;
            }
        lua_rawgeti(s, LUA_REGISTRYINDEX, functions_ref);
        lua_pushvalue(s, 2);
        if (lua_rawget(s, -2) == LUA_TNIL)
            return luaL_error(s, "'fight' has no '%s'", name);
        return 1;
    });
    const int write = mod.make_function(
        [](lua_State* s) { return luaL_error(s, "nothing of 'fight' itself can be set"); });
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

void binding::run(combat::world& w, int function, const std::function<int(lua_State*)>& push,
                  const std::function<std::function<void()>(lua_State*)>& asked,
                  const std::function<void()>& below) {
    bool ran = false;
    std::exception_ptr failed_below;
    std::function<int(lua_State*)> serve = [&](lua_State* s) {
        if (ran)
            return luaL_error(s, "base is called once");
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
        combat::world* world;
        std::function<int(lua_State*)>* serving;
        int before;
        ~running() {
            of.world = world;
            of.serving = serving;
            lua_State* const s = of.mod.state();
            lua_rawgeti(s, LUA_REGISTRYINDEX, before); // (nil where there was none)
            set_fight(s);
            luaL_unref(s, LUA_REGISTRYINDEX, before);
        }
    } now{*this, std::exchange(world, &w), std::exchange(serving, &serve), before};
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

/// A species whose ships a mod's functions fly, over the one underneath (which may be none: a name
/// of the mod's own).
class lua_enemy_species final : public combat::enemy_species {
public:
    lua_enemy_species(std::shared_ptr<binding> mine,
                      std::shared_ptr<const combat::enemy_species> below, int number)
        : mine_(std::move(mine)), below_(std::move(below)), number_(number) {}

    int number() const override { return below_ ? below_->number() : number_; }

    void spawn_encounter(combat::world& w, int level, int stage) const override {
        const auto beneath = [&](int at_level, int at_stage) {
            if (below_)
                below_->spawn_encounter(w, at_level, at_stage);
        };
        if (!mine_->usable() || mine_->spawn == LUA_NOREF)
            return beneath(level, stage);
        mine_->run(
            w, mine_->spawn,
            [&](lua_State* l) {
                lua_pushinteger(l, level);
                lua_pushinteger(l, stage);
                return 2;
            },
            // `base()` or `base(level, stage)`.
            [&](lua_State* l) -> std::function<void()> {
                const int given_level =
                    lua_isnoneornil(l, 1) ? level : number_in(l, 1, 0, 3, "the level");
                const int given_stage = lua_isnoneornil(l, 2) ? stage : word_at(l, 2, "the stage");
                return [&beneath, given_level, given_stage] { beneath(given_level, given_stage); };
            },
            [&] { beneath(level, stage); });
    }

    void think(combat::world& w, int index, const combat::senses& s) const override {
        const auto beneath = [&](int at, const combat::senses& noticed) {
            if (below_)
                below_->think(w, at, noticed);
        };
        if (!mine_->usable() || mine_->think == LUA_NOREF)
            return beneath(index, s);
        mine_->run(
            w, mine_->think,
            [&](lua_State* l) {
                lua_pushinteger(l, index);
                lua_createtable(l, 0, 2);
                lua_pushboolean(l, s.player_firing);
                lua_setfield(l, -2, "player_firing");
                lua_pushboolean(l, s.may_dodge);
                lua_setfield(l, -2, "may_dodge");
                return 2;
            },
            // `base()`, `base(i)` or `base(i, senses)`.
            [&](lua_State* l) -> std::function<void()> {
                const int at = lua_isnoneornil(l, 1) ? index : index_at(l, w, 1);
                combat::senses noticed = s;
                if (!lua_isnoneornil(l, 2)) {
                    luaL_checktype(l, 2, LUA_TTABLE);
                    lua_getfield(l, 2, "player_firing");
                    noticed.player_firing = lua_toboolean(l, -1) != 0;
                    lua_getfield(l, 2, "may_dodge");
                    noticed.may_dodge = lua_toboolean(l, -1) != 0;
                    lua_pop(l, 2);
                }
                return [&beneath, at, noticed] { beneath(at, noticed); };
            },
            [&] { beneath(index, s); });
    }

    void before_remove(combat::world& w, int index) const override {
        if (below_)
            below_->before_remove(w, index);
    }

private:
    std::shared_ptr<binding> mine_;
    std::shared_ptr<const combat::enemy_species> below_;
    int number_;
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

std::vector<std::string_view> fight_names() {
    std::vector<std::string_view> names;
    for (const auto& value : fight_values)
        names.push_back(value.name);
    for (const auto& function : fight_functions)
        names.push_back(function.name);
    return names;
}

std::vector<std::string_view> object_field_names() {
    std::vector<std::string_view> names;
    for (const auto& field : object_fields)
        names.push_back(field.name);
    return names;
}

void lay_species(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                 lua_species_key key, int table, sound_numbers sounds) {
    lua_State* const l = mod.state();
    luaL_checktype(l, table, LUA_TTABLE);
    for (lua_pushnil(l); lua_next(l, table) != 0; lua_pop(l, 1)) {
        const char* const name = lua_type(l, -2) == LUA_TSTRING ? lua_tostring(l, -2) : "?";
        if (std::strcmp(name, "think") != 0 && std::strcmp(name, "spawn") != 0)
            luaL_error(l, "a species has 'think' and 'spawn', not '%s'", name);
        if (!lua_isfunction(l, -1))
            luaL_error(l, "'%s' is not a function", name);
    }
    auto made = std::make_shared<binding>(mod, std::move(there), std::move(key), std::move(sounds));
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
    if (made->think == LUA_NOREF && made->spawn == LUA_NOREF)
        luaL_error(l, "a species has 'think', 'spawn' or both");
    binding::make(made);
    host.decorate<species_override, hooks::fight_rules>(std::move(made));
}

} // namespace starspeed::games::script
