#pragma once
// Reads the system view's layout record from a pack's `layouts/system_view.json`.

#include "core/error.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/ui/colour_places.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack.
inline constexpr std::string_view system_view_layout_path = "layouts/system_view.json";

/// Reads a system view's layout from `text` (the JSON of `file`, which errors name with the
/// place in it). What the file leaves out is the original games'. Refused: keys it does not
/// know, values of the wrong kind, numbers out of range, and places that do not lie inside the
/// layout's space.
/// `names` are the colours the pack names (null: any name is taken for one, unseen).
core::result<screens::system_view_layout>
read_system_view_layout(std::string_view text, const std::string& file,
                        const ui::colour_names* names = nullptr);

} // namespace starspeed::games::supply
