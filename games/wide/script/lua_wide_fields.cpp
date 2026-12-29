#include "games/wide/script/lua_wide_fields.h"

#include "games/wide/combat/wide_world.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <lauxlib.h>
#include <limits>
#include <lua.h>
#include <type_traits>
#include <utility>
#include <variant>

namespace starspeed::games::script {

namespace {

namespace wide = combat::wide;
using wide::body;
using i64 = std::int64_t;

/// The whole numbers of a 32-bit field.
constexpr i64 low32 = std::numeric_limits<std::int32_t>::min();
constexpr i64 high32 = std::numeric_limits<std::int32_t>::max();
/// The edge of the world in whole units (a body beyond 2^30 fine units is gone).
constexpr i64 edge = i64{1} << 22;
/// The most a speed may be (speed units): a frame then moves a body well within 32 bits.
constexpr i64 fastest = i64{1} << 20;
/// The most a drift may be (fine units a frame), as the world holds velocities.
constexpr i64 fastest_drift = i64{1} << 24;
/// Damage and hulls: sums of many of them still fit.
constexpr i64 most_damage = i64{1} << 24;
/// A radius whose box (in fine units) the contacts still take.
constexpr i64 widest = i64{1} << 18;

/// How a field's number is read and written.
enum class how : std::uint8_t {
    plain,   ///< the number as it is
    whole,   ///< a place in whole units (fine units shifted down by 8)
    fine,    ///< a place or velocity in fine units
    angle,   ///< a 32-bit angle seen as 16 bits; a write sets the attitude and stops the spin
    target,  ///< an object's index or -1
    offsets, ///< three numbers set as a whole
};

using member =
    std::variant<std::int32_t body::*, std::uint8_t body::*, std::uint16_t body::*,
                 wide::angle body::*, wide::vec body::*, std::array<std::int32_t, 3> body::*>;

/// A field of a wide object a mod can read and write: where it is, the numbers it takes, how.
struct wide_field {
    const char* name;
    member at;
    i64 low = low32, high = high32;
    how kind = how::plain;
    int axis = 0; ///< of a place or velocity: 0 x, 1 y, 2 z
};

const wide_field wide_fields[] = {
    {"model", &body::model, 0, 0xFFFF},
    {"x", &body::at, -edge, edge - 1, how::whole, 0},
    {"y", &body::at, -edge, edge - 1, how::whole, 1},
    {"z", &body::at, -edge, edge - 1, how::whole, 2},
    {"previous_x", &body::previous, -edge, edge - 1, how::whole, 0},
    {"previous_y", &body::previous, -edge, edge - 1, how::whole, 1},
    {"previous_z", &body::previous, -edge, edge - 1, how::whole, 2},
    {"step", &body::step},
    {"heading", &body::heading, 0, 0, how::angle},
    {"pitch", &body::pitch, 0, 0, how::angle},
    {"roll", &body::roll, 0, 0, how::angle},
    {"speed", &body::speed, -fastest, fastest},
    {"want_yaw", &body::want_yaw, -0x8000, 0x7FFF},
    {"want_pitch", &body::want_pitch, -0x8000, 0x7FFF},
    {"turn_rate", &body::turn_rate, -0x8000, 0x7FFF},
    {"top_speed", &body::top_speed, -fastest, fastest},
    {"timer", &body::timer},
    {"cooldown", &body::cooldown},
    {"radius", &body::radius, -widest, widest},
    {"damage_taken", &body::damage_taken, -most_damage, most_damage},
    {"damage_dealt", &body::damage_dealt, -most_damage, most_damage},
    {"hull", &body::hull, -most_damage, most_damage},
    {"target", &body::target, -1, 0, how::target},
    {"category", &body::category, 0, 0xFF},
    {"owner", &body::owner, 0, 0xFF},
    {"flag_36", &body::flag_36, 0, 0xFF},
    {"mode", &body::mode, 0, 0xFF},
    {"light", &body::light, 0, 0xFF},
    {"flash", &body::flash, 0, 0xFF},
    {"weapons", &body::weapons, 0, 0xFF},
    {"kind", &body::kind, 0, 0xFF},
    {"part_offset", &body::part_offset, -edge, edge - 1, how::offsets},
    // The wide world's own.
    {"x_fine", &body::at, -(edge << 8), (edge << 8) - 1, how::fine, 0},
    {"y_fine", &body::at, -(edge << 8), (edge << 8) - 1, how::fine, 1},
    {"z_fine", &body::at, -(edge << 8), (edge << 8) - 1, how::fine, 2},
    {"vx", &body::drift, -fastest_drift, fastest_drift, how::fine, 0},
    {"vy", &body::drift, -fastest_drift, fastest_drift, how::fine, 1},
    {"vz", &body::drift, -fastest_drift, fastest_drift, how::fine, 2},
    {"want_speed", &body::want_speed, -fastest, fastest},
    {"accel", &body::accel, 0, fastest},
    {"mass", &body::mass, 0, 0xFFFF},
    {"hold_mass", &body::hold_mass, 0, 0xFFFF},
    {"thrust_flight", &body::thrust_flight, 0, 1},
    {"bank_gain", &body::bank_gain, -0x8000, 0x7FFF},
    {"bank_limit", &body::bank_limit, -0x8000, 0x7FFF},
    {"bank", &body::bank, -0x8000, 0x7FFF},
};

/// The field whose name is at `at` on the stack (a Lua error for a name no object has).
const wide_field& wide_field_named(lua_State* l, int at) {
    const char* const name = luaL_checkstring(l, at);
    for (const auto& field : wide_fields)
        if (std::strcmp(field.name, name) == 0)
            return field;
    starspeed::script::lua_fail(l, "lua_wide_fields.object_has_no_field", {name});
    return wide_fields[0]; // (not reached)
}

/// The value at `at` as a whole number from `low` to `high` (a Lua error naming `what` if not).
i64 number_between(lua_State* l, int at, i64 low, i64 high, const char* what) {
    const lua_Integer n = luaL_checkinteger(l, at);
    if (n < low || n > high)
        starspeed::script::lua_fail(l, "lua_wide_fields.not",
                                    {what, static_cast<int>(low), static_cast<int>(high)});
    return n;
}

/// One component of a vector.
std::int32_t& component(wide::vec& v, int axis) {
    return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
}
std::int32_t component(const wide::vec& v, int axis) {
    return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
}

} // namespace

std::vector<std::string_view> wide_field_names() {
    std::vector<std::string_view> names;
    for (const auto& field : wide_fields)
        names.push_back(field.name);
    return names;
}

void read_wide_field(lua_State* l, const wide::wide_world& w, int index, int name_at) {
    const auto& field = wide_field_named(l, name_at);
    const body& o = w.bodies[static_cast<std::size_t>(index)];
    std::visit(
        [&](auto at) {
            using value = std::remove_cvref_t<decltype(o.*at)>;
            if constexpr (std::is_same_v<value, wide::vec>) {
                const std::int32_t n = component(o.*at, field.axis);
                // (A place in whole units is the fine place floored, as `>>` does.)
                lua_pushinteger(l, field.kind == how::whole ? n >> 8 : n);
            } else if constexpr (std::is_same_v<value, std::array<std::int32_t, 3>>) {
                lua_createtable(l, 3, 0);
                for (int i = 0; i < 3; ++i) {
                    lua_pushinteger(l, (o.*at)[static_cast<std::size_t>(i)]);
                    lua_rawseti(l, -2, i + 1);
                }
            } else if constexpr (std::is_same_v<value, wide::angle>) {
                lua_pushinteger(l, body::angle16(o.*at));
            } else {
                lua_pushinteger(l, static_cast<lua_Integer>(o.*at));
            }
        },
        field.at);
}

void write_wide_field(lua_State* l, wide::wide_world& w, int index, int name_at, int value_at) {
    const auto& field = wide_field_named(l, name_at);
    body& o = w.bodies[static_cast<std::size_t>(index)];
    std::visit(
        [&](auto at) {
            using value = std::remove_cvref_t<decltype(o.*at)>;
            if constexpr (std::is_same_v<value, wide::vec>) {
                const i64 n = number_between(l, value_at, field.low, field.high, field.name);
                component(o.*at, field.axis) =
                    static_cast<std::int32_t>(field.kind == how::whole ? n * 256 : n);
            } else if constexpr (std::is_same_v<value, std::array<std::int32_t, 3>>) {
                luaL_checktype(l, value_at, LUA_TTABLE);
                std::array<std::int32_t, 3> given{};
                for (int i = 0; i < 3; ++i) {
                    lua_rawgeti(l, value_at, i + 1);
                    given[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(
                        number_between(l, -1, field.low, field.high, field.name));
                    lua_pop(l, 1);
                }
                o.*at = given;
            } else if constexpr (std::is_same_v<value, wide::angle>) {
                // (Any whole number, wrapped round to 16 bits, as the flat world's angles are.)
                const auto a16 = static_cast<std::uint16_t>(
                    static_cast<lua_Unsigned>(luaL_checkinteger(l, value_at)));
                o.*at = static_cast<wide::angle>(a16) << 16;
                o.set_angles(o.heading, o.pitch, o.roll);
                o.spin = {};
            } else {
                const i64 high = field.kind == how::target ? w.capacity() - 1 : field.high;
                o.*at =
                    static_cast<value>(number_between(l, value_at, field.low, high, field.name));
            }
        },
        field.at);
}

bool wide_paths_cross(const wide::wide_world& w, int a, int b) {
    // The sphere that holds a body's shape (or its radius where the fight has no boxes).
    const auto reach = [&](int index) -> i64 {
        const body& o = w.bodies[static_cast<std::size_t>(index)];
        if (!w.env().boxes)
            return static_cast<i64>(std::max(o.radius, 0)) * 256;
        return w.shape_of_body(index).bound;
    };
    const body& p = w.bodies[static_cast<std::size_t>(a)];
    const body& q = w.bodies[static_cast<std::size_t>(b)];
    const i64 rp = reach(a), rq = reach(b);
    for (int axis = 0; axis < 3; ++axis) {
        const i64 p0 = component(p.previous, axis), p1 = component(p.at, axis);
        const i64 q0 = component(q.previous, axis), q1 = component(q.at, axis);
        if (std::max(p0, p1) + rp < std::min(q0, q1) - rq ||
            std::max(q0, q1) + rq < std::min(p0, p1) - rp)
            return false;
    }
    return true;
}

void push_wide_velocity(lua_State* l, const wide::wide_world& w, int index) {
    const auto v = w.velocity_in_speed_units(index);
    lua_createtable(l, 0, 3);
    const std::pair<const char*, std::int32_t> values[] = {{"x", v[0]}, {"y", v[1]}, {"z", v[2]}};
    for (const auto& [name, value] : values) {
        lua_pushinteger(l, value);
        lua_setfield(l, -2, name);
    }
}

void push_wide_aim_point(lua_State* l, const wide::wide_world& w, int index, int x_at) {
    std::int32_t at[3] = {};
    for (int axis = 0; axis < 3; ++axis)
        at[axis] = static_cast<std::int32_t>(
            number_between(l, x_at + axis, -edge, edge - 1, "a place") * 256);
    const auto a = w.aim_at_place(index, {at[0], at[1], at[2]});
    lua_createtable(l, 0, 3);
    const std::pair<const char*, std::int32_t> values[] = {
        {"yaw_error", a.yaw_error},
        {"pitch_error", a.pitch_error},
        {"distance", static_cast<std::int32_t>(a.distance >> 8)}};
    for (const auto& [name, value] : values) {
        lua_pushinteger(l, value);
        lua_setfield(l, -2, name);
    }
}

void push_wide_impact(lua_State* l, const wide::wide_world& w, int index) {
    const auto struck = w.impact_of(index);
    if (!struck) {
        lua_pushnil(l);
        return;
    }
    lua_createtable(l, 0, 8);
    lua_pushinteger(l, struck->strength);
    lua_setfield(l, -2, "strength");
    lua_pushinteger(l, struck->frames);
    lua_setfield(l, -2, "frames");
    lua_pushboolean(l, struck->scrape);
    lua_setfield(l, -2, "scrape");
    lua_pushboolean(l, struck->damaging);
    lua_setfield(l, -2, "damaging");
    lua_pushinteger(l, struck->other);
    lua_setfield(l, -2, "other");
    // (Q30 to 65536 to the whole, rounded to the nearest.)
    const std::pair<const char*, std::int32_t> normal[] = {
        {"nx", struck->normal.x}, {"ny", struck->normal.y}, {"nz", struck->normal.z}};
    for (const auto& [name, n] : normal) {
        lua_pushinteger(l, wide::mul30(n, 65536));
        lua_setfield(l, -2, name);
    }
}

} // namespace starspeed::games::script
