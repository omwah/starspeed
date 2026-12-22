// The original games' flat world as a mod's species functions fly it: `fight` and its objects in a
// flat fight, and the species' rules there over the mod's functions.
#include "games/common/script/lua_flat_fight.h"

#include "games/common/combat/combat.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/species_kit.h"
#include "games/common/combat/world.h"

#include <cstddef>
#include <functional>
#include <lauxlib.h>
#include <lua.h>
#include <memory>
#include <utility>

namespace starspeed::games::script {

namespace {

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
            w.flee(i, word_at(s, 2, "the gap"));
            return 0;
        }
        case fight_function::retarget_nearest: {
            const int i = index_at(s, *this, 1);
            w.retarget_nearest(i, word_at(s, 2, "the gap"));
            return 0;
        }
        case fight_function::bumped: {
            const int i = index_at(s, *this, 1);
            lua_pushboolean(s, w.bumped_by == i && w.bumped_frames <= 2);
            return 1;
        }
        case fight_function::fire_bolt: {
            if (!w.env().math)
                return luaL_error(s, "nothing can be fired here");
            const int i = index_at(s, *this, 1);
            const int side = number_in(s, 2, 0, 3, "the side");
            const int range = number_in(s, 3, 0, 0x7FFF, "the range");
            const auto damage = word_at(s, 4, "the damage");
            const auto life = word_at(s, 5, "the life");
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
                    lua_isnoneornil(l, 1) ? level : number_in(l, 1, 0, 3, "the level");
                const int given_stage = lua_isnoneornil(l, 2) ? stage : word_at(l, 2, "the stage");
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
        return "this is only in a flat fight, and the call now running is in another";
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

} // namespace starspeed::games::script
