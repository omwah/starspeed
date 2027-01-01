#pragma once
/// A mod's store as JSON and back. A store holds booleans, integers, finite numbers, strings of
/// text, and tables of those keyed by strings and integers. A table whose keys are 1 to n is
/// written as an array; any other as an object, where an integer key is written `#<n>` and a string
/// key that begins with `#` is given a second one.
#include <cstddef>
#include <expected>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

struct lua_State;

namespace starspeed::games::script {

/// The value at `index` of the state's stack, read raw (no code of a mod's runs), or why it cannot
/// be written. Not `as_store` (a copy from one script to another, which no saved game holds): the
/// values and the text are not counted, and a string need not be UTF-8; the kinds of value, the
/// tables' keys and their depth (a technical ceiling: the copy's own calls) are as a store's.
/// What a copy may take, measured as each value 16 bytes and each string its length besides.
struct copy_budget {
    std::size_t left = 0;
    bool spent = false; ///< the copy was refused for wanting more than was left
};
/// With `functions`, a function is copied as `{"#function": <its place among them>}`, a reference
/// to it in the state's registry put at the end of them (the caller's to let go).
/// With `budget`, a copy that wants more than it has left is refused (and `spent` set); what it
/// took is taken from it.
std::expected<nlohmann::json, std::string> store_to_json(lua_State* l, int index,
                                                         bool as_store = true,
                                                         copy_budget* budget = nullptr,
                                                         std::vector<int>* functions = nullptr);
/// Empties the table at `index` and fills it from `value`, which is an object or an array (anything
/// else leaves it empty). The table stays the one it was.
void store_from_json(lua_State* l, int index, const nlohmann::json& value);
/// Pushes `value`: arrays and objects as new tables (an object's keys as a store's are read, or,
/// not `as_store`, each as the text it is).
void push_json(lua_State* l, const nlohmann::json& value, bool as_store = true);

} // namespace starspeed::games::script
