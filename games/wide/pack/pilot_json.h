#pragma once
// A pack's `pilot.json`: what a new game offers to make its pilot of.

#include "core/error.h"
#include "games/common/screens/pilot.h"
#include "vfs/vfs.h"

#include <string>
#include <string_view>

namespace starspeed::games::pack {

inline constexpr std::string_view pilot_file = "pilot.json";

/// Reads `text`, naming `path` in a fault; the pictures it names are read from `files`.
core::result<screens::pilot_page> read_pilot_page(const std::string& text, std::string_view path,
                                                  const vfs::vfs& files);

} // namespace starspeed::games::pack
