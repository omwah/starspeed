#pragma once
// The studio's window. It looks at and changes a pack through the commands of
// studio/core/commands.h only, as the command line does.

#include "studio/core/commands.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace starspeed::studio {

struct window_options {
    std::string scene;     ///< the scene shown first (empty: the pack's first)
    std::int64_t tick = 0; ///< and the moment of it
    std::string room;      ///< the Room workspace is shown, with this room (empty: a scene is)
    std::string
        select; ///< what is selected: `camera:<id>` or `body:<id>`, or in a room a thing's id
    std::string language = "en"; ///< the language of the window's words
    std::filesystem::path shot;  ///< draw the window into this .png with no window shown, and end
    int width = 1600, height = 900; ///< the window's size
};

/// Runs the window until it is closed. @return the program's exit status.
int run_window(studio_session& on, const window_options& options);

} // namespace starspeed::studio
