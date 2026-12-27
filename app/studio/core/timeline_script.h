#pragma once
// A timeline scene's script: the table of plain values the studio writes into it, and reads back.
// The table is what `starspeed.timeline` plays (docs/modding/experimental/studio.md).

#include "core/error.h"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// The script of the scene `scene` playing `timeline`, with the first line that says the studio
/// wrote it.
std::string timeline_script(const std::string& scene, const nlohmann::ordered_json& timeline);

/// The timeline of a script `timeline_script` wrote; none for any other script. Every timeline
/// read has `tempo`, `beats`, `clips` (a list) and `patterns` (an object); one that another program
/// made by the studio's commands also has `made_by`, that program's name, and `made_print`, the
/// fingerprint of what it made.
std::optional<nlohmann::ordered_json> read_timeline_script(std::string_view script);

/// The body and the light each `light` clip of the timeline names, those of its patterns too.
std::vector<std::pair<std::string, std::string>>
light_clips(const nlohmann::ordered_json& timeline);
/// The body and the emitter each `particles` clip names, likewise.
std::vector<std::pair<std::string, std::string>>
emitter_clips(const nlohmann::ordered_json& timeline);

/// The tick of the game's clock (70 a second) the beat `beats` falls on at `tempo` beats a minute:
/// the nearest, as `starspeed.timeline` counts it.
std::int64_t tick_of_beat(double beats, double tempo);

/// Whether two times in beats are the same one: a sum of times on ticks is not exact.
bool same_beat(double a, double b);

/// Where the cut at the start of a shot can go: the beat it is at, and the first and last it can
/// be dragged to (where the first is after the last, there is no room to move it).
struct cut_room {
    double at = 0, least = 0, most = 0;
};

/// Whether `clip` is a shot: a cut to a camera or a cockpit, or a movement of the camera.
bool is_shot(const nlohmann::ordered_json& clip);

/// The room of the cut at the start of the shot `id` among `clips` (`length`: their list's, in
/// beats). None where `id` is no shot, or no shot is before it.
std::optional<cut_room> cut_of(const nlohmann::ordered_json& clips, std::int64_t id, double length);

/// Whether `clip` is played where the scene's script is given `args`: its "when" holds, or it
/// has none (as `starspeed.timeline` judges it).
bool played_with(const nlohmann::ordered_json& clip, const nlohmann::ordered_json& args);

/// The arguments a timeline scene is known to be given, each with the values known for it: from
/// its "walk_args", its clips, the set's system where it is the trigger's, and `given`. An object
/// of lists.
nlohmann::ordered_json scene_arguments(const nlohmann::ordered_json& timeline,
                                       const nlohmann::ordered_json& set,
                                       const nlohmann::ordered_json& given);

/// `value` as Lua text on one line.
std::string lua_value(const nlohmann::ordered_json& value);

/// The value of the Lua text `text`: tables, strings, numbers, true and false only.
core::result<nlohmann::ordered_json> parse_lua_value(std::string_view text);

} // namespace starspeed::studio
