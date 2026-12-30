#pragma once
// A game's layout of the pages drawn in the cockpit's window, read from its JSON form
// (`layouts/window_pages.json`; see docs/modding/experimental/layouts-window-pages.md).

#include "core/error.h"
#include "games/common/screens/window_layout.h"
#include "games/common/ui/colour_places.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

/// Where a pack gives the layout of its window pages.
inline constexpr std::string_view window_pages_file = "layouts/window_pages.json";

/// Reads `text`, the JSON form of a layout of the window pages: what it leaves out keeps the
/// original games' values. A key that is not known, a value of the wrong kind or out of its range
/// is refused, naming `file` and the place in it.
/// `names` are the colours the pack names (see `json_reader`).
core::result<screens::window_pages_layout>
read_window_pages_layout(std::string_view text, const std::string& file,
                         const ui::colour_names* names = nullptr);

/// The parts of the JSON form that hold values of their own ("menu", "file_dialog", ...), each with
/// the keys it knows.
std::vector<std::pair<std::string, std::vector<std::string>>> window_pages_keys();

} // namespace starspeed::games::pack
