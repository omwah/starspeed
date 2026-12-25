#pragma once
// An improved version of an encounter: a file of its own that names another under `improves`,
// stands in for it in the game under the other's name, and keeps which version of it was copied,
// so that a later change to the original can be told and taken over.

#include "core/error.h"
#include "games/common/supply/place_encounter.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// Puts each improved version in the place of its original: the original is taken out, and the
/// improved one takes its name (its own goes to `file`). Refused: two versions of one original,
/// and a version of itself or of another version. Where there is no original, the version still
/// goes by the original's name.
core::result<void> replace_improved(std::vector<place_encounter>& all);

/// Which version of an encounter's file `text` is, by what it says: its layout, the order of its
/// members and its comments count for nothing.
std::string encounter_print(std::string_view text);

/// The parts an encounter's file is compared and merged by, each as JSON text: its members, with
/// those of `player`, `keeps` and `bodies` one by one (`player.thrust_percent`). The keys that
/// begin with `_`, `improves` and `base_print` are not parts.
std::map<std::string, std::string> encounter_parts(std::string_view text);

/// What to tell the person whose improved version `copy` (the file `path`) is, where the original
/// (`original_path`, now `original`) is no longer the version it was copied from. `base` is the
/// kept copy of that version, if there is one. Nothing where there is nothing to tell.
std::optional<std::string> original_moved_on(const std::string& path, std::string_view copy,
                                             const std::string& original_path,
                                             std::string_view original,
                                             const std::optional<std::string>& base);

} // namespace starspeed::games::supply
