// The original games' flat world as a mod's species functions fly it: `fight` and its objects in a
// flat fight, and the species' rules there over the mod's functions.
#include "games/dos16/script/lua_flat_fight.h"

#include "core/words.h"
#include "games/common/combat/enemy_species.h"
#include "games/dos16/combat/combat.h"
#include "games/dos16/combat/species_kit.h"
#include "games/dos16/combat/world.h"
#include "script/lua_fail.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::games::script {

namespace {

using combat::object;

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
    starspeed::script::lua_fail(l, "lua_flat_fight.object_has_no_field", {name});
    return object_fields[0]; // (not reached)
}

/// Pushes the field of the object `o` whose name is at `name_at`.
void read_object_field(lua_State* l, const object& o, int name_at) {
    read_field(l, o, field_named(l, name_at));
}

/// Sets that field of `o` to the value at `value_at` (`table_size`: the room in the fight's table,
/// for a target).
void write_object_field(lua_State* l, int value_at, object& o, int name_at, int table_size) {
    write_field(l, value_at, o, field_named(l, name_at), table_size);
}

class flat_world;

/// A flat fight, for a call of the mod's functions.
class flat_fight final : public lua_fight {
public:
    explicit flat_fight(combat::world& w) : w_(w) {}

    const lua_world& world() const override { return flat_lua_world(); }
    int capacity() const override { return w_.capacity(); }
    int value(fight_value which) const override {
        switch (which) {
        case fight_value::count:
            return w_.count;
        case fight_value::phase:
            return w_.phase;
        case fight_value::level:
            return w_.level;
        case fight_value::size:
            break;
        }
        return w_.capacity();
    }
    void read_object(lua_State* l, int i, int name_at) const override {
        read_object_field(l, w_.objects[static_cast<std::size_t>(i)], name_at);
    }
    void write_object(lua_State* l, int i, int name_at, int value_at) override {
        write_object_field(l, value_at, w_.objects[static_cast<std::size_t>(i)], name_at,
                           w_.capacity());
    }
    bool push_own_value(lua_State*, std::string_view) const override { return false; }

    int call(lua_State* s, fight_function which, int objects,
             const sound_numbers& sounds) override {
        auto& w = w_;
        switch (which) {
        case fight_function::object: {
            const int i = index_at(s, *this, 1);
            lua_rawgeti(s, LUA_REGISTRYINDEX, objects);
            lua_rawgeti(s, -1, i + 1);
            return 1;
        }
        case fight_function::aim_at: {
            const auto a =
                combat::aim_at(w.objects[static_cast<std::size_t>(index_at(s, *this, 1))],
                               w.objects[static_cast<std::size_t>(index_at(s, *this, 2))]);
            push_aim(s, a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap);
            return 1;
        }
        case fight_function::gap_to_player:
            lua_pushinteger(
                s, combat::gap_between(w.objects[static_cast<std::size_t>(index_at(s, *this, 1))],
                                       w.objects[0]));
            return 1;
        case fight_function::paths_cross:
            lua_pushboolean(
                s, combat::paths_cross(w.objects[static_cast<std::size_t>(index_at(s, *this, 1))],
                                       w.objects[static_cast<std::size_t>(index_at(s, *this, 2))]));
            return 1;
        // (The player's two objects are not taken from the fight by a species.)
        case fight_function::flee: {
            const int i = index_at(s, *this, 1, 2);
            w.flee(i, word_at(s, 2, core::tr("lua_flat_fight.gap").c_str()));
            return 0;
        }
        case fight_function::retarget_nearest: {
            const int i = index_at(s, *this, 1);
            w.retarget_nearest(i, word_at(s, 2, core::tr("lua_flat_fight.gap").c_str()));
            return 0;
        }
        case fight_function::bumped: {
            const int i = index_at(s, *this, 1);
            lua_pushboolean(s, w.bumped_by == i && w.bumped_frames <= 2);
            return 1;
        }
        case fight_function::fire_bolt: {
            if (!w.env().math)
                return starspeed::script::lua_fail(s, "lua_flat_fight.nothing_can_fired_here");
            const int i = index_at(s, *this, 1);
            const int side = number_in(s, 2, 0, 3, core::tr("lua_flat_fight.side").c_str());
            const int range = number_in(s, 3, 0, 0x7FFF, core::tr("lua_flat_fight.range").c_str());
            const auto damage = word_at(s, 4, core::tr("lua_flat_fight.damage").c_str());
            const auto life = word_at(s, 5, core::tr("lua_flat_fight.life").c_str());
            lua_pushinteger(s, w.fire_bolt(i, side, range, damage, life));
            return 1;
        }
        case fight_function::allocate:
            lua_pushinteger(s, w.allocate());
            return 1;
        case fight_function::remove:
            w.remove(index_at(s, *this, 1, 2));
            return 0;
        case fight_function::sound:
            if (const auto effect = sound_asked(s, sounds))
                w.emit(combat::event::kind::sound, *effect);
            return 0;
        }
        return 0;
    }

private:
    combat::world& w_;
};

/// The species' rules in a flat fight, over the mod's functions.
class lua_flat_rules final : public combat::dos_species {
public:
    lua_flat_rules(std::shared_ptr<lua_species_functions> mine,
                   std::shared_ptr<const combat::enemy_species> below, int number)
        : mine_(std::move(mine)), below_(std::move(below)), number_(number) {}

    void spawn_encounter(combat::world& w, int level, int stage) const override {
        const auto beneath = [&](int at_level, int at_stage) {
            if (below_ && below_->dos())
                below_->dos()->spawn_encounter(w, at_level, at_stage);
        };
        if (!mine_->usable() || !mine_->has_spawn())
            return beneath(level, stage);
        flat_fight fight(w);
        mine_->run(
            fight, false,
            [&](lua_State* l) {
                lua_pushinteger(l, level);
                lua_pushinteger(l, stage);
                lua_pushinteger(l, number_); // (the species fought, after what came before it)
                return 3;
            },
            // `base()` or `base(level, stage)`.
            [&](lua_State* l) -> std::function<void()> {
                const int given_level =
                    lua_isnoneornil(l, 1)
                        ? level
                        : number_in(l, 1, 0, 3, core::tr("lua_flat_fight.level").c_str());
                const int given_stage =
                    lua_isnoneornil(l, 2) ? stage
                                          : word_at(l, 2, core::tr("lua_flat_fight.stage").c_str());
                return [&beneath, given_level, given_stage] { beneath(given_level, given_stage); };
            },
            [&] { beneath(level, stage); });
    }

    void think(combat::world& w, int index, const combat::senses& s) const override {
        const auto beneath = [&](int at, const combat::senses& noticed) {
            if (below_ && below_->dos())
                below_->dos()->think(w, at, noticed);
        };
        if (!mine_->usable() || !mine_->has_think())
            return beneath(index, s);
        flat_fight fight(w);
        mine_->run(
            fight, true,
            [&](lua_State* l) {
                lua_pushinteger(l, index);
                lua_createtable(l, 0, 2);
                lua_pushboolean(l, s.player_firing);
                lua_setfield(l, -2, "player_firing");
                lua_pushboolean(l, s.may_dodge);
                lua_setfield(l, -2, "may_dodge");
                lua_pushinteger(l, number_);
                return 3;
            },
            // `base()`, `base(i)` or `base(i, senses)`.
            [&](lua_State* l) -> std::function<void()> {
                const int at = lua_isnoneornil(l, 1) ? index : index_at(l, fight, 1);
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
        if (below_ && below_->dos())
            below_->dos()->before_remove(w, index);
    }

private:
    std::shared_ptr<lua_species_functions> mine_;
    std::shared_ptr<const combat::enemy_species> below_;
    int number_;
};

class flat_world final : public lua_world {
public:
    std::span<const own_function> own_functions() const override { return {}; }
    const char* only_here() const override {
        return core::tr("lua_flat_fight.only_flat_fight_call_now").c_str();
    }
    std::shared_ptr<const combat::dos_species>
    flat_rules(std::shared_ptr<lua_species_functions> mine,
               std::shared_ptr<const combat::enemy_species> below, int number) const override {
        return std::make_shared<lua_flat_rules>(std::move(mine), std::move(below), number);
    }
};

} // namespace

const lua_world& flat_lua_world() {
    static const flat_world world;
    return world;
}

std::vector<std::string_view> object_field_names() {
    std::vector<std::string_view> names;
    for (const auto& field : object_fields)
        names.push_back(field.name);
    return names;
}

} // namespace starspeed::games::script
