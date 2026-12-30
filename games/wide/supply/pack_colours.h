#pragma once
// The colours a pack gives names to (`colours.json`), so that it needs no picture to say what a
// colour is: each a name and its red, green and blue, and, where the pack cares, the entry of the
// game's palette it takes (see docs/modding/schemas/colours.schema.json).

#include "content/content.h"
#include "core/error.h"
#include "games/common/ui/colour_places.h"
#include "vfs/vfs.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

inline constexpr const char* colours_file = "colours.json";

struct pack_colour {
    std::string name;
    content::rgb colour{};
    std::optional<int> entry; ///< 1 to 255, where the pack says which
};

struct pack_colours {
    std::vector<pack_colour> colours; ///< in the file's order
    /// The colour called `name`, or null.
    const pack_colour* find(std::string_view name) const;
};

/// Reads the text of a colours file; a failure names `where` and the place in it.
core::result<pack_colours> read_pack_colours(std::string_view text, const std::string& where);

/// The colours of the pack in `files`; none where it has no such file.
core::result<std::optional<pack_colours>> pack_colours_in(const vfs::vfs& files);

/// The same by name alone, for what reads a colour (sequence/front_json.h): empty where the pack
/// has no such file, so that every name is refused.
core::result<ui::colour_names> colour_names_in(const vfs::vfs& files);

} // namespace starspeed::games::supply
