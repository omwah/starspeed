#pragma once
// A room's set file that a generator writes, and that a person then makes their own: whether it
// was changed since it was made, and what the generator makes differently since. Nothing here is
// the game's: it is for the studio, the pack check and the import of Tiled maps.

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::room {

/// Whether the set file `text` names a generator and was changed by hand since that wrote it
/// (its `made_print` no longer fits).
bool changed_since_made(std::string_view text);

/// Which version of a generated set file `text` is: the fingerprint it holds (`made_print`), else
/// that of its whole text.
std::string version_of(std::string_view text);

/// What to tell the person who made the set file `path` (holding `set`) their own, where the
/// generator now writes `now` and that is not the version they started from. `base` is the kept
/// copy of that version, if there is one. Nothing where there is nothing to tell.
std::optional<std::string> generated_moved_on(const std::string& path, std::string_view set,
                                              const std::optional<std::string>& base,
                                              std::string_view now);

} // namespace starspeed::games::room
