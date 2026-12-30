#pragma once
// Reads the words and choice boxes a pack lays out for its 3D scenes: `layouts/boxes.json`, and
// the same records where a scene's set file or its script gives boxes of its own (see
// docs/modding/experimental/layouts-boxes.md).

#include "core/error.h"
#include "games/common/ui/talk_boxes.h"

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack.
inline constexpr std::string_view boxes_layout_path = "layouts/boxes.json";

/// Whether `name` may name a box: 1 to 24 of lower case letters, digits and `_`, starting with a
/// letter.
bool box_name(std::string_view name);

/// Reads the boxes of `text` (the JSON of `file`, which errors name with the box and the key).
/// Refused: text that is not JSON, a box name that is not a name, a box called `words`, `answers`
/// or `menu` whose `kind` is another, any other box without a `kind`, keys its kind does not take,
/// values of the wrong kind or out of range, buttons closer than their height and a menu's bar
/// taller than its step. `names` are the colours the pack names (see `json_reader`), here and
/// below.
core::result<ui::boxes_layout> read_boxes_layout(std::string_view text, const std::string& file,
                                                 const ui::colour_names* names = nullptr);

/// The same from JSON already read (a 3D scene's `boxes`): `where` names the place in `file`.
core::result<ui::boxes_layout> read_boxes(const nlohmann::json& from, const std::string& file,
                                          std::string_view where,
                                          const ui::colour_names* names = nullptr);

/// One box's record of kind `kind` (a script's own box, whose kind the call says): `kind`, if
/// given, must be that kind.
core::result<ui::box_record> read_box(const nlohmann::json& from, ui::box_kind kind,
                                      const std::string& file, std::string_view where,
                                      const ui::colour_names* names = nullptr);

} // namespace starspeed::games::supply
