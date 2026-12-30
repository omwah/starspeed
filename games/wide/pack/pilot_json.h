#pragma once
// A pack's `pilot.json`: what a new game offers to make its pilot of.

#include "core/error.h"
#include "games/common/screens/pilot.h"
#include "games/common/ui/colour_places.h"
#include "vfs/vfs.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace starspeed::games::pack {

inline constexpr std::string_view pilot_file = "pilot.json";

/// Reads a sprite of the pack's by its name.
using pilot_sprites =
    std::function<core::result<std::shared_ptr<const animation::sprite_sheet>>(const std::string&)>;

/// Reads `text`, naming `path` in a fault; the background is read from `files` and each suit's
/// costume through `sprites`. `names` are the colours the pack names (null: any name is taken,
/// unseen).
core::result<screens::pilot_page> read_pilot_page(const std::string& text, std::string_view path,
                                                  const vfs::vfs& files,
                                                  const pilot_sprites& sprites,
                                                  const ui::colour_names* names = nullptr);

} // namespace starspeed::games::pack
