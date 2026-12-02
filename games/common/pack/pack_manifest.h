#pragma once
// A pack: a game made of files, in a directory with a `game.toml` that says what it is.

#include "core/error.h"

#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::pack {

/// What a game says of how it is shown (the `[display]` table of `game.toml`).
struct pack_display {
    static constexpr int smallest = 160, largest = 7680; ///< what `width` and `height` may be
    /// The game's reference picture, in pixels: the window is this size (or a percent of it) and
    /// shows the picture whole, with bars where its shape is not the picture's.
    int width = 320, height = 200;
    /// Whether the game is drawn in true colour (see the presentation): each screen's space is then
    /// shown at the whole pixels to a unit that fill the reference picture.
    bool truecolour = false;
    friend bool operator==(const pack_display&, const pack_display&) = default;
};

/// What `game.toml` says.
struct pack_manifest {
    std::string
        id; ///< the pack's name for saves and files: lower-case letters, digits, '-' and '_'
    std::string name;   ///< what the player is shown
    /// The module the game runs on (`module` in the file): the common one, the only one a pack may
    /// name. (Not called `module`, which C++20 compilers may take for the start of a module.)
    std::string runs_on;
    /// The options of the game (the tables of the file other than the reserved ones), as the JSON
    /// of a `game.json`.
    std::string options;
    /// How the game is shown, if it says (`[display]`): without it, the window is the original
    /// games': 320 by 200 and a multiple of it.
    std::optional<pack_display> display;
    /// The id a saved game of this pack says it is for.
    std::string build_id() const { return "pack:" + id; }
};

/// The name of the file that makes a directory a pack.
inline constexpr const char* manifest_file = "game.toml";

/// Reads the text of a `game.toml`. Its keys are `id`, `name`, `api` (which must be 1) and
/// `module`, the table `display` (`width` and `height` from 160 to 7680, and `truecolour`), and the
/// tables of the game's options, named as the tables of a `game.json` are.
/// Anything else, or a missing `id`, `name` or `api`, is refused.
core::result<pack_manifest> read_pack_manifest(std::string_view text);

} // namespace starspeed::games::pack
