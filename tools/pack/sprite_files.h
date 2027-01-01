#pragma once
// A sprite's two files, `<name>.json` and its sheet `<name>.png`, as the commands that make sprites
// write them: what a person added to the JSON by hand is kept, and what is written is first read as
// the game reads it.

#include "core/error.h"
#include "games/common/animation/sprite.h"
#include "games/wide/supply/pack_palette.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::tools::pack {

/// The bytes of a file of at most `most` bytes, or why not.
core::result<std::vector<std::uint8_t>> sprite_file_bytes(const std::filesystem::path& path,
                                                          std::uintmax_t most);

/// Where a sprite's files go, and what they are read with.
struct sprite_place {
    std::string name;             ///< the sprite's
    std::filesystem::path folder; ///< where its files go
    std::filesystem::path beside; ///< where the sprites of its layers are looked for after that
    std::string shown;            ///< the JSON's path, as it is told in messages
    std::optional<games::supply::game_palette> palette; ///< what a layer's `.ase` is held to
    bool points_kept = false; ///< the points the JSON there before has beside the sprite's are kept
    bool packed = false;      ///< the sheet is packed small (a sheet in full colour only)
    /// The JSON there before, where it is not to be read from the folder.
    std::optional<std::string> before;
};

struct sprite_files {
    std::string json;
    std::vector<std::uint8_t> png;
    bool full_colour = false;
};

/// The two files of `sprite`. Nothing is written. Refused where the JSON there before cannot be
/// read, or where what is kept of it does not go with the sprite.
core::result<sprite_files> files_of_sprite(const games::animation::sprite_sheet& sprite,
                                           const sprite_place& place);

/// `text` as a TOML string, its quotes and backslashes escaped.
std::string toml_string(std::string_view text);

} // namespace starspeed::tools::pack
