#pragma once
// What a species' functions see of a body of the wide world: its fields as Lua reads and writes
// them, and the few answers about the fight that the flat world does not have. Whole numbers only
// (the fight must come out the same on every machine).

#include <string_view>
#include <vector>

struct lua_State;

namespace starspeed::games::combat::wide {
class wide_world;
}

namespace starspeed::games::script {

/// The names of the fields of a wide fight's object: every name the flat world's object has, and
/// those of the wide world's own.
std::vector<std::string_view> wide_field_names();

/// The names `fight` has only in a wide fight (beside every name it has in the flat world's).
/// Defined with the rest of the wide `fight`, in lua_wide_fight.cpp.
std::vector<std::string_view> wide_fight_names();

/// Pushes the field whose name is at `name_at` on the stack of the body at `index` (a valid
/// index). Raises a Lua error for a name no object has.
void read_wide_field(lua_State* l, const combat::wide::wide_world& w, int index, int name_at);

/// Sets the field whose name is at `name_at` of the body at `index` (a valid index) to the value
/// at `value_at`. Raises a Lua error naming the field for a value out of its range, and for a name
/// no object has.
void write_wide_field(lua_State* l, combat::wide::wide_world& w, int index, int name_at,
                      int value_at);

/// Whether the paths of the bodies `a` and `b` in the last frame came near each other: the boxes
/// that hold each body's path (from where it was to where it is, widened by the sphere that holds
/// its shape) overlap.
bool wide_paths_cross(const combat::wide::wide_world& w, int a, int b);

/// Pushes the velocity of the body at `index` (its nose times its speed, plus its drift): a table
/// of `x`, `y`, `z` in speed units, world axes.
void push_wide_velocity(lua_State* l, const combat::wide::wide_world& w, int index);

/// Pushes how the body at `index` sees the place whose three whole-unit numbers begin at `x_at`:
/// a table of `yaw_error`, `pitch_error` and `distance` (from its middle, whole units). Raises a
/// Lua error for a place outside the world.
void push_wide_aim_point(lua_State* l, const combat::wide::wide_world& w, int index, int x_at);

/// Pushes what the last bump did to the body at `index`: nil if none struck it lately, else a
/// table of `strength` (0 to 255), `frames` (since it happened), `scrape` and `damaging`
/// (booleans), `other` (what it bumped, -1: nothing) and `nx`, `ny`, `nz` (the way it was pushed,
/// world axes, 65536 to a whole length).
void push_wide_impact(lua_State* l, const combat::wide::wide_world& w, int index);

} // namespace starspeed::games::script
