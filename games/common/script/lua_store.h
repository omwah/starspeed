#pragma once
/// A mod's store as JSON and back. A store holds booleans, integers, finite numbers, strings of
/// text, and tables of those keyed by strings and integers. A table whose keys are 1 to n is
/// written as an array; any other as an object, where an integer key is written `#<n>` and a string
/// key that begins with `#` is given a second one.
#include <expected>
#include <nlohmann/json.hpp>
#include <string>

struct lua_State;

namespace starspeed::games::script {

/// The value at `index` of the state's stack, read raw (no code of a mod's runs), or why it cannot
/// be written.
std::expected<nlohmann::json, std::string> store_to_json(lua_State* l, int index);
/// Empties the table at `index` and fills it from `value`, which is an object or an array (anything
/// else leaves it empty). The table stays the one it was.
void store_from_json(lua_State* l, int index, const nlohmann::json& value);
/// Pushes `value`: arrays and objects as new tables (an object's keys as a store's are read).
void push_json(lua_State* l, const nlohmann::json& value);

} // namespace starspeed::games::script
