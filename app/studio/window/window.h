#pragma once
// The studio's window. It looks at and changes a pack through the commands of
// studio/core/commands.h only, as the command line does.

#include "studio/core/commands.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace starspeed::studio {

struct window_options {
    std::string scene;     ///< the scene shown first (empty: the pack's first)
    std::int64_t tick = 0; ///< and the moment of it
    std::string select;    ///< what is selected: `camera:<id>` or `body:<id>`, or in a room a
                           ///< thing's id (empty: nothing)
    std::string lights;    ///< how the preview draws lighting: off, medium, high or no-card
                           ///< (empty: as the machine can)
    bool around = false;   ///< the preview looks at the body selected from outside
    std::string talk;      ///< a conversation to open the Talk workspace at (empty: the scenes)
    std::string state;     ///< and a state of it
    std::string room;      ///< the Room workspace is shown, with this room (empty: it is not)
    std::string encounter; ///< the Encounter workspace is shown, with this one (empty: it is not)
    std::string view;      ///< where its composed view looks from: behind, cockpit or free
    std::array<std::string, 2> boxes; ///< what its editing boxes show, the top one first: grid,
                                      ///< above, side, front or composed_edit
    std::string system;    ///< the Systems workspace is shown, with this one (empty: it is not)
    std::string ship;      ///< the Ships workspace is shown, with this one (empty: it is not)
    std::string part;      ///< the Parts workspace is shown, with this one (empty: it is not)
    std::string words; ///< the Words workspace is shown, with these looked for, or at this place
                       ///< (empty: it is not)
    std::string sound; ///< the Sounds workspace is shown, with this one (empty: it is not)
    std::string item;  ///< the Items workspace is shown, with this one (empty: it is not)
    std::string shown; ///< a resource the Inspector shows, as `model:ships:tug`
    std::vector<std::string> troubles; ///< what the window says as it opens
    std::filesystem::path shot;  ///< draw the window into this .png with no window shown, and end
    int width = 1600, height = 900; ///< the window's size
    /// The interface's size in per cent, for this run (0: the one chosen before, else the
    /// display's own; a picture of the window is at 100).
    int scale = 0;
};

/// Runs the window until it is closed. @return the program's exit status.
int run_window(studio_session& on, const window_options& options);

} // namespace starspeed::studio
