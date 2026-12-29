// The wide world as a mod's species functions fly it: `fight` and its objects in a wide fight, the
// functions and values only its `fight` has, and the species' rules there over the mod's functions.
#include "games/wide/script/lua_wide_fight.h"

#include "core/words.h"
#include "games/common/combat/enemy_species.h"
#include "games/wide/combat/wide_species.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/script/lua_wide_fields.h"
#include "script/lua_fail.h"

#include <cstring>
#include <functional>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <memory>
#include <utility>

namespace starspeed::games::script {

namespace {

/// A whole number of 32 bits at `at`.
std::int32_t long_at(lua_State* l, int at, const char* what) {
    return number_in(l, at, std::numeric_limits<std::int32_t>::min(),
                     std::numeric_limits<std::int32_t>::max(), what);
}

/// The values only a wide fight's `fight` has: `wide`, true, `pace`, the fight's pace in percent
/// (`fight_world::pace_percent`), which a script's own speeds and distances are taken at, and
/// `ship_speed`, the percent its ships' top speeds and accelerations are taken at as well
/// (`fight_world::ship_speed_percent`).
constexpr const char* wide_flag_name = "wide";
constexpr const char* wide_pace_name = "pace";
constexpr const char* wide_ship_speed_name = "ship_speed";

/// A wide fight, for a call of the mod's functions.
class wide_fight final : public lua_fight {
public:
    explicit wide_fight(combat::wide::wide_world& w) : w_(w) {}

    combat::wide::wide_world& world_of_wide() const { return w_; }

    const lua_world& world() const override { return wide_lua_world(); }
    int capacity() const override { return w_.capacity(); }
    int value(fight_value which) const override {
        switch (which) {
        case fight_value::count:
            return w_.count;
        case fight_value::phase:
            return w_.phase_seen();
        case fight_value::level:
            return w_.level;
        case fight_value::size:
            break;
        }
        return w_.capacity();
    }
    void read_object(lua_State* l, int i, int name_at) const override {
        read_wide_field(l, w_, i, name_at);
    }
    void write_object(lua_State* l, int i, int name_at, int value_at) override {
        write_wide_field(l, w_, i, name_at, value_at);
    }
    bool push_own_value(lua_State* s, std::string_view name) const override {
        // (`fight.wide` is how a script that serves both worlds finds out which it is in: it is
        // true here and is no name of the flat world's `fight`, which refuses it.)
        if (name == wide_flag_name) {
            lua_pushboolean(s, 1);
            return true;
        }
        if (name == wide_pace_name) {
            lua_pushinteger(s, w_.numbers().pace_percent);
            return true;
        }
        if (name == wide_ship_speed_name) {
            lua_pushinteger(s, w_.numbers().ship_speed_percent);
            return true;
        }
        return false;
    }

    // What `fight`'s functions do in a fight of the wide world: the same as in the flat world,
    // with the wide world's exact numbers.
    int call(lua_State* s, fight_function which, int objects,
             const sound_numbers& sounds) override {
        auto& w = w_;
        switch (which) {
        case fight_function::object: {
            // `fight.object(i)`: the proxy of object `i`.
            const int i = index_at(s, *this, 1);
            if (i >= combat::fight_shape::most_objects)
                return starspeed::script::lua_fail(s, "lua_wide_fight.fight_has_no_object", {i});
            lua_rawgeti(s, LUA_REGISTRYINDEX, objects);
            lua_rawgeti(s, -1, i + 1);
            return 1;
        }
        case fight_function::aim_at: {
            // `fight.aim_at(i, j)`: how `i` sees `j`.
            const int from = index_at(s, *this, 1);
            const int to = index_at(s, *this, 2);
            const auto a = w.aim_at(from, to);
            push_aim(s, a.dx, a.dy, a.dz, a.yaw_error, a.pitch_error, a.gap);
            return 1;
        }
        case fight_function::gap_to_player:
            // `fight.gap_to_player(i)`: the room between `i` and the player's ship.
            lua_pushinteger(s, w.aim_at(index_at(s, *this, 1), 0).gap);
            return 1;
        case fight_function::paths_cross: {
            // `fight.paths_cross(i, j)`: whether their paths of the frame came near each other.
            const int a = index_at(s, *this, 1);
            const int b = index_at(s, *this, 2);
            lua_pushboolean(s, wide_paths_cross(w, a, b));
            return 1;
        }
        case fight_function::flee: {
            const int i = index_at(s, *this, 1, 2);
            w.flee(i, long_at(s, 2, core::tr("lua_wide_fight.gap").c_str()));
            return 0;
        }
        case fight_function::retarget_nearest: {
            const int i = index_at(s, *this, 1);
            w.retarget_nearest(i, long_at(s, 2, core::tr("lua_wide_fight.gap").c_str()));
            return 0;
        }
        case fight_function::bumped: {
            // `fight.bumped(i)`: whether `i` ran into the player's ship in this frame or the one
            // before. (The ships think after the count of frames since the bump has moved on: it
            // is 1 for this frame's.)
            const int i = index_at(s, *this, 1);
            lua_pushboolean(s, w.bumped_by == i && w.bumped_frames <= 2);
            return 1;
        }
        case fight_function::fire_bolt: {
            const int i = index_at(s, *this, 1);
            const int side = number_in(s, 2, 0, 3, core::tr("lua_wide_fight.side").c_str());
            const int range = number_in(s, 3, 0, 0x7FFF, core::tr("lua_wide_fight.range").c_str());
            const auto damage = word_at(s, 4, core::tr("lua_wide_fight.damage").c_str());
            const auto life = word_at(s, 5, core::tr("lua_wide_fight.life").c_str());
            lua_pushinteger(s, w.fire_bolt(i, side, range, damage, life));
            return 1;
        }
        case fight_function::allocate:
            // `fight.allocate()`: a free place, -1 when the table is full.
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
    combat::wide::wide_world& w_;
};

combat::wide::wide_world& wide_of(lua_fight& fight) {
    return static_cast<wide_fight&>(fight).world_of_wide();
}

/// The functions only a wide fight has.
const lua_world::own_function wide_only_functions[] = {
    {"impact",
     [](lua_State* s, lua_fight& fight, int) -> int {
         const auto& w = wide_of(fight);
         push_wide_impact(s, w, index_at(s, fight, 1));
         return 1;
     }},
    {"distance",
     [](lua_State* s, lua_fight& fight, int) -> int {
         const auto& w = wide_of(fight);
         const int a = index_at(s, fight, 1);
         const int b = index_at(s, fight, 2);
         lua_pushinteger(s, w.distance(a, b));
         return 1;
     }},
    {"turret",
     [](lua_State* s, lua_fight& fight, int) -> int {
         auto& w = wide_of(fight);
         const int i = index_at(s, fight, 1);
         if (w.numbers().turret_damage <= 0)
             return starspeed::script::lua_fail(s, "lua_wide_fight.pack_gives_no_turret_damage");
         lua_pushboolean(s, w.turret_think(i));
         return 1;
     }},
    {"closing",
     [](lua_State* s, lua_fight& fight, int) -> int {
         const auto& w = wide_of(fight);
         const int a = index_at(s, fight, 1);
         const int b = index_at(s, fight, 2);
         lua_pushinteger(s, w.closing(a, b));
         return 1;
     }},
    {"velocity",
     [](lua_State* s, lua_fight& fight, int) -> int {
         const auto& w = wide_of(fight);
         push_wide_velocity(s, w, index_at(s, fight, 1));
         return 1;
     }},
    {"aim_point",
     [](lua_State* s, lua_fight& fight, int) -> int {
         const auto& w = wide_of(fight);
         const int i = index_at(s, fight, 1);
         push_wide_aim_point(s, w, i, 2);
         return 1;
     }},
};

/// The species' rules in a wide fight, over the mod's functions.
class lua_wide_rules final : public combat::wide_species {
public:
    lua_wide_rules(std::shared_ptr<lua_species_functions> mine,
                   std::shared_ptr<const combat::enemy_species> below, int number)
        : mine_(std::move(mine)), below_(std::move(below)), number_(number) {}

    /// `spawn_encounter` in a wide fight, with the same `base`.
    void spawn_wide(combat::wide::wide_world& w, int level, int stage) const override {
        const auto beneath = [&](int at_level, int at_stage) {
            if (below_)
                combat::wide_rules_of(*below_).spawn_wide(w, at_level, at_stage);
        };
        if (!mine_->usable() || !mine_->has_spawn())
            return beneath(level, stage);
        wide_fight fight(w);
        mine_->run(
            fight, false,
            [&](lua_State* l) {
                lua_pushinteger(l, level);
                lua_pushinteger(l, stage);
                lua_pushinteger(l, number_); // (the species fought, after what came before it)
                return 3;
            },
            [&](lua_State* l) -> std::function<void()> {
                const int given_level =
                    lua_isnoneornil(l, 1)
                        ? level
                        : number_in(l, 1, 0, 3, core::tr("lua_wide_fight.level").c_str());
                const int given_stage =
                    lua_isnoneornil(l, 2) ? stage
                                          : word_at(l, 2, core::tr("lua_wide_fight.stage").c_str());
                return [&beneath, given_level, given_stage] { beneath(given_level, given_stage); };
            },
            [&] { beneath(level, stage); });
    }

    /// `think` in a wide fight, with the same `base`.
    void think_wide(combat::wide::wide_world& w, int index,
                    const combat::senses& s) const override {
        const auto beneath = [&](int at, const combat::senses& noticed) {
            if (below_)
                combat::wide_rules_of(*below_).think_wide(w, at, noticed);
        };
        if (!mine_->usable() || !mine_->has_think())
            return beneath(index, s);
        wide_fight fight(w);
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

    std::span<const combat::fleet_kind> kinds() const override {
        if (mine_->usable() && !mine_->kinds().empty())
            return mine_->kinds();
        return below_ && below_->wide() ? below_->wide()->kinds()
                                        : std::span<const combat::fleet_kind>{};
    }
    bool places() const override {
        if (mine_->usable() && mine_->has_placed())
            return true;
        return below_ && below_->wide() && below_->wide()->places();
    }
    /// `placed` in a wide fight: each ship's `kind`, place, `heading` and `pitch`.
    void place_wide(combat::wide::wide_world& w,
                    std::span<const combat::placed_ship> ships) const override {
        const auto beneath = [&] {
            if (below_ && below_->wide())
                below_->wide()->place_wide(w, ships);
        };
        if (!mine_->usable() || !mine_->has_placed())
            return beneath();
        wide_fight fight(w);
        mine_->run_placed(
            fight,
            [&](lua_State* l) {
                lua_createtable(l, static_cast<int>(ships.size()), 0);
                for (std::size_t i = 0; i < ships.size(); ++i) {
                    const auto& ship = ships[i];
                    lua_createtable(l, 0, 6);
                    lua_pushlstring(l, ship.kind.data(), ship.kind.size());
                    lua_setfield(l, -2, "kind");
                    const std::pair<const char*, int> numbers[] = {{"x", ship.at[0]},
                                                                   {"y", ship.at[1]},
                                                                   {"z", ship.at[2]},
                                                                   {"heading", ship.heading},
                                                                   {"pitch", ship.pitch}};
                    for (const auto& [name, value] : numbers) {
                        lua_pushinteger(l, value);
                        lua_setfield(l, -2, name);
                    }
                    lua_rawseti(l, -2, static_cast<lua_Integer>(i + 1));
                }
                lua_pushinteger(l, number_);
                return 2;
            },
            beneath);
    }

    void before_remove_wide(combat::wide::wide_world& w, int index) const override {
        if (below_ && below_->wide())
            below_->wide()->before_remove_wide(w, index);
    }

private:
    std::shared_ptr<lua_species_functions> mine_;
    std::shared_ptr<const combat::enemy_species> below_;
    int number_;
};

class wide_world_of_scripts final : public lua_world {
public:
    std::span<const own_function> own_functions() const override { return wide_only_functions; }
    const char* only_here() const override {
        return core::tr("lua_wide_fight.only_wide_fight_call_now").c_str();
    }
    std::shared_ptr<const combat::wide_species>
    wide_rules(std::shared_ptr<lua_species_functions> mine,
               std::shared_ptr<const combat::enemy_species> below, int number) const override {
        return std::make_shared<lua_wide_rules>(std::move(mine), std::move(below), number);
    }
};

} // namespace

const lua_world& wide_lua_world() {
    static const wide_world_of_scripts world;
    return world;
}

std::vector<std::string_view> wide_fight_names() {
    std::vector<std::string_view> names;
    for (const auto& function : wide_only_functions)
        names.push_back(function.name);
    names.push_back(wide_flag_name);
    names.push_back(wide_pace_name);
    names.push_back(wide_ship_speed_name);
    return names;
}

} // namespace starspeed::games::script
