#pragma once
// A pack: a game made of files, in a directory with a `game.toml` that says what it is.

#include "core/error.h"

#include <string>
#include <string_view>

namespace starspeed::games::pack {

/// What `game.toml` says.
struct pack_manifest {
    std::string
        id; ///< the pack's name for saves and files: lower-case letters, digits, '-' and '_'
    std::string name;   ///< what the player is shown
    std::string
        module; ///< the module the game runs on: the common one (the only one a pack may name)
    /// The options of the game (the tables of the file other than the reserved ones), as the JSON
    /// of a `game.json`.
    std::string options;
    /// The id a saved game of this pack says it is for.
    std::string build_id() const { return "pack:" + id; }
};

/// The name of the file that makes a directory a pack.
inline constexpr const char* manifest_file = "game.toml";

/// Reads the text of a `game.toml`. Its keys are `id`, `name`, `api` (which must be 1) and
/// `module`, and the tables of the game's options, named as the tables of a `game.json` are.
/// Anything else, or a missing `id`, `name` or `api`, is refused.
core::result<pack_manifest> read_pack_manifest(std::string_view text);

} // namespace starspeed::games::pack
