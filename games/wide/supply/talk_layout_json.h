#pragma once
// The translator display's layout in JSON: what a pack gives in `layouts/talk.json`.

#include "core/error.h"
#include "games/common/screens/talk_layout.h"
#include "games/common/ui/colour_places.h"
#include "vfs/vfs.h"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace starspeed::games::supply {

/// Where a pack keeps the translator display's layout.
inline constexpr const char* talk_layout_path = "layouts/talk.json";

/// The layout as JSON, in the form `read_talk_layout` reads.
nlohmann::json talk_layout_to_json(const screens::talk_layout& layout);

/// Reads a layout from JSON. A key it does not know, a value of another kind or out of range, or
/// a part that is missing is refused, naming `file` and the place in it. `names` are the colours
/// the pack names (null: any name is taken for one, unseen).
core::result<screens::talk_layout> talk_layout_from_json(const nlohmann::json& in,
                                                         const std::string& file,
                                                         const ui::colour_names* names = nullptr);

/// Reads `layouts/talk.json` from `files`: nothing if there is none, an error if it is bad.
core::result<std::optional<screens::talk_layout>>
read_talk_layout(const vfs::vfs& files, const ui::colour_names* names = nullptr);

} // namespace starspeed::games::supply
