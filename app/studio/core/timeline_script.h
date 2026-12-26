#pragma once
// A timeline scene's script: the table of plain values the studio writes into it, and reads back.
// The table is what `starspeed.timeline` plays (docs/modding/experimental/studio.md).

#include "core/error.h"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::studio {

/// The script of the scene `scene` playing `timeline`, with the first line that says the studio
/// wrote it.
std::string timeline_script(const std::string& scene, const nlohmann::ordered_json& timeline);

/// The timeline of a script `timeline_script` wrote; none for any other script. Every timeline
/// read has `tempo`, `beats`, `clips` (a list) and `patterns` (an object); one that another program
/// made by the studio's commands also has `made_by`, that program's name, and `made_print`, the
/// fingerprint of what it made.
std::optional<nlohmann::ordered_json> read_timeline_script(std::string_view script);

/// `value` as Lua text on one line.
std::string lua_value(const nlohmann::ordered_json& value);

/// The value of the Lua text `text`: tables, strings, numbers, true and false only.
core::result<nlohmann::ordered_json> parse_lua_value(std::string_view text);

} // namespace starspeed::studio
