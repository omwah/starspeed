#include "games/wide/script/lua_flight.h"

#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_track.h"
#include "games/wide/script/lua_args.h"
#include "script/lua_runtime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace starspeed::games::script {

namespace {

using screens::model_answer;
using screens::model_order;
using starspeed::script::lua_mod;
using namespace args;

/// The three numbers of the field `name` of the table at `index`, each times `by`.
std::array<std::int64_t, 3> three_field(lua_State* l, int index, const char* name,
                                        std::int64_t most, std::int64_t by, const char* call) {
    if (field(l, index, name) != LUA_TTABLE || lua_rawlen(l, -1) != 3)
        starspeed::script::lua_fail(l, "lua_flight.three_numbers", {call, name, most});
    std::array<std::int64_t, 3> out{};
    for (int k = 0; k < 3; ++k) {
        lua_rawgeti(l, -1, k + 1);
        int number = 0;
        const lua_Number v = lua_tonumberx(l, -1, &number);
        lua_pop(l, 1);
        if (!number || !(std::abs(v) <= static_cast<lua_Number>(most)) ||
            (by == 1 && v != std::floor(v)))
            starspeed::script::lua_fail(l, "lua_flight.three_numbers", {call, name, most});
        out[static_cast<std::size_t>(k)] = std::llround(v * static_cast<lua_Number>(by));
    }
    lua_pop(l, 1);
    return out;
}

void read_time(lua_State* l, int index, model_order& order, const char* call) {
    order.ticks =
        whole_field(l, index, "ticks", 0, scene3d::ceilings::ticks, call).value_or(order.ticks);
    if (const auto named = string_field(l, index, "ease", call)) {
        const auto ease = scene3d::ease_named(*named);
        if (!ease)
            starspeed::script::lua_fail(l, "lua_scene3d.ease_must_linear_out_out", {call});
        order.ease = *ease;
    }
}

class flight_part final : public lua_part {
public:
    explicit flight_part(const lua_part_sources& sources) : order_(sources.order_model) {}

    void give(lua_mod& mod, const std::function<void(std::string_view)>& unsettled) override {
        // What each call begins with (the body whose model it is) and ends with.
        const auto ordered = [order = order_, unsettled](auto read, const char* call) {
            return [order, unsettled, read, call](lua_State* l) {
                unsettled(call);
                model_order asked;
                if (lua_isinteger(l, 1)) {
                    const lua_Integer body = lua_tointeger(l, 1);
                    asked.body = static_cast<int>(std::clamp<lua_Integer>(body, -1, 1000000));
                } else if (lua_type(l, 1) == LUA_TSTRING) {
                    asked.body = std::string(lua_tostring(l, 1));
                } else {
                    return starspeed::script::lua_fail(l, "lua_flight.body_wanted", {call});
                }
                read(l, asked, call);
                const auto came = order ? order(asked)
                                        : model_answer{model_answer::result::not_now,
                                                       core::tr("flight_moves.no_moving_models"),
                                                       {}};
                if (came.came == model_answer::result::wrong)
                    return luaL_error(l, "%s: %s", call, came.why.c_str());
                lua_pushboolean(l, came.came == model_answer::result::done);
                if (came.came == model_answer::result::not_now) {
                    lua_pushlstring(l, came.why.data(), came.why.size());
                    return 2;
                }
                if (!came.ticks)
                    return 1;
                lua_pushinteger(l, static_cast<lua_Integer>(*came.ticks));
                return 2;
            };
        };
        mod.define(
            "flight.animate",
            ordered(
                [](lua_State* l, model_order& order, const char* call) {
                    if (lua_type(l, 2) == LUA_TBOOLEAN && !lua_toboolean(l, 2)) {
                        if (lua_isnoneornil(l, 3))
                            return;
                        luaL_checktype(l, 3, LUA_TTABLE);
                        only_keys(l, 3, {"blend"}, call);
                        order.blend = whole_field(l, 3, "blend", 0, scene3d::ceilings::ticks, call)
                                          .value_or(0);
                        return;
                    }
                    if (lua_type(l, 2) != LUA_TSTRING)
                        starspeed::script::lua_fail(l, "lua_scene3d.animate_clip_or_false", {call});
                    nlohmann::json given = nlohmann::json::object();
                    if (!lua_isnoneornil(l, 3)) {
                        luaL_checktype(l, 3, LUA_TTABLE);
                        only_keys(l, 3, {"loop", "speed", "start", "blend"}, call);
                        given = json_at(l, 3, call);
                        // (A table with nothing in it is a list as much as an object.)
                        if (!given.is_object())
                            given = nlohmann::json::object();
                    }
                    given["clip"] = lua_tostring(l, 2);
                    const auto read = scene3d::read_clip(given, "");
                    if (!read)
                        luaL_error(l, "%s", read.error().message.c_str());
                    order.clip = read->clip, order.loop = read->loop;
                    order.speed = read->speed, order.start = read->start;
                    order.blend = read->blend;
                },
                "flight.animate"));
        mod.define("flight.turn_part",
                   ordered(
                       [](lua_State* l, model_order& order, const char* call) {
                           order.part = luaL_checkstring(l, 2);
                           luaL_checktype(l, 3, LUA_TTABLE);
                           only_keys(l, 3, {"to", "ticks", "ease", "dps"}, call);
                           const bool to = field(l, 3, "to") != LUA_TNIL,
                                      on = field(l, 3, "dps") != LUA_TNIL;
                           lua_pop(l, 2);
                           if (to == on)
                               starspeed::script::lua_fail(l, "lua_scene3d.turn_part_to_or_dps",
                                                           {call});
                           order.does = on ? model_order::what::spin : model_order::what::turn;
                           order.to = on ? three_field(l, 3, "dps", 100000, 1, call)
                                         : three_field(l, 3, "to", 360, 1, call);
                           read_time(l, 3, order, call);
                       },
                       "flight.turn_part"));
        mod.define("flight.slide_part", ordered(
                                            [](lua_State* l, model_order& order, const char* call) {
                                                order.part = luaL_checkstring(l, 2);
                                                luaL_checktype(l, 3, LUA_TTABLE);
                                                only_keys(l, 3, {"to", "ticks", "ease"}, call);
                                                order.does = model_order::what::slide;
                                                order.to =
                                                    three_field(l, 3, "to", 1000000, 256, call);
                                                read_time(l, 3, order, call);
                                            },
                                            "flight.slide_part"));
        mod.define("flight.move", ordered(
                                      [](lua_State* l, model_order& order, const char*) {
                                          order.does = model_order::what::move;
                                          order.id = luaL_checkstring(l, 2);
                                          if (!lua_isnoneornil(l, 3)) {
                                              luaL_checktype(l, 3, LUA_TBOOLEAN);
                                              order.on = lua_toboolean(l, 3) != 0;
                                          }
                                      },
                                      "flight.move"));
    }
    void forget(const lua_mod&) override {}

private:
    std::function<model_answer(const model_order&)> order_;
};

} // namespace

std::unique_ptr<lua_part> make_lua_flight_part(const lua_part_sources& sources) {
    return std::make_unique<flight_part>(sources);
}

} // namespace starspeed::games::script
